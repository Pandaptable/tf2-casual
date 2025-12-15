#include "matchmaking_lobby.h"
#include "gc.h"
#include "helpers.h"

void CMatchmakingLobby::Remove(bool sendUpdate)
{
	if (sendUpdate)
		GameCoordinatorProxy()->DeleteSO(m_lobby);
	m_lobby.Clear();
}

bool CMatchmakingLobby::HasLobby()
{
	return m_lobby.has_lobby_id() && m_lobby.lobby_id() > 0;
}

void CMatchmakingLobby::Create(ETFMatchGroup matchGroup, bool sendUpdate)
{
	static uint64_t s_LobbyID = 1;

	// This can be invalid if the lobby is being created before FakeIP allocation succeeds
	// Luckily this does not matter! The IP is only used by clients but we'll still fill it in just to be nice
	netadr_t addr = GetServerIP();
	if (!addr.IsValid())
		Warning("Trying to create a lobby but Server IP is invalid (FakeIP pending?)\n");

	m_lobby.set_lobby_id(++s_LobbyID);
	m_lobby.set_server_id(SteamGameServer()->GetSteamID().ConvertToUint64());
	m_lobby.set_state(CSOTFGameServerLobby_State_SERVERSETUP);
	m_lobby.set_connect(CUtlNetAdrRender(addr).String());
	m_lobby.set_game_state(TF_GC_GAMESTATE_STATE_INIT);
	// Used for "BMatchIsHighSkill" (Only in Competitive)
	// From 0 to 1, 0 means rank 1 and 1 means rank 13 (Max)
	// High skill means average is Rank 10 or above
	// Eg: 0.425
	// (I hope my math is right, I didn't test it)
	m_lobby.set_initial_average_mm_rating(0.0);
	m_lobby.set_match_group(matchGroup);
	m_lobby.set_formed_time(static_cast<uint32_t>(GetUTCTime<std::chrono::seconds>().count()));
	m_lobby.set_flags(0);                                                       // See official source tf_matchmaking_shared.h Eg: LOBBY_FLAG_LOWPRIORITY and LOBBY_FLAG_REMATCH
	m_lobby.set_late_join_eligible(matchGroup == k_eTFMatchGroup_Casual_12v12); // This is only used for the scoreboard UI and Competitive doesn't allow late joiners anyways
	m_lobby.set_is_war_match(CSOTFGameServerLobby_WarMatch_NOPE);
	m_lobby.set_lobby_mm_version(1); // Increment if certain actions are taken on the lobby, I don't know what the details of this are so I simply don't care about it (Example: When "members" changes)
}

void CMatchmakingLobby::ChangeMap(int mapID, const char *mission, bool sendUpdate)
{
	static uint64_t s_MatchID = 1;

	// These must all be valid together
	static constexpr const char DefaultMap[]     = "ctf_2fort";
	static constexpr const char DefaultMission[] = "mvm_coaltown_intermediate";
	static constexpr const char DefaultMvMMap[]  = "mvm_coaltown";
	static constexpr const char DefaultTour[]    = "tour_intermediate1";

	const char *map = ItemSchema()->GetMapNameFromID(mapID);
	if (!map)
	{
		Warning("Failed to get map name from ID %d, defaulting to %s\n", mapID, DefaultMap);
		map = DefaultMap;
	}

	m_lobby.set_map_name(map);
	m_lobby.set_match_id(++s_MatchID);

	if (IsMatchGroupCasual(GetMatchGroup()))
	{
		std::array<int, 3> nextMaps;
		ItemSchema()->GetMapNextMaps(mapID, nextMaps);

		m_lobby.clear_next_maps_for_vote();
		for (int id : nextMaps)
			m_lobby.add_next_maps_for_vote(id);
	}
	else if (IsMatchGroupMvM(GetMatchGroup()))
	{
		if (!ItemSchema()->IsValidMission(mission, map))
		{
			m_lobby.set_mission_name(DefaultMission);
			m_lobby.set_map_name(DefaultMvMMap);
			if (m_lobby.match_group() == k_eTFMatchGroup_MvM_MannUp)
			{
				Warning("Invalid MvM mission %s for map %s, forcing %s on %s in %s\n", mission ? mission : "NULL", map, DefaultMission, DefaultMap, DefaultTour);
				m_lobby.set_mannup_tour_name(DefaultTour);
			}
			else
			{
				Warning("Invalid MvM mission %s for map %s, forcing %s on %s\n", mission ? mission : "NULL", map, DefaultMission, DefaultMap);
			}
		}
		else if (m_lobby.match_group() == k_eTFMatchGroup_MvM_MannUp)
		{
			const char *tour = ItemSchema()->GetMannUpTourForMission(mission, map);
			if (!tour)
			{
				Warning("Invalid MvM tour mission %s on %s, forcing %s on %s in %s\n", mission, map, DefaultMission, DefaultMap, DefaultTour);
				m_lobby.set_mission_name(DefaultMission);
				m_lobby.set_map_name(DefaultMvMMap);
				m_lobby.set_mannup_tour_name(DefaultTour);
			}
			else
			{
				m_lobby.set_mission_name(mission);
				m_lobby.set_map_name(map);
				m_lobby.set_mannup_tour_name(tour);
			}
		}
	}

	if (sendUpdate)
		GameCoordinatorProxy()->UpdateSO(m_lobby);
}

void CMatchmakingLobby::SetState(CSOTFGameServerLobby_State state, bool sendUpdate)
{
	m_lobby.set_state(state);
	if (sendUpdate)
		GameCoordinatorProxy()->UpdateSO(m_lobby);
}

CTFLobbyPlayerProto *CMatchmakingLobby::FindPlayer(CSteamID steamID)
{
	int size = m_lobby.members_size();
	for (int i = 0; i < size; i++)
	{
		CTFLobbyPlayerProto *pPlayer = m_lobby.mutable_members(i);
		if (pPlayer->id() == steamID.ConvertToUint64())
			return pPlayer;
	}
	return nullptr;
}

CTFLobbyPlayerProto &CMatchmakingLobby::CreatePlayer(CSteamID steamID, const char *name, TF_GC_TEAM team, bool sendUpdate)
{
	// This is how this whole mess of "pending_members", "members", and "connect_state" works:
	// 1. You queue
	// 2. When a match is found you are added to "pending_members"
	// 3. When you click join you are moved from "pending_members" to "members" with "RESERVATION_PENDING"
	// 4. The server will send back a response and confirm the reservation, you are now "RESERVED"
	// 5. GC tells you the actual server IP and your client joins
	// 6. Server tells GC you have joined
	// 7. You are now "CONNECTED"
	// We skip the "pending_members" part because we can't control the clients, so there is no queue or anything

	CTFLobbyPlayerProto *player = m_lobby.add_members();
	player->set_id(steamID.ConvertToUint64());
	player->set_team(team);
	player->set_connect_state(CTFLobbyPlayerProto_ConnectState_RESERVATION_PENDING);
	player->set_name(name);
	player->set_badge_level(100);
	player->set_last_connect_time(static_cast<uint32_t>(GetUTCTime<std::chrono::seconds>().count()));
	player->set_type(CTFLobbyPlayerProto_Type_MATCH_PLAYER);
	player->set_normalized_rating(0.0); // Used for auto balance
	player->set_rank(100);
	player->set_chat_suspension(false);

	if (sendUpdate)
		GameCoordinatorProxy()->UpdateSO(m_lobby);

	return *player;
}

void CMatchmakingLobby::SetPlayerState(CTFLobbyPlayerProto &player, CTFLobbyPlayerProto_ConnectState state, bool sendUpdate)
{
	if (player.connect_state() != state)
	{
		player.set_connect_state(state);

		if (sendUpdate)
			GameCoordinatorProxy()->UpdateSO(m_lobby);
	}
}

void CMatchmakingLobby::RemovePlayer(CSteamID steamID, bool sendUpdate)
{
	google::protobuf::RepeatedPtrField<CTFLobbyPlayerProto> *ary   = m_lobby.mutable_members();
	int                                                      count = ary->size();
	for (int i = 0; i < count; i++)
	{
		const CTFLobbyPlayerProto &player = ary->Get(i);
		if (player.id() == steamID.ConvertToUint64())
		{
			RemoveRepeatedField(ary, i);
			break;
		}
	}

	if (sendUpdate)
		GameCoordinatorProxy()->UpdateSO(m_lobby);
}

void CMatchmakingLobby::ChangePlayerTeam(CTFLobbyPlayerProto &player, TF_GC_TEAM team, bool sendUpdate)
{
	player.set_team(team);
	if (sendUpdate)
		GameCoordinatorProxy()->UpdateSO(m_lobby);
}

void CMatchmakingLobby::ForceUpdate(bool create)
{
	if (create)
		GameCoordinatorProxy()->CreateSO(m_lobby);
	else
		GameCoordinatorProxy()->UpdateSO(m_lobby);
}

int CMatchmakingLobby::GetPlayerCount(TF_GC_TEAM team)
{
	int ret  = 0;
	int size = m_lobby.members_size();
	for (int i = 0; i < size; i++)
	{
		const CTFLobbyPlayerProto &player = m_lobby.members(i);
		if (player.team() == team)
			ret++;
	}
	return ret;
}

int CMatchmakingLobby::GetPlayerCount()
{
	return m_lobby.members_size();
}

TF_GC_TEAM CMatchmakingLobby::GetWeakTeam()
{
	if (IsMatchGroupMvM(GetMatchGroup()))
		return TF_GC_TEAM_DEFENDERS;

	int defendersCount = GetPlayerCount(TF_GC_TEAM_DEFENDERS);
	int invadersCount  = GetPlayerCount(TF_GC_TEAM_INVADERS);
	return defendersCount > invadersCount ? TF_GC_TEAM_INVADERS : TF_GC_TEAM_DEFENDERS;
}

ETFMatchGroup CMatchmakingLobby::GetMatchGroup()
{
	if (!HasLobby())
		return k_eTFMatchGroup_Invalid;
	return static_cast<ETFMatchGroup>(m_lobby.match_group());
}

CMatchmakingLobby *MatchmakingLobby()
{
	static CMatchmakingLobby s_MatchmakingLobby;
	return &s_MatchmakingLobby;
}
