#include "itemschema.h"
#include "helpers.h"
#include <KeyValues.h>
#include <filesystem.h>
#include <utlbuffer.h>

DETOUR_DECL_MEMBER1(Detour_CTFItemSchema_GetMasterMapDefByName, const CItemSchema::MapDef_t *, const char *, pszSearchName)
{
	const CItemSchema::MapDef_t *pMapDef = ItemSchema()->GetValveOverrideMapDefFromName(pszSearchName);
	if (pMapDef)
		return pMapDef;
	return (DETOUR_MEMBER_CALL(Detour_CTFItemSchema_GetMasterMapDefByName))(pszSearchName);
}

DETOUR_DECL_MEMBER1(Detour_CTFItemSchema_GetMasterMapDefByIndex, const CItemSchema::MapDef_t *, uint32_t, unIndex)
{
	const CItemSchema::MapDef_t *pMapDef = ItemSchema()->GetValveOverrideMapDefFromID(unIndex);
	if (pMapDef)
		return pMapDef;
	return (DETOUR_MEMBER_CALL(Detour_CTFItemSchema_GetMasterMapDefByIndex))(unIndex);
}

CItemSchema::CItemSchema()
    : m_Detour_CTFItemSchema_GetMasterMapDefByName(nullptr),
      m_Detour_CTFItemSchema_GetMasterMapDefByIndex(nullptr)
{
}

bool CItemSchema::Init(char *error, size_t maxlength)
{
	// Does not account for GC dynamic updates, oh well
	KeyValuesAD pKV("items_game");
	if (!pKV->LoadFromFile(g_pFullFileSystem, "scripts/items/items_game.txt", "GAME"))
	{
		Q_snprintf(error, maxlength, "Failed to parse items_game.txt");
		return false;
	}

	KeyValues *pKVMaps = pKV->FindKey("master_maps_list");
	if (!pKVMaps)
	{
		Q_snprintf(error, maxlength, "Missing 'master_maps_list' entry");
		return false;
	}

	FOR_EACH_TRUE_SUBKEY(pKVMaps, pKVMap)
	{
		if (Q_strcmp(pKVMap->GetName(), "0") == 0 && Q_strcmp(pKVMap->GetString("name"), "Missing") == 0)
			continue; // We just ignore this

		Map_t &map = m_vecMaps.emplace_back();
		map.id     = Q_atoi(pKVMap->GetName());

		if (map.id == 0)
		{
			Q_snprintf(error, maxlength, "Failed to parse MapID: %s", pKVMap->GetName());
			return false;
		}

		map.name = pKVMap->GetString("name");
		if (map.name.str.empty())
		{
			Q_snprintf(error, maxlength, "Failed to parse MapID: %s", pKVMap->GetName());
			return false;
		}

		KeyValues *pKVTags = pKVMap->FindKey("rolling_match_tags");
		if (pKVTags)
		{
			FOR_EACH_SUBKEY(pKVTags, pKVTag)
			{
				Map_t::Tag_t &tag = map.vecTags.emplace_back();
				tag.name          = pKVTag->GetName();
				tag.weight        = 0.0f;
			}
		}

		pKVTags = pKVMap->FindKey("rolling_match_target_tags");
		if (pKVTags)
		{
			FOR_EACH_SUBKEY(pKVTags, pKVTag)
			{
				Map_t::Tag_t &tag = map.vecNextTags.emplace_back();
				tag.name          = pKVTag->GetName();
				tag.weight        = pKVTag->GetFloat("weight");
			}
		}
	}

	KeyValues *pKVMvMMaps = pKV->FindKey("mvm_maps");
	if (!pKVMvMMaps)
	{
		Q_snprintf(error, maxlength, "Missing 'mvm_maps' entry");
		return false;
	}

	FOR_EACH_TRUE_SUBKEY(pKVMvMMaps, pKVMap)
	{
		KeyValues *pKVMissions = pKVMap->FindKey("missions");
		if (!pKVMissions)
		{
			Q_snprintf(error, maxlength, "Missing 'missions' entry for %s", pKVMap->GetName());
			return false;
		}

		FOR_EACH_TRUE_SUBKEY(pKVMissions, pKVMission)
		{
			Mission_t &mission = m_vecMissions.emplace_back();
			mission.map        = pKVMap->GetName();
			mission.mission    = pKVMission->GetName();
			mission.tour       = std::nullopt;
		}
	}

	KeyValues *pKVMvMTours = pKV->FindKey("mvm_tours");
	if (!pKVMvMTours)
	{
		Q_snprintf(error, maxlength, "Missing 'mvm_tours' entry");
		return false;
	}

	FOR_EACH_TRUE_SUBKEY(pKVMvMTours, pKVTour)
	{
		KeyValues *pKVMissions = pKVTour->FindKey("missions");
		if (!pKVMissions)
		{
			Q_snprintf(error, maxlength, "Missing 'missions' entry for %s", pKVTour->GetName());
			return false;
		}

		FOR_EACH_SUBKEY(pKVMissions, pKVMission)
		{
			auto it = std::find_if(m_vecMissions.begin(), m_vecMissions.end(), [name = pKVMission->GetName()](const Mission_t &mission) -> bool {
				return mission.mission.IsEqual(name);
			});
			if (it != m_vecMissions.end())
			{
				it->tour = pKVTour->GetName();
			}
			else
			{
				Q_snprintf(error, maxlength, "Mann Up mission %s has no associated map\n", pKVMission->GetName());
				return false;
			}
		}
	}

	// Hooks
	m_Detour_CTFItemSchema_GetMasterMapDefByName = DETOUR_CREATE_MEMBER(Detour_CTFItemSchema_GetMasterMapDefByName, "CTFItemSchema::GetMasterMapDefByName");
	if (!m_Detour_CTFItemSchema_GetMasterMapDefByName)
	{
		smutils->Format(error, maxlength, "Failed to create CTFItemSchema::GetMasterMapDefByName detour");
		return false;
	}

	m_Detour_CTFItemSchema_GetMasterMapDefByName->EnableDetour();

	m_Detour_CTFItemSchema_GetMasterMapDefByIndex = DETOUR_CREATE_MEMBER(Detour_CTFItemSchema_GetMasterMapDefByIndex, "CTFItemSchema::GetMasterMapDefByIndex");
	if (!m_Detour_CTFItemSchema_GetMasterMapDefByIndex)
	{
		smutils->Format(error, maxlength, "Failed to create CTFItemSchema::GetMasterMapDefByIndex detour");
		return false;
	}

	m_Detour_CTFItemSchema_GetMasterMapDefByIndex->EnableDetour();

	return true;
}

void CItemSchema::Shutdown()
{
	if (m_Detour_CTFItemSchema_GetMasterMapDefByName)
	{
		m_Detour_CTFItemSchema_GetMasterMapDefByName->Destroy();
		m_Detour_CTFItemSchema_GetMasterMapDefByName = nullptr;
	}

	if (m_Detour_CTFItemSchema_GetMasterMapDefByIndex)
	{
		m_Detour_CTFItemSchema_GetMasterMapDefByIndex->Destroy();
		m_Detour_CTFItemSchema_GetMasterMapDefByIndex = nullptr;
	}
}

const char *CItemSchema::GetMapNameFromID(int id) const
{
	auto it = std::find_if(m_vecMaps.begin(), m_vecMaps.end(), [id](const Map_t &map) -> bool {
		return map.id == id;
	});
	if (it != m_vecMaps.end())
		return it->name.str.c_str();

	const CItemSchema::MapDef_t *pMapDef = GetValveOverrideMapDefFromID(id);
	if (pMapDef)
		return pMapDef->pszMapName;

	return nullptr;
}

int CItemSchema::GetMapIDFromName(const char *name) const
{
	auto it = std::find_if(m_vecMaps.begin(), m_vecMaps.end(), [name](const Map_t &map) -> bool {
		return map.name.IsEqual(name);
	});
	if (it != m_vecMaps.end())
		return it->id;

	const CItemSchema::MapDef_t *pMapDef = GetValveOverrideMapDefFromName(name);
	if (pMapDef)
		return pMapDef->m_nDefIndex;

	return 0;
}

bool CItemSchema::GetMapNextMaps(int currentMapID, std::array<int, 3> &nextMaps, bool firstMapSame, bool allowDuplicate) const
{
	const MapDef_t *pMapDef = GetValveOverrideMapDefFromID(currentMapID);
	if (pMapDef)
	{
		nextMaps.fill(currentMapID);
		return true;
	}

	auto it = std::find_if(m_vecMaps.begin(), m_vecMaps.end(), [currentMapID](const Map_t &map) -> bool {
		return map.id == currentMapID;
	});
	if (it == m_vecMaps.end())
	{
		Warning("Could not find map id %d\n", currentMapID);
		nextMaps.fill(currentMapID);
		return false;
	}

	if (it->vecNextTags.empty())
	{
		Warning("Map %s(%d) does not have any next tags %s\n", GetMapNameFromID(currentMapID), currentMapID, it->name.str.c_str());
		nextMaps.fill(currentMapID);
		return false;
	}

	const auto GetRandomMapWithTag = [this](size_t tag) -> int {
		std::vector<int> potentialMaps;
		potentialMaps.reserve(m_vecMaps.size());

		for (const Map_t &map : m_vecMaps)
		{
			for (const CItemSchema::Map_t::Tag_t &mapTag : map.vecTags)
			{
				if (mapTag.name.IsEqual(tag))
				{
					potentialMaps.push_back(map.id);
					break;
				}
			}
		}

		if (potentialMaps.empty())
			return 0;

		size_t index = GetRandomNumber<size_t>(0, potentialMaps.size() - 1);
		return potentialMaps[index];
	};

	// Set the first map to ourselves if requested, then skip the first index
	if (firstMapSame)
		nextMaps[0] = currentMapID;

	int duplicateCount = 0; // Prevent infinite loops if we don't have enough maps for some reason
	for (int i = firstMapSame ? 1 : 0; i < nextMaps.size(); i++)
	{
		// To be closer to reality this should be weighted but this is just for testing so whatever
		size_t index = GetRandomNumber<size_t>(0, it->vecNextTags.size() - 1);
		int    mapID = GetRandomMapWithTag(it->vecNextTags[index].name.hash);
		if (mapID == 0)
		{
			Warning("Failed to get random next map for tag %s (%s)\n", it->vecNextTags[index].name.str.c_str(), it->name.str.c_str());
			nextMaps[i] = currentMapID;
			continue;
		}

		if (!allowDuplicate)
		{
			static constexpr int MAX_DUPLICATE_TRIES = 20;
			if (duplicateCount > MAX_DUPLICATE_TRIES)
			{
				Warning("Duplicate next maps is disallowed but we failed to get unique next map for tag %s (%s) after %d tries\n", it->vecNextTags[index].name.str.c_str(), it->name.str.c_str(), MAX_DUPLICATE_TRIES);
			}
			else
			{
				bool contains = false;
				for (int id : nextMaps)
				{
					if (id == mapID)
					{
						contains = true;
						break;
					}
				}
				if (contains)
				{
					i--;
					duplicateCount++;
					continue;
				}
			}
		}

		nextMaps[i]    = mapID;
		duplicateCount = 0;
	}

	return true;
}

bool CItemSchema::IsValidMission(const char *mission) const
{
	if (!mission)
		return false;

	for (const Mission_t &m : m_vecMissions)
	{
		if (m.mission.IsEqual(mission))
			return true;
	}
	return false;
}

bool CItemSchema::IsValidMission(const char *mission, const char *map) const
{
	if (!mission || !map)
		return false;

	for (const Mission_t &m : m_vecMissions)
	{
		if (m.mission.IsEqual(mission) && m.map.IsEqual(map))
			return true;
	}
	return false;
}

const char *CItemSchema::GetMannUpTourForMission(const char *mission) const
{
	if (!mission)
		return nullptr;

	for (const Mission_t &m : m_vecMissions)
	{
		if (m.tour.has_value() && m.mission.IsEqual(mission))
			return m.tour->str.c_str();
	}
	return nullptr;
}

const char *CItemSchema::GetMannUpTourForMission(const char *mission, const char *map) const
{
	if (!mission || !map)
		return nullptr;

	for (const Mission_t &m : m_vecMissions)
	{
		if (m.tour.has_value() && m.mission.IsEqual(mission) && m.map.IsEqual(map))
			return m.tour->str.c_str();
	}
	return nullptr;
}

const CItemSchema::MapDef_t *CItemSchema::GetValveOverrideMapDefFromName(const char *name) const
{
	// For workshop maps this might be "workshop/plr_highertower.ugc899335714" or "workshop/899335714"
	// Bruh...
	uint64_t workshopID = GetWorkshopMapID(name);

	for (const std::unique_ptr<MapDef_t> &entry : m_vecValveOverrides)
	{
		if (workshopID > 0)
		{
			// Check for workshop
			if (GetWorkshopMapID(entry->pszMapName) == workshopID)
				return entry.get();
		}
		else
		{
			// Old school check
			if (Q_stricmp(entry->pszMapName, name) == 0)
				return entry.get();
		}
	}
	return nullptr;
}

const CItemSchema::MapDef_t *CItemSchema::GetValveOverrideMapDefFromID(int mapID) const
{
	for (const std::unique_ptr<MapDef_t> &entry : m_vecValveOverrides)
	{
		if (entry->m_nDefIndex == mapID)
			return entry.get();
	}
	return nullptr;
}

int CItemSchema::GetHighestMapID() const
{
	int highest = 0;
	for (const Map_t &entry : m_vecMaps)
	{
		if (entry.id > highest)
			highest = entry.id;
	}
	for (const std::unique_ptr<MapDef_t> &entry : m_vecValveOverrides)
	{
		if (entry->m_nDefIndex > highest)
			highest = entry->m_nDefIndex;
	}
	return highest;
}

int CItemSchema::AddValveOverrideMapDef(const char *name)
{
	int mapID = GetHighestMapID() + 1;

	std::unique_ptr<MapDef_t> pMapDef = std::make_unique<MapDef_t>();
	pMapDef->m_nDefIndex              = mapID;
	pMapDef->mapNameHolder            = name;
	pMapDef->pszMapName               = pMapDef->mapNameHolder.c_str();

	m_vecValveOverrides.push_back(std::move(pMapDef));
	return mapID;
}

CItemSchema *ItemSchema()
{
	static CItemSchema s_ItemSchema;
	return &s_ItemSchema;
}

CON_COMMAND(sm_casual_itemschema_test_next_maps, "Test the next maps algorithm")
{
	if (args.ArgC() <= 1)
	{
		Msg("Usage: sm_casual_itemschema_test_next_maps <map>\n");
		return;
	}

	int mapID = GetMapID_FuzzyParse(args[1]);
	if (mapID == 0)
	{
		Msg("Invalid map %s\n", args[1]);
		return;
	}

	std::array<int, 3> nextMaps;
	if (!ItemSchema()->GetMapNextMaps(mapID, nextMaps))
	{
		Msg("Failed to get next maps for %s\n", args[1]);
		return;
	}

	Msg("Next maps from %s(%d):\n", ItemSchema()->GetMapNameFromID(mapID), mapID);
	for (int id : nextMaps)
		Msg("- %s(%d)\n", ItemSchema()->GetMapNameFromID(id), id);
}

CON_COMMAND(sm_casual_itemschema_add_custom_map, "Adds support for a custom map")
{
	if (args.ArgC() <= 1)
	{
		Msg("Usage: sm_casual_itemschema_add_custom_map <map>\n");
		Msg("  The ID and map name must be unique\n");
		Msg("  The optional tag is an arbitrary number based on internal TF2 parsing\n");
		Msg("  Example: sm_casual_itemschema_add_custom_map plr_highertower\n");
		Msg("  Note: The map will always roll into itself for the match end map vote\n");
		Msg("  Note: Clients will not be able to see the map in the UI, it will just say 'Missing'\n");
		return;
	}

	const char *name = args[1];
	if (ItemSchema()->GetMapIDFromName(name) > 0)
	{
		Msg("A map with the name %s already exists\n", name);
		return;
	}

	int mapID = ItemSchema()->AddValveOverrideMapDef(name);
	Msg("Successfully added %s as %d\n", name, mapID);
}
