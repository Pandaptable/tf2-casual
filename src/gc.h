#pragma once

#include "steam/isteamgamecoordinator.h"
#include <CDetour/detours.h>
#include <chrono>
#include <google/protobuf/message.h>
#include <memory>
#include <steammessages.pb.h>
#include <vector>

const constexpr inline uint32_t k_EMsgProtoBufFlag = 0x80000000;

class CGameCoordinatorProxy
{
private:
	struct MessageQueue
	{
		std::chrono::steady_clock::time_point delay;
		uint32_t                              type;
		std::unique_ptr<uint8_t[]>            ptr;
		uint32_t                              size;
		bool                                  ignoreBlock;
	};

private:
	CDetour                  *m_Detour_CGCClient_OnGCMessageAvailable;
	ISteamGameCoordinator    *m_pGC;
	std::vector<MessageQueue> m_messagesForServer;

public:
	CGameCoordinatorProxy();
	bool InitHook(char *error, size_t maxlength);
	void ShutdownHook();
	void RunFrame();
	void MakeGameProcessMessages();
	void SendMessageToServer(uint32_t msgType, std::unique_ptr<uint8_t[]> &&ptr, uint32_t size, bool ignoreBlock = false);
	void SendMessageToServer(uint32_t msgType, const CMsgProtoBufHeader &header, const google::protobuf::Message &body, bool ignoreBlock = false);
	void SendMessageToServer(uint32_t msgType, const google::protobuf::Message &body, bool ignoreBlock = false);
	void SendResponseToServer(uint32_t msgType, uint64_t jobIdSource, const google::protobuf::Message &body, bool ignoreBlock = false);

	// Helpers
	void CreateSO(const google::protobuf::Message &msg);
	void UpdateSO(const google::protobuf::Message &msg);
	void DeleteSO(const google::protobuf::Message &msg);

private: // Hooks
	EGCResults OnSendMessageHook(uint32_t unMsgType, const void *pubData, uint32_t cubData);
	bool       OnIsMessageAvailableHook(uint32_t *pcubMsgSize);
	EGCResults OnRetrieveMessageHook(uint32_t *punMsgType, void *pubDest, uint32_t cubDest, uint32_t *pcubMsgSize);
};

CGameCoordinatorProxy *GameCoordinatorProxy();
