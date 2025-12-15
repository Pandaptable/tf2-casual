#include "protobufs.h" // MUST BE FIRST

#include "extension.h"
#include "gc.h"
#include "helpers.h"
#include "matchmaking.h"
#include "steam/isteamgamecoordinator.h"
#include <CDetour/detours.h>
#include <IBinTools.h>
#include <sm_argbuffer.h>
#include <steam/steam_gameserver.h>
#include <utility>

// Thank you Windows
#ifdef SendMessage
#undef SendMessage
#endif

static ConVar sm_casual_gc_debug("sm_casual_gc_debug", "0", FCVAR_NONE, "If non-zero will log server GC behaviour");
static ConVar sm_casual_gc_delay("sm_casual_gc_delay", "500", FCVAR_NONE, "Fake delay in milliseconds to simulate network latency");
static ConVar sm_casual_gc_fake_down("sm_casual_gc_fake_down", "0", FCVAR_NONE, "If non-zero we will tell the server the GC is down", [](IConVar *var, const char *pOldValue, float flOldValue) -> void {
	const ConVarRef cvar(var);

	bool oldShouldBlock = Q_atoi(pOldValue) != 0;
	bool newShouldBlock = cvar.GetBool();
	if (oldShouldBlock && !newShouldBlock)
	{
		// Now enabled, this might take a few seconds
		CMsgServerGoodbye body;
		body.set_reason(GCGoodbyeReason_NO_SESSION);
		GameCoordinatorProxy()->SendMessageToServer(k_EMsgGCServerGoodbye, body, true);
	}
	else if (!oldShouldBlock && newShouldBlock)
	{
		// Now disabled
		CMsgServerGoodbye body;
		body.set_reason(GCGoodbyeReason_GC_GOING_DOWN);
		GameCoordinatorProxy()->SendMessageToServer(k_EMsgGCServerGoodbye, body, true);
	}
});

static void *s_pCGCClient = nullptr;

SH_DECL_HOOK3(ISteamGameCoordinator, SendMessage, SH_NOATTRIB, 0, EGCResults, uint32_t, const void *, uint32_t);
SH_DECL_HOOK1(ISteamGameCoordinator, IsMessageAvailable, SH_NOATTRIB, 0, bool, uint32_t *);
SH_DECL_HOOK4(ISteamGameCoordinator, RetrieveMessage, SH_NOATTRIB, 0, EGCResults, uint32_t *, void *, uint32_t, uint32_t *);

DETOUR_DECL_MEMBER1(Detour_CGCClient_OnGCMessageAvailable, void, GCMessageAvailable_t *, pCallback)
{
	if (sm_casual_gc_debug.GetBool())
		Msg("[CGCClient::OnGCMessageAvailable] Game is processing GC messages\n");

	s_pCGCClient = reinterpret_cast<void *>(this);
	(DETOUR_MEMBER_CALL(Detour_CGCClient_OnGCMessageAvailable))(pCallback);
}

inline std::pair<uint32_t, std::unique_ptr<uint8_t[]>> SerializeMessage(uint32_t msgType, const CMsgProtoBufHeader &header, const google::protobuf::Message &body)
{
	size_t hdrLen = header.ByteSizeLong();
	size_t bdyLen = body.ByteSizeLong();
	size_t size   = sizeof(uint32_t) + sizeof(uint32_t) + hdrLen + bdyLen;

	std::unique_ptr<uint8_t[]> ptr                              = std::make_unique<uint8_t[]>(size);
	*reinterpret_cast<uint32_t *>(ptr.get())                    = LittleDWord(msgType | k_EMsgProtoBufFlag);
	*reinterpret_cast<uint32_t *>(ptr.get() + sizeof(uint32_t)) = LittleDWord(static_cast<uint32_t>(hdrLen));
	header.SerializeToArray(ptr.get() + sizeof(uint32_t) + sizeof(uint32_t), hdrLen);
	body.SerializeToArray(ptr.get() + sizeof(uint32_t) + sizeof(uint32_t) + hdrLen, bdyLen);

	if (sm_casual_gc_debug.GetInt() == 2)
	{
		Msg("[SerializeMessage] Type:%u Size:%u\n", msgType, static_cast<uint32_t>(size));
		for (size_t i = 0; i < size; i++)
		{
			int byte = static_cast<int>(*(ptr.get() + i)) & 0xff;
			Msg("%02x ", byte);
		}
		Msg("\n");
	}

	return {static_cast<uint32_t>(size), std::move(ptr)};
}

CGameCoordinatorProxy::CGameCoordinatorProxy()
    : m_Detour_CGCClient_OnGCMessageAvailable(nullptr),
      m_pGC(nullptr)
{
}

bool CGameCoordinatorProxy::InitHook(char *error, size_t maxlength)
{
	ISteamClient *pClient = SteamGameServerClient();
	if (!pClient)
	{
		smutils->Format(error, maxlength, "Steam is not initialised");
		return false;
	}

	m_pGC = reinterpret_cast<ISteamGameCoordinator *>(pClient->GetISteamGenericInterface(SteamGameServer_GetHSteamUser(), SteamGameServer_GetHSteamPipe(), STEAMGAMECOORDINATOR_INTERFACE_VERSION));
	if (!m_pGC)
	{
		smutils->Format(error, maxlength, "Failed to get ISteamGameCoordinator");
		return false;
	}

	m_Detour_CGCClient_OnGCMessageAvailable = DETOUR_CREATE_MEMBER(Detour_CGCClient_OnGCMessageAvailable, "CGCClient::OnGCMessageAvailable");
	if (!m_Detour_CGCClient_OnGCMessageAvailable)
	{
		smutils->Format(error, maxlength, "Failed to create CGCClient::OnGCMessageAvailable detour");
		return false;
	}

	m_Detour_CGCClient_OnGCMessageAvailable->EnableDetour();
	SH_ADD_HOOK(ISteamGameCoordinator, SendMessage, m_pGC, SH_MEMBER(this, &CGameCoordinatorProxy::OnSendMessageHook), false);
	SH_ADD_HOOK(ISteamGameCoordinator, IsMessageAvailable, m_pGC, SH_MEMBER(this, &CGameCoordinatorProxy::OnIsMessageAvailableHook), false);
	SH_ADD_HOOK(ISteamGameCoordinator, RetrieveMessage, m_pGC, SH_MEMBER(this, &CGameCoordinatorProxy::OnRetrieveMessageHook), false);

	return true;
}

void CGameCoordinatorProxy::ShutdownHook()
{
	if (m_Detour_CGCClient_OnGCMessageAvailable)
	{
		m_Detour_CGCClient_OnGCMessageAvailable->Destroy();
		m_Detour_CGCClient_OnGCMessageAvailable = nullptr;
	}

	if (m_pGC)
	{
		SH_REMOVE_HOOK(ISteamGameCoordinator, SendMessage, m_pGC, SH_MEMBER(this, &CGameCoordinatorProxy::OnSendMessageHook), false);
		SH_REMOVE_HOOK(ISteamGameCoordinator, IsMessageAvailable, m_pGC, SH_MEMBER(this, &CGameCoordinatorProxy::OnIsMessageAvailableHook), false);
		SH_REMOVE_HOOK(ISteamGameCoordinator, RetrieveMessage, m_pGC, SH_MEMBER(this, &CGameCoordinatorProxy::OnRetrieveMessageHook), false);
		m_pGC = nullptr;
	}
}

void CGameCoordinatorProxy::RunFrame()
{
	if (!m_messagesForServer.empty())
	{
		for (const MessageQueue &msg : m_messagesForServer)
		{
			if (std::chrono::steady_clock::now() >= msg.delay && (!sm_casual_gc_fake_down.GetBool() || msg.ignoreBlock))
			{
				MakeGameProcessMessages();
				break;
			}
		}
	}
}

void CGameCoordinatorProxy::MakeGameProcessMessages()
{
	static ICallWrapper *s_pCallWrapper = nullptr;
	if (!s_pCallWrapper)
	{
		void *addr = nullptr;
		if (g_pGameConfig->GetMemSig("CGCClient::OnGCMessageAvailable", &addr) || !addr)
		{
			PassInfo pass[1];
			pass[0].flags  = PASSFLAG_BYVAL;
			pass[0].type   = PassType_Basic;
			pass[0].size   = sizeof(void *);
			s_pCallWrapper = g_pBinTools->CreateCall(addr, CallConv_ThisCall, nullptr, pass, sizeof(pass) / sizeof(*pass));
		}
	}

	if (s_pCGCClient && s_pCallWrapper)
	{
		ArgBuffer<void *, void *> vstk(s_pCGCClient, nullptr);
		s_pCallWrapper->Execute(vstk, nullptr);
	}
	else
	{
		// Send a hello to the GC, it will always respond with a welcome which should cause us to get the above pointer
		smutils->LogMessage(myself, "We do not have a CGCClient pointer! Sending ServerHello to GC as fallback");

		// Yes this will break if sm_casual_gc_fake_down is enabled, not much we can do
		CMsgProtoBufHeader header;
		CMsgServerHello    body;
		auto &&[size, ptr] = SerializeMessage(k_EMsgGCServerHello | k_EMsgProtoBufFlag, header, body);
		m_pGC->SendMessage(k_EMsgGCServerHello | k_EMsgProtoBufFlag, ptr.get(), size);
	}
}

void CGameCoordinatorProxy::SendMessageToServer(uint32_t msgType, std::unique_ptr<uint8_t[]> &&ptr, uint32_t size, bool ignoreBlock)
{
	if (sm_casual_gc_debug.GetBool())
		Msg("[CGameCoordinatorProxy::SendMessageToServer] Sending message %u (%u bytes) to the server\n", msgType, size);

	MessageQueue &queue = m_messagesForServer.emplace_back();
	queue.delay         = std::chrono::steady_clock::now() + std::chrono::milliseconds(sm_casual_gc_delay.GetInt());
	queue.type          = msgType | k_EMsgProtoBufFlag; // We only support protobuf messages here
	queue.ptr           = std::move(ptr);
	queue.size          = size;
	queue.ignoreBlock   = ignoreBlock;
}

void CGameCoordinatorProxy::SendMessageToServer(uint32_t msgType, const CMsgProtoBufHeader &header, const google::protobuf::Message &body, bool ignoreBlock)
{
	auto &&[size, ptr] = SerializeMessage(msgType, header, body);
	SendMessageToServer(msgType, std::move(ptr), size, ignoreBlock);
}

void CGameCoordinatorProxy::SendMessageToServer(uint32_t msgType, const google::protobuf::Message &body, bool ignoreBlock)
{
	CMsgProtoBufHeader header;
	SendMessageToServer(msgType, header, body, ignoreBlock);
}

void CGameCoordinatorProxy::SendResponseToServer(uint32_t msgType, uint64_t jobIdSource, const google::protobuf::Message &body, bool ignoreBlock)
{
	CMsgProtoBufHeader header;
	header.set_job_id_target(jobIdSource);
	SendMessageToServer(msgType, header, body, ignoreBlock);
}

void CGameCoordinatorProxy::CreateSO(const google::protobuf::Message &msg)
{
	// We don't have to bother with k_ESOMsg_CacheSubscriptionCheck or k_ESOMsg_CacheSubscriptionRefresh
	// The game will automatically create the cache if none exists and usually the GC sends us one anyways
	int typeID = GetTypeIDFromMessage(msg);
	if (typeID <= -1)
		return;

	CSteamID steamID = SteamGameServer()->GetSteamID();

	CMsgSOSingleObject body;
	body.set_owner(steamID.ConvertToUint64());
	body.set_type_id(typeID);
	msg.SerializeToString(body.mutable_object_data());
	body.set_version(GetRandomNumber<uint64_t>());
	if (CMsgSOIDOwner *owner = body.mutable_owner_soid())
	{
		owner->set_type(1);
		owner->set_id(steamID.ConvertToUint64());
	}
	GameCoordinatorProxy()->SendMessageToServer(k_ESOMsg_Create, body);
}

void CGameCoordinatorProxy::UpdateSO(const google::protobuf::Message &msg)
{
	int typeID = GetTypeIDFromMessage(msg);
	if (typeID <= -1)
		return;

	CSteamID steamID = SteamGameServer()->GetSteamID();

	CMsgSOSingleObject body;
	body.set_owner(steamID.ConvertToUint64());
	body.set_type_id(typeID);
	msg.SerializeToString(body.mutable_object_data());
	body.set_version(GetRandomNumber<uint64_t>());
	if (CMsgSOIDOwner *owner = body.mutable_owner_soid())
	{
		owner->set_type(1);
		owner->set_id(steamID.ConvertToUint64());
	}
	GameCoordinatorProxy()->SendMessageToServer(k_ESOMsg_Update, body);
}

void CGameCoordinatorProxy::DeleteSO(const google::protobuf::Message &msg)
{
	int typeID = GetTypeIDFromMessage(msg);
	if (typeID <= -1)
		return;

	CSteamID steamID = SteamGameServer()->GetSteamID();

	CMsgSOSingleObject body;
	body.set_owner(steamID.ConvertToUint64());
	body.set_type_id(typeID);
	msg.SerializeToString(body.mutable_object_data());
	body.set_version(GetRandomNumber<uint64_t>());
	if (CMsgSOIDOwner *owner = body.mutable_owner_soid())
	{
		owner->set_type(1);
		owner->set_id(steamID.ConvertToUint64());
	}
	GameCoordinatorProxy()->SendMessageToServer(k_ESOMsg_Destroy, body);
}

EGCResults CGameCoordinatorProxy::OnSendMessageHook(uint32_t unMsgType, const void *pubData, uint32_t cubData)
{
	if (sm_casual_gc_fake_down.GetBool())
	{
		Msg("[CGameCoordinatorProxy::OnSendMessageHook] Blocking GC message %u/%u (%u bytes)\n", unMsgType, unMsgType & ~k_EMsgProtoBufFlag, cubData);
		RETURN_META_VALUE(MRES_SUPERCEDE, k_EGCResultOK); // Yes this returns OK, it always does
	}

	if (sm_casual_gc_debug.GetBool())
		Msg("[CGameCoordinatorProxy::OnSendMessageHook] Server sending GC message %u/%u (%u bytes)\n", unMsgType, unMsgType & ~k_EMsgProtoBufFlag, cubData);

	if (sm_casual_gc_debug.GetInt() == 2)
	{
		Msg("[CGameCoordinatorProxy::OnSendMessageHook] Type:%u Size:%u\n", unMsgType, cubData);
		for (uint32_t i = 0; i < cubData; i++)
		{
			int byte = static_cast<int>(*(reinterpret_cast<const char *>(pubData) + i)) & 0xff;
			Msg("%02x ", byte);
		}
		Msg("\n");
	}

	if (TFMatchmaking()->HandleMessageFromServer(unMsgType, pubData, cubData))
		RETURN_META_VALUE(MRES_SUPERCEDE, k_EGCResultOK);
	RETURN_META_VALUE(MRES_IGNORED, k_EGCResultOK);
}

bool CGameCoordinatorProxy::OnIsMessageAvailableHook(uint32_t *pcubMsgSize)
{
	if (sm_casual_gc_debug.GetBool())
	{
		Msg("[CGameCoordinatorProxy::OnIsMessageAvailableHook] We have %d messages queued for the server\n", static_cast<int>(m_messagesForServer.size()));
		if (sm_casual_gc_fake_down.GetBool())
			Msg("  GC is fake down\n");
	}

	for (const MessageQueue &msg : m_messagesForServer)
	{
		if (std::chrono::steady_clock::now() >= msg.delay && (!sm_casual_gc_fake_down.GetBool() || msg.ignoreBlock))
		{
			if (pcubMsgSize)
				*pcubMsgSize = msg.size;
			RETURN_META_VALUE(MRES_SUPERCEDE, true);
		}
	}
	if (sm_casual_gc_fake_down.GetBool())
		RETURN_META_VALUE(MRES_SUPERCEDE, false);
	RETURN_META_VALUE(MRES_IGNORED, false);
}

EGCResults CGameCoordinatorProxy::OnRetrieveMessageHook(uint32_t *punMsgType, void *pubDest, uint32_t cubDest, uint32_t *pcubMsgSize)
{
	if (sm_casual_gc_debug.GetBool())
	{
		Msg("[CGameCoordinatorProxy::OnRetrieveMessageHook] We have %d messages queued for the server\n", static_cast<int>(m_messagesForServer.size()));
		if (sm_casual_gc_fake_down.GetBool())
			Msg("  GC is fake down\n");
	}

	for (const MessageQueue &msg : m_messagesForServer)
	{
		if (std::chrono::steady_clock::now() >= msg.delay && (!sm_casual_gc_fake_down.GetBool() || msg.ignoreBlock))
		{
			if (punMsgType)
				*punMsgType = msg.type;
			if (pcubMsgSize)
				*pcubMsgSize = msg.size;
			if (cubDest < msg.size)
				RETURN_META_VALUE(MRES_SUPERCEDE, k_EGCResultBufferTooSmall);
			if (pubDest)
				Q_memcpy(pubDest, msg.ptr.get(), msg.size);

			m_messagesForServer.erase(m_messagesForServer.begin());
			RETURN_META_VALUE(MRES_SUPERCEDE, k_EGCResultOK);
		}
	}
	if (sm_casual_gc_fake_down.GetBool())
		RETURN_META_VALUE(MRES_SUPERCEDE, k_EGCResultNoMessage);
	RETURN_META_VALUE(MRES_IGNORED, k_EGCResultOK);
}

CGameCoordinatorProxy *GameCoordinatorProxy()
{
	static CGameCoordinatorProxy s_GC;
	return &s_GC;
}

CON_COMMAND(sm_casual_gc_test, "Sends a test GC message to the server, you should see a 'GC sent malformed CGCUpdateItemSchema message' log")
{
	Msg("Sent fake GC message to server, you should see 'GC sent malformed CGCUpdateItemSchema message' appear on the next line\n");

	CMsgUpdateItemSchema msg;
	GameCoordinatorProxy()->SendMessageToServer(k_EMsgGCUpdateItemSchema, msg);
}
