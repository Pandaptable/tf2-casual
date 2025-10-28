#include "matchmaking_party.h"
#include "gc.h"
#include "helpers.h"

void CMatchmakingParty::RemoveAll(bool sendUpdate)
{
	if (sendUpdate)
	{
		for (std::unique_ptr<CSOTFParty> &party : m_parties)
			GameCoordinatorProxy()->DeleteSO(*party);
	}
	m_parties.clear();
}

CSOTFParty *CMatchmakingParty::FindParty(CSteamID steamID)
{
	auto it = std::find_if(m_parties.begin(), m_parties.end(), [id = steamID.ConvertToUint64()](const std::unique_ptr<CSOTFParty> &party) -> bool {
		int count = party->member_ids_size();
		for (int i = 0; i < count; i++)
		{
			if (party->member_ids(i) == id)
				return true;
		}
		return false;
	});
	if (it == m_parties.end())
		return nullptr;
	return it->get();
}

CSOTFPartyMember *CMatchmakingParty::FindMember(CSOTFParty &party, CSteamID steamID)
{
	int count = party.member_ids_size();
	for (int i = 0; i < count; i++)
	{
		if (party.member_ids(i) == steamID.ConvertToUint64())
			return party.mutable_members(i);
	}
	return nullptr;
}

CSOTFParty &CMatchmakingParty::CreateParty(CSteamID steamID, bool sendUpdate)
{
	static uint64_t s_PartyID = 0;

	std::unique_ptr<CSOTFParty> party = std::make_unique<CSOTFParty>();
	party->set_party_id(++s_PartyID);
	party->set_leader_id(steamID.ConvertToUint64());
	AddMember(*party, steamID, false);

	CSOTFParty *ptr = party.get();
	m_parties.push_back(std::move(party));

	if (sendUpdate)
		GameCoordinatorProxy()->CreateSO(*ptr);
	return *ptr;
}

CSOTFPartyMember &CMatchmakingParty::AddMember(CSOTFParty &party, CSteamID steamID, bool sendUpdate)
{
	CSOTFPartyMember *member = party.add_members();
	member->set_owns_ticket(true);
	member->set_completed_missions(0);
	member->set_badge_level(100);
	member->set_competitive_access(true);
	member->set_experience(100000);
	member->mutable_player_criteria()->set_mvm_squad_surplus(true);
	member->set_casual_banned(false);
	member->set_ranked_banned(false);
	member->set_casual_low_priority(false);
	member->set_ranked_low_priority(false);
	member->set_lobby_standby(false);

	// If the party is already part of a lobby, make the member part of it too
	if (party.has_associated_lobby_id() && party.has_associated_lobby_match_group())
	{
		CSOTFGameServerLobby lobby;
		lobby.set_lobby_id(party.associated_lobby_id());
		lobby.set_match_group(party.associated_lobby_match_group());
		SetPartyActivity(party, lobby);
	}

	party.add_member_ids(steamID.ConvertToUint64());

	if (sendUpdate)
		GameCoordinatorProxy()->UpdateSO(party);
	return *member;
}

void CMatchmakingParty::RemoveMember(CSOTFParty &party, CSteamID steamID, bool sendUpdate)
{
	bool found = false;
	int  count = party.member_ids_size();
	for (int i = 0; i < count; i++)
	{
		if (party.member_ids(i) == steamID.ConvertToUint64())
		{
			RemoveRepeatedField(party.mutable_member_ids(), i);
			RemoveRepeatedField(party.mutable_members(), i);
			found = true;
			break;
		}
	}
	if (!found)
		return;

	// Move leader to the next player or delete the party if its empty
	if (party.member_ids_size() > 0)
	{
		party.set_leader_id(party.member_ids(0));

		if (sendUpdate)
			GameCoordinatorProxy()->UpdateSO(party);
	}
	else
	{
		if (sendUpdate)
			GameCoordinatorProxy()->DeleteSO(party);

		auto it = std::find_if(m_parties.begin(), m_parties.end(), [id = party.party_id()](const std::unique_ptr<CSOTFParty> &party) -> bool {
			return party->party_id() == id;
		});
		if (it != m_parties.end())
			m_parties.erase(it);
	}
}

void CMatchmakingParty::RemoveParty(uint64_t party, bool sendUpdate)
{
	auto it = std::find_if(m_parties.begin(), m_parties.end(), [id = party](const std::unique_ptr<CSOTFParty> &party) -> bool {
		return party->party_id() == id;
	});
	if (it != m_parties.end())
		m_parties.erase(it);

	if (sendUpdate)
	{
		// Set all key_fields
		CSOTFParty p;
		p.set_party_id(party);
		GameCoordinatorProxy()->DeleteSO(p);
	}
}

void CMatchmakingParty::SetPartyActivity(CSOTFParty &party, const CSOTFGameServerLobby &lobby, bool sendUpdate)
{
	// Update "AddPlayerToParty" if more CSOTFGameServerLobby values get used
	// So far only lobby_id and match_group
	party.set_associated_lobby_id(lobby.lobby_id());
	party.set_associated_lobby_match_group(static_cast<ETFMatchGroup>(lobby.match_group()));

	for (int i = 0; i < party.member_ids_size(); i++)
	{
		CSOTFPartyMember_Activity *activity = party.mutable_members(i)->mutable_activity();
		activity->set_lobby_id(lobby.lobby_id());
		activity->set_lobby_match_group(static_cast<ETFMatchGroup>(lobby.match_group()));
		activity->set_multiqueue_blocked(false);
		activity->set_online(true);
		activity->set_client_version(0); // Maybe fill this in the future
	}

	if (sendUpdate)
		GameCoordinatorProxy()->UpdateSO(party);
}

void CMatchmakingParty::SetPartyActivity(const CSOTFGameServerLobby &lobby, bool sendUpdate)
{
	for (std::unique_ptr<CSOTFParty> &party : m_parties)
		SetPartyActivity(*party, lobby, sendUpdate);
}

void CMatchmakingParty::ForceUpdate(CSOTFParty &party, bool create)
{
	if (create)
		GameCoordinatorProxy()->CreateSO(party);
	else
		GameCoordinatorProxy()->UpdateSO(party);
}

void CMatchmakingParty::ForceUpdate(bool create)
{
	for (std::unique_ptr<CSOTFParty> &party : m_parties)
		ForceUpdate(*party, create);
}

CMatchmakingParty *MatchmakingParty()
{
	static CMatchmakingParty s_MatchmakingParty;
	return &s_MatchmakingParty;
}
