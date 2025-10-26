#pragma once

#include "protobufs.h" // MUST BE FIRST

#include <functional>
#include <memory>
#include <steam/steam_gameserver.h>
#include <vector>

class CMatchmakingParty
{
private:
	std::vector<std::unique_ptr<CSOTFParty>> m_parties;

public:
	void              RemoveAll(bool sendUpdate = true);
	CSOTFParty       *FindParty(CSteamID steamID);
	CSOTFPartyMember *FindMember(CSOTFParty &party, CSteamID steamID);
	CSOTFParty       &CreateParty(CSteamID steamID, bool sendUpdate = true); // SteamID is automatically added as member and set as leader
	CSOTFPartyMember &AddMember(CSOTFParty &party, CSteamID steamID, bool sendUpdate = true);
	void              RemoveMember(CSOTFParty &party, CSteamID steamID, bool sendUpdate = true);
	void              RemoveParty(uint64_t party, bool sendUpdate = true);
	void              SetPartyActivity(CSOTFParty &party, const CSOTFGameServerLobby &lobby, bool sendUpdate = true);
	void              SetPartyActivity(const CSOTFGameServerLobby &lobby, bool sendUpdate = true); // Sets for every party
	void              ForceUpdate(CSOTFParty &party, bool create = false);
	void              ForceUpdate(bool create = false);
};

CMatchmakingParty *MatchmakingParty();
