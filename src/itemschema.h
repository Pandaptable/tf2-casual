#pragma once

#include <CDetour/detours.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

class CItemSchema
{
public:
	// Copied from tf_item_schema.h
	struct MapDef_t
	{
		struct WeightedNextMapCandidates_t
		{
			uint32_t m_nDefIndex;
			float    m_flWeight;
		};

		struct WeightedNextMapTargets_t
		{
			int32_t m_tag;
			float   m_flWeight;
		};

		MapDef_t()
		{
			std::memset(this, 0, sizeof(MapDef_t));
		}

		uint8_t                                 mapStampDef[24]; // 24 bytes: CSchemaFieldHandle<CEconItemDefinition>
		uint32_t                                m_nDefIndex;
		const char                             *pszMapName;
		const char                             *pszMapNameLocKey;
		const char                             *pszAuthorsLocKey;
		const char                             *pszStrangePrefixLocKey;
		uint32_t                                m_nStatsIdentifier;
		CUtlVector<int32_t>                     m_vecAssociatedGameCategories;
		CUtlVector<int32_t>                     vecTags;
		CUtlVector<WeightedNextMapCandidates_t> m_vecRollingMatchMaps;
		CUtlVector<int32_t>                     m_vecRollingMatchTags;
		CUtlVector<WeightedNextMapTargets_t>    m_vecRollingMatchTargets;

		// Extra stuff for me
		std::string mapNameHolder;
	};
	static_assert(sizeof(MapDef_t) == 232 + sizeof(std::string));

	enum ECaseSensitivity
	{
		k_ECaseSensitivity_Sensitive = 0,
		k_ECaseSensitivity_Insensitive,
	};

	template<ECaseSensitivity CaseInsensitive = k_ECaseSensitivity_Insensitive>
	struct HashedString
	{
		std::string str  = "";
		size_t      hash = 0;

		HashedString()
		{
			ComputeHash();
		}

		HashedString(const std::string &s)
		    : str(s)
		{
			ComputeHash();
		}

		void ComputeHash()
		{
			if constexpr (CaseInsensitive == k_ECaseSensitivity_Insensitive)
			{
				std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) {
					return std::tolower(c);
				});
			}
			hash = std::hash<std::string> {}(str);
		}

		bool IsEqual(const HashedString<CaseInsensitive> &other) const
		{
			return hash == other.hash;
		}

		bool IsEqual(const std::string &other) const
		{
			if constexpr (CaseInsensitive == k_ECaseSensitivity_Insensitive)
			{
				std::string copy = other;
				std::transform(copy.begin(), copy.end(), copy.begin(), [](unsigned char c) {
					return std::tolower(c);
				});
				return hash == std::hash<std::string> {}(copy);
			}
			else
			{
				return hash == std::hash<std::string> {}(other);
			}
		}

		bool IsEqual(size_t other) const
		{
			return hash == other;
		}

		HashedString<CaseInsensitive> &operator=(const std::string &s)
		{
			str = s;
			ComputeHash();
			return *this;
		}
	};

private:
	struct Map_t
	{
		struct Tag_t
		{
			HashedString<> name;
			float          weight;
		};

		int                id;
		HashedString<>     name;
		std::vector<Tag_t> vecTags;     // Weight is always 0 here
		std::vector<Tag_t> vecNextTags; // The map category we can roll into at match end
	};
	std::vector<Map_t> m_vecMaps;

	struct Mission_t
	{
		HashedString<>                map;
		HashedString<>                mission;
		std::optional<HashedString<>> tour;
	};
	std::vector<Mission_t> m_vecMissions;

	CDetour                               *m_Detour_CTFItemSchema_GetMasterMapDefByName;
	CDetour                               *m_Detour_CTFItemSchema_GetMasterMapDefByIndex;
	std::vector<std::unique_ptr<MapDef_t>> m_vecValveOverrides; // Not sure if this needs to be a unique_ptr

public:
	CItemSchema();
	bool            Init(char *error, size_t maxlength);
	void            Shutdown();
	const char     *GetMapNameFromID(int id) const;
	int             GetMapIDFromName(const char *name) const;
	bool            GetMapNextMaps(int id, std::array<int, 3> &nextMaps, bool firstMapSame = true, bool allowDuplicate = false) const;
	bool            IsValidMission(const char *mission) const;
	bool            IsValidMission(const char *mission, const char *map) const;
	const char     *GetMannUpTourForMission(const char *mission) const;
	const char     *GetMannUpTourForMission(const char *mission, const char *map) const;
	const MapDef_t *GetValveOverrideMapDefFromName(const char *name) const;
	const MapDef_t *GetValveOverrideMapDefFromID(int mapID) const;
	int             GetHighestMapID() const;
	int             AddValveOverrideMapDef(const char *name);
};

CItemSchema *ItemSchema();
