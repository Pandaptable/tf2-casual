#include "protobufs.h" // MUST BE FIRST

#include "extension.h"
#include "gc.h"
#include "helpers.h"
#include "itemschema.h"
#include "matchmaking.h"
#include "matchmaking_lobby.h"
#include "matchmaking_party.h"
#include <chrono>
#include <filesystem.h>
#include <igameevents.h>
#include <limits>
#include <optional>
#include <random>
#include <utlbuffer.h>
#include <vector>

ConVar sm_casual_mm_debug("sm_casual_mm_debug", "0", FCVAR_NONE, "If non-zero will log matchmaking behaviour");
ConVar sm_casual_mm_force_connection_source("sm_casual_mm_force_connection_source", "matchmaking", FCVAR_NONE, "Forcefully sets the connection source, ignored if empty. In regular matchmaking players connect using 'connect IP:PORT matchmaking'.");

bool CTFMatchmaking::HandleMessageFromServer(uint32_t unMsgType, const void *pubData, uint32_t cubData)
{
	if (!(unMsgType & k_EMsgProtoBufFlag))
		return false;

	auto it = m_jobs.find(unMsgType & ~k_EMsgProtoBufFlag);
	if (it == m_jobs.end())
		return false;

	bool result = false;
	for (JobCallback callback : it->second)
	{
		if (sm_casual_mm_debug.GetBool())
			Msg("[CTFMatchmaking::HandleMessageFromServer] Processing message %u/%u (%u bytes)\n", unMsgType, unMsgType & ~k_EMsgProtoBufFlag, cubData);

		if (callback(unMsgType, pubData, cubData))
			result = true;
	}
	return result;
}

void CTFMatchmaking::RegisterJob(uint32_t msgType, JobCallback callback)
{
	m_jobs[msgType].push_back(callback);
}

void CTFMatchmaking::OnClientPutInServer(int client)
{
	const char *pszConnectionSource = sm_casual_mm_force_connection_source.GetString();
	if (!pszConnectionSource || pszConnectionSource[0] == '\0')
		return;

	IServer *pServer = engine->GetIServer();
	if (!pServer)
		return;

	IClient *pClient = pServer->GetClient(client - 1);
	if (!pClient)
		return;

	extern IGameEventManager2 *gameeventmanager;
	IGameEvent                *pEvent = gameeventmanager->CreateEvent("client_beginconnect");
	if (!pEvent)
		return;
	pEvent->SetString("source", pszConnectionSource);

	// Copied from https://github.com/alliedmodders/sourcemod/blob/c9ee066a1d10f8f8111efdf7dec01810df7f37b6/core/EventManager.cpp#L365
	IGameEventListener2 *pGameClient = reinterpret_cast<IGameEventListener2 *>(reinterpret_cast<intptr_t>(pClient) - sizeof(void *));
	pGameClient->FireGameEvent(pEvent);
}

CTFMatchmaking *TFMatchmaking()
{
	static CTFMatchmaking s_TFMatchmaking;
	return &s_TFMatchmaking;
}

// ------------------------------------------------------------------------
// Regular messages the server sends (Check the source code for "BSendMessage")
// ------------------------------------------------------------------------
// k_EMsgGC_Halloween_Merasmus2012: Sent every time Merasmus despawns, with damage, class, etc statistics
// k_EMsgGC_Halloween_UpdateMerasmusLootLevel: Used for your Merasmus skull level
// k_EMsgGC_Duel_Results: For duel results
// k_EMsgGCGameServerMatchmakingStatus: The current matchmaking status of server, reserved, if its requesting players, etc
// k_EMsgGC_DailyCompetitiveStatsRollup: Used exclusively in Competitive mode to give out medals, response via k_EMsgGC_DailyCompetitiveStatsRollup_Response but not required
// k_EMsgGCVerifyCacheSubscription: Sent by the server if a client loadout is unavailable
// k_EMsgGC_GameServer_UseServerModificationItem_Response: Eternaween vote result or if it failed
// k_EMsgGC_War_IndividualUpdate: Telling the GC how much score someone earned for a war
// k_EMsgGCServerHello: Sent by the server when it is not yet connected to the GC, response via k_EMsgGCServerWelcome
// k_EMsgGCQuestObjective_PointsChange: Telling the GC how much quest progress a client has earned, response via k_EMsgGCQuestObjective_PointsChange
// k_EMsgGCQuestStrangeEvent: For party member assists in quests
// k_EMsgGC_GameServer_ServerModificationItemExpired: Sent when eternaween has expired
// k_EMsgGC_IncrementKillCountAttribute: For Strange weapons/cosmetics
// k_EMsgGC_TrackUniquePlayerPairEvent: ??? (Not used anymore I think)
// k_EMsgGC_UpdatePeriodicEvent: ??? (Not used anymore I think)
// k_EMsgGCCoaching_CoachJoined: Telling the GC that a coach has joined
// k_EMsgGC_IncrementKillCountAttribute_Multiple: Same as k_EMsgGC_IncrementKillCountAttribute but multiple increments at once for multiple clients
// k_ESOMsg_CacheSubscriptionRefresh: Response to k_ESOMsg_CacheSubscriptionCheck
REGISTER_MATCHMAKING_JOB(CMsgGameServerMatchmakingStatus, k_EMsgGCGameServerMatchmakingStatus)
{
	const std::string &state = ServerMatchmakingState_Name(body.matchmaking_state());
	Msg("[k_EMsgGCGameServerMatchmakingStatus] Matchmaking State: %s\n", state.c_str());

	switch (body.matchmaking_state())
	{
		case ServerMatchmakingState_INVALID:
		case ServerMatchmakingState_NOT_PARTICIPATING:
		case ServerMatchmakingState_EMPTY:
		{
			// Server shouldn't have a lobby, so clear it out if we have one
			MatchmakingLobby()->Remove();
			MatchmakingParty()->RemoveAll();
			break;
		}
		case ServerMatchmakingState_ACTIVE_MATCH_REQUESTING_LATE_JOIN:
		case ServerMatchmakingState_ACTIVE_MATCH:
		{
			MatchmakingLobby()->SetState(CSOTFGameServerLobby_State_RUN, false);

			int count = body.players_size();
			for (int i = 0; i < count; i++)
			{
				const CMsgGameServerMatchmakingStatus_Player &p       = body.players(i);
				CTFLobbyPlayerProto                          *pPlayer = MatchmakingLobby()->FindPlayer(p.steam_id());
				if (!pPlayer)
				{
					Warning("[k_EMsgGCGameServerMatchmakingStatus] Server sent unknown player %" PRIu64 "\n", p.steam_id());

					CSOTFParty *party = MatchmakingParty()->FindParty(p.steam_id());
					if (party)
						MatchmakingParty()->RemoveMember(*party, p.steam_id());
					continue;
				}

				switch (p.connect_state())
				{
					case CMsgGameServerMatchmakingStatus_PlayerConnectState_CONNECTED:
					{
						MatchmakingLobby()->SetPlayerState(*pPlayer, CTFLobbyPlayerProto_ConnectState_CONNECTED, false);
						break;
					}
					case CMsgGameServerMatchmakingStatus_PlayerConnectState_RESERVED:
					{
						MatchmakingLobby()->SetPlayerState(*pPlayer, CTFLobbyPlayerProto_ConnectState_RESERVED, false);
						break;
					}
					default:
					{
						Warning("[k_EMsgGCGameServerMatchmakingStatus] Server sent unknown player connect state for %" PRIu64 "\n", p.steam_id());
						break;
					}
				}
			}
			MatchmakingLobby()->ForceUpdate();
			break;
		}
		default:
		{
			Warning("[k_EMsgGCGameServerMatchmakingStatus] Invalid matchmaking state sent %d\n", static_cast<int>(body.matchmaking_state()));
			break;
		}
	}
	return true;
}

REGISTER_MATCHMAKING_JOB(CMsgGCQuestObjective_PointsChange, k_EMsgGCQuestObjective_PointsChange)
{
	Msg("[k_EMsgGCQuestObjective_PointsChange] Client %" PRIu64 " progressed mission %" PRIu64 "\n", body.owner_steamid(), body.quest_id());

	// Not sure on the details, just send back the exact same message
	GameCoordinatorProxy()->SendMessageToServer(k_EMsgGCQuestObjective_PointsChange, body);
	return true;
}

// ------------------------------------------------------------------------
// Job messages the server sends (Check the source code for "CJobReliableMessageBase")
// ------------------------------------------------------------------------
// k_EMsgGCVoteKickPlayerRequest -> k_EMsgGCVoteKickPlayerRequestResponse: A client wants to kick another client, can they do that?
// k_EMsgGC_ProcessMatchVoteKick -> k_EMsgGC_ProcessMatchVoteKickResponse: Vote kick result, target is only actually kicked when the response is received, the GC can override the result
// k_EMsgGCPlayerLeftMatch -> k_EMsgGCPlayerLeftMatchResponse: A client left the match, on their own, kicked, whatever
// k_EMsgGC_NewMatchForLobbyRequest -> k_EMsgGC_NewMatchForLobbyResponse: Map vote has finished at end of match, server wants a new match for this lobby
// k_EMsgGCMvMVictory -> k_EMsgGCMvMVictoryReply: Clients have successfully beaten an MvM mission
// k_EMsgGC_Match_Result -> k_EMsgGC_Match_ResultResponse: Casual/Competitive match has ended
// k_EMsgGCGameServerKickingLobby -> k_EMsgGCGameServerKickingLobbyResponse: Something has gone wrong, the server is aborting
// k_EMsgGC_ChangeMatchPlayerTeamsRequest -> k_EMsgGC_ChangeMatchPlayerTeamsResponse: Autobalance, vscript, etc
REGISTER_MATCHMAKING_JOB(CMsgGC_TFVoteKickPlayerRequest, k_EMsgGCVoteKickPlayerRequest)
{
	const std::string &reasonStr = TFVoteKickReason_Name(body.reason());
	Msg("[k_EMsgGCVoteKickPlayerRequest] %" PRIu64 " is kicking %" PRIu64 ": %s\n", body.voter_id(), body.target_id(), reasonStr.c_str());

	CMsgGC_VoteKickPlayerRequestResponse response;
	response.set_allowed(true); // We allow everyone to kick everyone
	response.set_target_inhibit(body.target_id());
	response.set_voter_inhibit(body.voter_id());

	GameCoordinatorProxy()->SendResponseToServer(k_EMsgGCVoteKickPlayerRequestResponse, header.job_id_source(), response);
	return true;
}

REGISTER_MATCHMAKING_JOB(CMsgProcessMatchVoteKick, k_EMsgGC_ProcessMatchVoteKick)
{
	const std::string &reasonStr = TFVoteKickReason_Name(body.reason());
	Msg("[k_EMsgGC_ProcessMatchVoteKick] %" PRIu64 " is kicking %" PRIu64 ": %s - Vote %s with %d votes\n", body.initiator_steam_id(), body.target_steam_id(), reasonStr.c_str(), body.default_pass() ? "passed" : "failed", body.votes_size());

	CMsgProcessMatchVoteKickResponse response;
	response.set_rip(body.default_pass()); // We just let the vote majority decide
	GameCoordinatorProxy()->SendResponseToServer(k_EMsgGC_ProcessMatchVoteKickResponse, header.job_id_source(), response);
	return true;
}

REGISTER_MATCHMAKING_JOB(CMsgPlayerLeftMatch, k_EMsgGCPlayerLeftMatch)
{
	const std::string &reasonStr = TFMatchLeaveReason_Name(body.leave_reason());
	int                xpEarned  = CalculateXPEarned(body.xp_breakdown());
	Msg("[k_EMsgGCPlayerLeftMatch] %" PRIu64 " has left %s and earned %d xp\n", body.steam_id(), reasonStr.c_str(), xpEarned);

	MatchmakingLobby()->RemovePlayer(body.steam_id());
	CSOTFParty *party = MatchmakingParty()->FindParty(body.steam_id());
	if (party)
		MatchmakingParty()->RemoveMember(*party, body.steam_id());

	// Respond back
	CMsgPlayerLeftMatchResponse response;
	GameCoordinatorProxy()->SendResponseToServer(k_EMsgGCPlayerLeftMatchResponse, header.job_id_source(), response);
	return true;
}

REGISTER_MATCHMAKING_JOB(CMsgGCNewMatchForLobbyRequest, k_EMsgGC_NewMatchForLobbyRequest)
{
	Msg("[k_EMsgGC_NewMatchForLobbyRequest] Server is requesting a new match for lobby %" PRIu64 "\n", body.lobby_id());

	// This only ever comes after match end map vote has completed, which is exclusive to Casual mode
	if (!IsMatchGroupCasual(MatchmakingLobby()->GetMatchGroup()))
	{
		Msg("[k_EMsgGC_NewMatchForLobbyRequest] Server is in match group MvM but trying to request new lobby\n");

		CMsgGCNewMatchForLobbyResponse response;
		response.set_success(false);
		GameCoordinatorProxy()->SendResponseToServer(k_EMsgGC_NewMatchForLobbyResponse, header.job_id_source(), response);
		return true;
	}

	const char *map     = ItemSchema()->GetMapNameFromID(body.next_map_id());
	bool        success = false;
	if (map)
	{
		Msg("[k_EMsgGC_NewMatchForLobbyRequest] Next map: %s\n", map);
		MatchmakingLobby()->ChangeMap(body.next_map_id(), nullptr);
		success = true;
	}
	else
	{
		Msg("[k_EMsgGC_NewMatchForLobbyRequest] Unknown MapID: %d\n", body.next_map_id());
		// Do not send an update, just do nothing. Server will straight up just execute "quit" command*
		// *If the GC responds after the map vote ends but before the map actually changes it will print
		//   a message to all players and then instantly kick them so nobody can see it... They are busy
		//   loading? And then the server will simply reset waiting for the next lobby. Any other
		//   possible outcome will result in the server just instantly executing "quit".
	}

	CMsgGCNewMatchForLobbyResponse response;
	response.set_success(success);
	GameCoordinatorProxy()->SendResponseToServer(k_EMsgGC_NewMatchForLobbyResponse, header.job_id_source(), response);
	return true;
}

REGISTER_MATCHMAKING_JOB(CMsgMvMVictory, k_EMsgGCMvMVictory)
{
	Msg("[k_EMsgGCMvMVictory] MvM mission %s complete (Tour: %s) with %d players\n", body.mission_name().c_str(), body.tour_name_mannup().c_str(), body.players_size());

	// From my quick testing it appears like we should just destroy the lobby
	MatchmakingLobby()->Remove();
	MatchmakingParty()->RemoveAll();

	CMsgMvMMannUpVictoryReply response;
	GameCoordinatorProxy()->SendResponseToServer(k_EMsgGCMvMVictoryReply, header.job_id_source(), response);
	return true;
}

REGISTER_MATCHMAKING_JOB(CMsgGC_Match_Result, k_EMsgGC_Match_Result)
{
	const std::string &statusStr = CMsgGC_Match_Result_Status_Name(body.status());
	Msg("[k_EMsgGC_Match_Result] Match result %s with %d players, winner: %d (RED:%d BLU:%d)\n", statusStr.c_str(), body.players_size(), body.winning_team(), body.red_score(), body.blue_score());

	int size = body.players_size();
	for (int i = 0; i < size; i++)
	{
		const CMsgGC_Match_Result_Player &player = body.players(i);
		Msg("- %" PRIu64 ": %d XP\n", player.steam_id(), CalculateXPEarned(player.xp_breakdown()));
	}

	// We would distribute XP to clients here but since this is server side only we just do nothing
	// Server will send MM Status, Kick Lobby, or New Match message and we'll go from there

	CMsgGC_Match_ResultResponse response;
	GameCoordinatorProxy()->SendResponseToServer(k_EMsgGC_Match_ResultResponse, header.job_id_source(), response);
	return true;
}

REGISTER_MATCHMAKING_JOB(CMsgGameServerKickingLobby, k_EMsgGCGameServerKickingLobby)
{
	Msg("[k_EMsgGCGameServerKickingLobby] Server is kicking lobby %" PRIu64 "\n", body.lobby_id());

	MatchmakingLobby()->Remove();
	MatchmakingParty()->RemoveAll();

	CMsgGameServerKickingLobbyResponse response;
	GameCoordinatorProxy()->SendResponseToServer(k_EMsgGCGameServerKickingLobbyResponse, header.job_id_source(), response);
	return true;
}

REGISTER_MATCHMAKING_JOB(CMsgGCChangeMatchPlayerTeamsRequest, k_EMsgGC_ChangeMatchPlayerTeamsRequest)
{
	Msg("[k_EMsgGC_ChangeMatchPlayerTeamsRequest] Server is changing team of %d players\n", body.member_size());

	for (int i = 0; i < body.member_size(); i++)
	{
		const CMsgGCChangeMatchPlayerTeamsRequest_Member &change = body.member(i);

		CTFLobbyPlayerProto *pPlayer = MatchmakingLobby()->FindPlayer(change.member_id());
		if (!pPlayer)
		{
			Warning("[k_EMsgGC_ChangeMatchPlayerTeamsRequest] Server sent unknown player %" PRIu64 "\n", change.member_id());
			continue;
		}

		MatchmakingLobby()->ChangePlayerTeam(*pPlayer, change.new_team(), false);
	}
	MatchmakingLobby()->ForceUpdate();

	CMsgGCChangeMatchPlayerTeamsResponse response;
	response.set_success(true);
	GameCoordinatorProxy()->SendResponseToServer(k_EMsgGC_ChangeMatchPlayerTeamsResponse, header.job_id_source(), response);
	return true;
}

// ------------------------------------------------------------------------
// Messages the GC arbitrarily sends (Check the source code for "GC_REG_JOB")
// ------------------------------------------------------------------------
// k_EMsgGC_Duel_Response: A duel response was given by the target client
// k_EMsgGC_Duel_Request: Someone wants to duel another client
// k_EMsgGC_KickPlayerFromLobby: An admin is kicking a client
// k_EMsgGC_DailyCompetitiveStatsRollup_Response: Response to k_EMsgGC_DailyCompetitiveStatsRollup
// k_EMsgGCRespawnPostLoadoutChange: A client changed their loadout, this tells the server to respawn them if possible
// k_EMsgGCDev_NewItemRequestResponse: ??? (Not used anymore I think)
// k_EMsgGCUpdateItemSchema: Used for dynamic item schema updating by the GC without having to release a game update (For example to remove maps from the matchmaking selection temporarily)
// k_EMsgGCServerWelcome: Response to k_EMsgGCServerHello
// k_EMsgGCServerGoodbye: GC is going offline for maintenance/update/whatever
// k_EMsgGCConVarUpdated: GC is telling the server to set a specific convar
// k_EMsgGCReplicateConVars: Same as k_EMsgGCConVarUpdated but multiple convars
// k_EMsgGCQuestObjective_PointsChange: Response to k_EMsgGCQuestObjective_PointsChange
// k_EMsgGC_GameServer_UseServerModificationItem: The server should create an eternaween vote, servers responds with k_EMsgGC_GameServer_UseServerModificationItem_Response
// k_EMsgGC_GameServer_ModificationItemState: Forcefully enables halloween mode for 2 hours
// k_EMsgGCCoaching_RemoveCurrentCoach: GC wants the server to remove a coach, the student likely requested this
// k_EMsgGCCoaching_CoachJoining: A coach is joining, likely requested by a student
// k_ESOMsg_UpdateMultiple: Updating shared object state
// k_ESOMsg_Update: Updating shared object state
// k_ESOMsg_Destroy: Destroying shared object state
// k_ESOMsg_Create: Creating shared object state
// k_ESOMsg_CacheUnsubscribed: Unsubscribing from shared object state
// k_ESOMsg_CacheSubscriptionCheck: Checking if shared object state is up-to-date, server responds with k_ESOMsg_CacheSubscriptionRefresh if not up-to-date
// k_ESOMsg_CacheSubscribed: Subscribing to a shared object state
CON_COMMAND(sm_casual_kick_client, "Admin remove a client from a match by their SteamID")
{
	CSteamID steamID;
	steamID.SetFromUint64(Q_atoui64(args[1]));
	if (!steamID.IsValid() || !steamID.BIndividualAccount())
	{
		Msg("Invalid SteamID64 entered\n");
		return;
	}

	CMsgGC_KickPlayerFromLobby body;
	body.set_targetid(steamID.ConvertToUint64());
	GameCoordinatorProxy()->SendMessageToServer(k_EMsgGC_KickPlayerFromLobby, body);
}

CON_COMMAND(sm_casual_match_create, "Creates a new match, see 'cfg/casual_example.txt' for details")
{
	if (MatchmakingLobby()->HasLobby())
	{
		Msg("Already have a match, finish it first\n");
		return;
	}

	if (args.ArgC() <= 1)
	{
		Msg("Usage: sm_casual_match_create <file>\n");
		Msg("  Example: sm_casual_match_create cfg/casual_example.txt\n");
		return;
	}

	KeyValuesAD pKV("casual");
	if (!pKV->LoadFromFile(g_pFullFileSystem, args[1], "GAME"))
	{
		Msg("Failed to parse %s\n", args[1]);
		return;
	}

	ETFMatchGroup matchGroup = ETFMatchGroup_FuzzyParse(pKV->GetString("match_group"));
	if (matchGroup == k_eTFMatchGroup_Invalid)
	{
		Msg("Failed to create match, invalid match group %s\n", pKV->GetString("match_group"));
		return;
	}

	int mapID = GetMapID_FuzzyParse(pKV->GetString("map"));
	if (mapID == 0)
	{
		Msg("Failed to create match, invalid map %s\n", pKV->GetString("map"));
		return;
	}

	const char *mission = nullptr;
	if (IsMatchGroupMvM(matchGroup))
	{
		mission = pKV->GetString("mission");
		if (!ItemSchema()->IsValidMission(mission, ItemSchema()->GetMapNameFromID(mapID)))
		{
			Msg("Selected mission %s is invalid for map %s\n", mission, ItemSchema()->GetMapNameFromID(mapID));
			return;
		}
	}

	KeyValues *pKVPlayers = pKV->FindKey("players");
	if (!pKVPlayers)
	{
		Msg("Missing 'players' entry\n");
		return;
	}

	struct Player
	{
		CSteamID           id;
		std::string        name;
		std::optional<int> party;
	};
	std::vector<Player> players;
	FOR_EACH_SUBKEY(pKVPlayers, pKVPlayer)
	{
		Player &p = players.emplace_back();
		p.id.SetFromUint64(Q_atoui64(pKVPlayer->GetName()));
		if (!p.id.IsValid() || !p.id.BIndividualAccount())
		{
			Msg("Invalid SteamID64 %s\n", pKVPlayer->GetName());
			return;
		}

		if (pKVPlayer->GetDataType() != KeyValues::TYPE_NONE)
		{
			// Simple, just id and name
			p.name = pKVPlayer->GetString();
		}
		else
		{
			p.name = pKVPlayer->GetString("name", pKVPlayer->GetName());
			if (KeyValues *pKVParty = pKVPlayer->FindKey("party"))
				p.party = pKVParty->GetInt();
		}
	}

	// Finally create the lobby
	MatchmakingLobby()->Create(matchGroup, false);
	MatchmakingLobby()->ChangeMap(mapID, mission, false);

	struct Party
	{
		CSOTFParty *party;
		TF_GC_TEAM  team;
	};
	std::unordered_map<int, Party> parties;
	for (const Player &entry : players)
	{
		auto it = entry.party.has_value() ? parties.find(entry.party.value()) : parties.end();
		if (it == parties.end())
		{
			// Party does not exist or user wants no party
			CSOTFParty &party = MatchmakingParty()->CreateParty(entry.id, false);
			TF_GC_TEAM  team  = MatchmakingLobby()->GetWeakTeam();

			if (entry.party.has_value())
				parties.insert({entry.party.value(), {&party, team}});

			MatchmakingLobby()->CreatePlayer(entry.id, entry.name.c_str(), team, false);
		}
		else
		{
			// Party exists, add them to it
			MatchmakingParty()->AddMember(*it->second.party, entry.id, false);
			MatchmakingLobby()->CreatePlayer(entry.id, entry.name.c_str(), it->second.team, false);
		}
	}

	// Create all the objects now
	MatchmakingParty()->ForceUpdate(true);
	MatchmakingLobby()->ForceUpdate(true);
}

CON_COMMAND(sm_casual_match_add_player, "Add a player to a match")
{
	if (!MatchmakingLobby()->HasLobby())
	{
		Msg("We have no match, use sm_casual_match_create to create one first\n");
		return;
	}

	if (args.ArgC() <= 2)
	{
		Msg("Usage: sm_casual_match_add_player <steamid> <name> [steamid]\n");
		Msg("  The last argument is the SteamID of the party to join to join the same team\n");
		return;
	}

	CSteamID steamID;
	steamID.SetFromUint64(Q_atoui64(args[1]));
	if (!steamID.IsValid() || !steamID.BIndividualAccount())
	{
		Msg("Invalid SteamID64 %s\n", args[1]);
		return;
	}

	TF_GC_TEAM team = MatchmakingLobby()->GetWeakTeam();
	if (args.ArgC() > 3)
	{
		CSteamID friendSteamID;
		friendSteamID.SetFromUint64(Q_atoui64(args[3]));
		if (!friendSteamID.IsValid() || !friendSteamID.BIndividualAccount())
		{
			Msg("Invalid SteamID64 %s\n", args[3]);
			return;
		}

		CSOTFParty *pParty = MatchmakingParty()->FindParty(friendSteamID);
		if (!pParty)
		{
			Msg("SteamID64 %llu is not in a party, meaning they are not in the match.\n", friendSteamID.ConvertToUint64());
			return;
		}

		CTFLobbyPlayerProto *pLeader = MatchmakingLobby()->FindPlayer(pParty->leader_id());
		if (!pLeader)
		{
			Msg("SteamID64 %llu is in party %" PRIu64 " but the leader is not in the match?\n", friendSteamID.ConvertToUint64(), pParty->leader_id());
			return;
		}

		team = pLeader->team();
		MatchmakingParty()->AddMember(*pParty, steamID);
	}
	else
	{
		// Every player needs to be part of a party
		MatchmakingParty()->CreateParty(steamID);
	}

	MatchmakingLobby()->CreatePlayer(steamID, args[2], team);
}

CON_COMMAND(sm_casual_match_remove_player, "Remove a player from a match, this implies the user has disconnected and abandoned the match")
{
	if (!MatchmakingLobby()->HasLobby())
	{
		Msg("We have no match, use sm_casual_match_create to create one first\n");
		return;
	}

	if (args.ArgC() <= 1)
	{
		Msg("Usage: sm_casual_match_remove_player <steamid>\n");
		return;
	}

	CSteamID steamID;
	steamID.SetFromUint64(Q_atoui64(args[1]));
	if (!steamID.IsValid() || !steamID.BIndividualAccount())
	{
		Msg("Invalid SteamID64 %s\n", args[1]);
		return;
	}

	CTFLobbyPlayerProto *pPlayer = MatchmakingLobby()->FindPlayer(steamID);
	if (!pPlayer)
	{
		Msg("SteamID64 %llu is not in this match\n", steamID.ConvertToUint64());
		return;
	}

	MatchmakingLobby()->RemovePlayer(steamID);
	CSOTFParty *pParty = MatchmakingParty()->FindParty(steamID);
	if (pParty)
		MatchmakingParty()->RemoveMember(*pParty, steamID);
}
