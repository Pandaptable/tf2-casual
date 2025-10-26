#pragma once

#include "extension.h"
#include <fmtstr.h>
#include <gcsdk_gcmessages.pb.h>
#include <gcsystemmsgs.pb.h>
#include <google/protobuf/message.h>
#include <iserver.h>
#include <itemschema.h>
#include <iterator>
#include <limits>
#include <netadr.h>
#include <numeric>
#include <random>
#include <steam/steam_gameserver.h>
#include <steammessages.pb.h>
#include <string>
#include <tf_gcmessages.pb.h>
#include <type_traits>

// Thanks Windows
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#ifdef GetMessage
#undef GetMessage
#endif

template<typename T>
inline T GetUTCTime()
{
	auto now = std::chrono::steady_clock::now();
	return std::chrono::duration_cast<T>(now.time_since_epoch());
}

inline int GetTypeIDFromMessage(const google::protobuf::Message &msg)
{
	// No constexpr std::hash... Compute the hash only once
	static bool   s_DidInit                   = false;
	static size_t s_Hash_CSOTFParty           = 0;
	static size_t s_Hash_CSOTFGameServerLobby = 0;
	if (!s_DidInit)
	{
		s_DidInit                   = true;
		s_Hash_CSOTFParty           = std::hash<std::string> {}("CSOTFParty");
		s_Hash_CSOTFGameServerLobby = std::hash<std::string> {}("CSOTFGameServerLobby");
	}

	const std::string &name = msg.GetDescriptor()->name();
	size_t             hash = std::hash<std::string> {}(name);
	if (hash == s_Hash_CSOTFParty)
		return 2003;
	else if (hash == s_Hash_CSOTFGameServerLobby)
		return 2004;

	smutils->LogError(myself, "Failed to get TypeID automatically from '%s'", name.c_str());
	return -1;
}

template<typename T>
inline void RemoveRepeatedField(google::protobuf::RepeatedField<T> *repeated, int index)
{
	int size = repeated->size();
	if (index < 0 || index >= size || index == size - 1)
		return;

	// Swap this element with the last element then remove the last element
	repeated->SwapElements(index, size - 1);
	repeated->RemoveLast();
}

template<typename T>
inline void RemoveRepeatedField(google::protobuf::RepeatedPtrField<T> *repeated, int index)
{
	int size = repeated->size();
	if (index < 0 || index >= size || index == size - 1)
		return;

	// Swap this element with the last element then remove the last element
	repeated->SwapElements(index, size - 1);
	repeated->RemoveLast();
}

template<typename T>
inline T GetRandomNumber(T min = std::numeric_limits<T>::min(), T max = std::numeric_limits<T>::max())
{
	static std::random_device rd;
	static std::mt19937       gen(rd());

	std::uniform_int_distribution<T> distrib(min, max);
	return distrib(gen);
}

extern IVEngineServer *engine;

inline bool IsMatchGroupMvM(ETFMatchGroup matchGroup)
{
	return matchGroup >= k_eTFMatchGroup_MvM_First && matchGroup <= k_eTFMatchGroup_MvM_Last;
}

inline bool IsMatchGroupCasual(ETFMatchGroup matchGroup)
{
	return matchGroup >= k_eTFMatchGroup_Casual_First && matchGroup <= k_eTFMatchGroup_Casual_Last;
}

inline bool IsMatchGroupLadder(ETFMatchGroup matchGroup)
{
	return matchGroup >= k_eTFMatchGroup_Ladder_First && matchGroup <= k_eTFMatchGroup_Ladder_Last;
}

inline int CalculateXPEarned(const CMsgTFXPSource &xp)
{
	return xp.amount();
}

inline int CalculateXPEarned(const google::protobuf::RepeatedPtrField<CMsgTFXPSource> &xp)
{
	int result = 0;
	int size   = xp.size();
	for (int i = 0; i < size; i++)
		result += CalculateXPEarned(xp.Get(i));
	return result;
}

inline netadr_t GetServerIP()
{
	if (!engine)
		return {};

	IServer *pGameServer = engine->GetIServer();
	if (!pGameServer)
		return {};

	return pGameServer->GetPublicAddress();
}

// Partially copied from tf_matchmaking_shared.cpp
inline ETFMatchGroup ETFMatchGroup_FuzzyParse(const char *arg)
{
	// Try the common ones first
	if (Q_stricmp(arg, "casual") == 0)
		return k_eTFMatchGroup_Casual_12v12;
	if (Q_stricmp(arg, "competitive") == 0 || Q_stricmp(arg, "ranked") == 0)
		return k_eTFMatchGroup_Ladder_6v6;
	if (Q_stricmp(arg, "mvm") == 0 || Q_stricmp(arg, "bootcamp") == 0)
		return k_eTFMatchGroup_MvM_Practice;
	if (Q_stricmp(arg, "mannup") == 0)
		return k_eTFMatchGroup_MvM_MannUp;

	// Try parsing the number
	ETFMatchGroup matchGroup = k_eTFMatchGroup_Invalid;
	static_assert(sizeof(ETFMatchGroup) == sizeof(int));

	if (sscanf(arg, "%d", &matchGroup) == Q_strlen(arg))
	{
		if (ETFMatchGroup_IsValid(matchGroup))
			return matchGroup;
	}

	// Try default text to int
	if (ETFMatchGroup_Parse(arg, &matchGroup))
		return matchGroup;

	// Try prepending k_eTFMatchGroup_
	if (ETFMatchGroup_Parse(CFmtStr("k_eTFMatchGroup_%s", arg).Get(), &matchGroup))
		return matchGroup;

	return k_eTFMatchGroup_Invalid;
}

// Returns 0 if invalid
inline int GetMapID_FuzzyParse(const char *arg)
{
	int mapID = 0;
	if (sscanf("%d", arg, &mapID) != Q_strlen(arg) || mapID == 0)
		mapID = ItemSchema()->GetMapIDFromName(arg);
	else if (!ItemSchema()->GetMapNameFromID(mapID))
		return 0; // Map ID does not exist
	return mapID;
}

inline uint64_t GetWorkshopMapID(const char *map)
{
	std::string s = map;
	std::transform(s.begin(), s.end(), s.begin(), [](char c) -> char {
		return std::tolower(c);
	});

	if (s.find("workshop/") != 0)
		return 0;
	s = s.substr(sizeof("workshop/") - 1);

	// Either:
	// - plr_highertower.ugc899335714
	// - 899335714
	size_t idx = s.find(".ugc");
	if (idx != std::string::npos)
		s = s.substr(idx + sizeof(".ugc") - 1);
	return Q_atoui64(s.c_str());
}
