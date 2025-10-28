#pragma once

#include "protobufs.h" // MUST BE FIRST

#include "gc.h"
#include <convar.h>
#include <cstdint>
#include <functional>
#include <platform.h>
#include <unordered_map>
#include <vector>

template<uint32_t type, typename Protobuf>
inline bool PreHandleJob(uint32_t msgType, const void *pubData, uint32_t cubData, std::function<bool(uint32_t, const CMsgProtoBufHeader &, const Protobuf &)> callback)
{
	extern ConVar sm_casual_mm_debug;
	const char   *pData = reinterpret_cast<const char *>(pubData);

	if (cubData < sizeof(uint32_t) + sizeof(uint32_t))
	{
		if (sm_casual_mm_debug.GetBool())
			Msg("[PreHandleJob] Message is too small\n");
		return false;
	}

	if ((msgType & ~k_EMsgProtoBufFlag) != type)
	{
		if (sm_casual_mm_debug.GetBool())
			Msg("[PreHandleJob] Message is type %u but expected %u\n", msgType & ~k_EMsgProtoBufFlag, type);
		return false;
	}

	msgType = LittleDWord(*reinterpret_cast<const uint32_t *>(pData));
	if ((msgType & ~k_EMsgProtoBufFlag) != type)
	{
		if (sm_casual_mm_debug.GetBool())
			Msg("[PreHandleJob] Message content type %u but expected %u\n", msgType & ~k_EMsgProtoBufFlag, type);
		return false;
	}

	uint32_t hdrSize = LittleDWord(*reinterpret_cast<const uint32_t *>(pData + sizeof(uint32_t)));
	cubData -= (sizeof(uint32_t) + sizeof(uint32_t));
	if (hdrSize > cubData)
	{
		if (sm_casual_mm_debug.GetBool())
			Msg("[PreHandleJob] Header is larger than remaining message\n");
		return false;
	}

	CMsgProtoBufHeader header;
	if (!header.ParseFromArray(pData + sizeof(uint32_t) + sizeof(uint32_t), hdrSize))
	{
		if (sm_casual_mm_debug.GetBool())
			Msg("[PreHandleJob] Failed to parse header\n");
		return false;
	}
	cubData -= hdrSize;

	Protobuf body;
	if (!body.ParseFromArray(pData + sizeof(uint32_t) + sizeof(uint32_t) + hdrSize, cubData))
	{
		if (sm_casual_mm_debug.GetBool())
			Msg("[PreHandleJob] Failed to parse body\n");
		return false;
	}

	if (sm_casual_mm_debug.GetBool())
	{
		std::string headerDebug = header.Utf8DebugString();
		std::string bodyDebug   = body.Utf8DebugString();
		Msg("[PreHandleJob]\n");
		Msg("%s\n", headerDebug.c_str());
		Msg("%s\n", bodyDebug.c_str());
	}
	return callback(msgType & ~k_EMsgProtoBufFlag, header, body);
}

#define REGISTER_MATCHMAKING_JOB(protobuf, type)                                                                     \
	bool __##protobuf##__##type(uint32_t msgType, const CMsgProtoBufHeader &header, const protobuf &body);           \
	static struct __##protobuf##__##type##_registrar                                                                 \
	{                                                                                                                \
		__##protobuf##__##type##_registrar()                                                                         \
		{                                                                                                            \
			TFMatchmaking()->RegisterJob(type, [](uint32_t msgType, const void *pubData, uint32_t cubData) -> bool { \
				return PreHandleJob<type, protobuf>(msgType, pubData, cubData, __##protobuf##__##type);              \
			});                                                                                                      \
		}                                                                                                            \
	} g__##protobuf##__##type##_registrar;                                                                           \
	bool __##protobuf##__##type(uint32_t msgType, const CMsgProtoBufHeader &header, const protobuf &body)

class CTFMatchmaking
{
public:
	using JobCallback = std::function<bool(uint32_t, const void *, uint32_t)>;

private:
	std::unordered_map<uint32_t, std::vector<JobCallback>> m_jobs;

public:
	bool HandleMessageFromServer(uint32_t unMsgType, const void *pubData, uint32_t cubData);
	void RegisterJob(uint32_t msgType, JobCallback callback);
	void OnClientPutInServer(int client);
};

CTFMatchmaking *TFMatchmaking();
