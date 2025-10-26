#pragma once

#include "protobufs.h" // MUST BE FIRST

#include <functional>
#include <memory>
#include <steam/steam_gameserver.h>
#include <vector>

class CMatchmakingLobby
{
private:
	CSOTFGameServerLobby m_lobby;

public:
	void                 Remove(bool sendUpdate = true);
	bool                 HasLobby();
	void                 Create(ETFMatchGroup matchGroup, bool sendUpdate = true);
	void                 ChangeMap(int mapID, const char *mission, bool sendUpdate = true);
	void                 SetState(CSOTFGameServerLobby_State state, bool sendUpdate = true);
	CTFLobbyPlayerProto *FindPlayer(CSteamID steamID);
	CTFLobbyPlayerProto &CreatePlayer(CSteamID steamID, const char *name, TF_GC_TEAM team, bool sendUpdate = true);
	void                 SetPlayerState(CTFLobbyPlayerProto &player, CTFLobbyPlayerProto_ConnectState state, bool sendUpdate = true);
	void                 RemovePlayer(CSteamID steamID, bool sendUpdate = true);
	void                 ChangePlayerTeam(CTFLobbyPlayerProto &player, TF_GC_TEAM team, bool sendUpdate = true);
	void                 ForceUpdate(bool create = false);
	int                  GetPlayerCount(TF_GC_TEAM team);
	int                  GetPlayerCount();
	TF_GC_TEAM           GetWeakTeam();
	ETFMatchGroup        GetMatchGroup();
};

CMatchmakingLobby *MatchmakingLobby();
