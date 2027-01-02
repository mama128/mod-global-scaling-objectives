/*
 * Copyright (C) 2016-2026 AzerothCore <http://www.azerothcore.org/>
 * Licensed under the AGPL v3 licenrse.
 */

#include "GlobalScalingObjectives.hpp"
#include "ScriptedCreature.h"
#include "TemporarySummon.h"
#include "LootMgr.h"
#include "SpellDefines.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SpellAuras.h"
#include "Log.h"
#include "Map.h"
#include "Group.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "Cell.h"
#include "CellImpl.h"
#include "Opcodes.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"
#include "ObjectMgr.h"
#include "ObjectAccessor.h"
#include "Random.h"
#include "World.h"
#if __has_include("WorldConfig.h")
#include "WorldConfig.h"
#endif
#include "DBCStores.h"
#include "SharedDefines.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <list>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <sstream>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{
    class ObjCallbackEvent : public BasicEvent
    {
    public:
        explicit ObjCallbackEvent(std::function<void()> cb) : _cb(std::move(cb)) { }

        bool Execute(uint64, uint32) override
        {
            if (_cb)
                _cb();
            return true;
        }

        bool IsDeletable() const override { return true; }

    private:
        std::function<void()> _cb;
    };

    // Clean melee-only AI for TempSummon Nemesis Bounties & Escorts:
    // blocks any native scripts while keeping aggro, chasing, melee attacks, and evade reset intact.
    class BountyBlankAI : public ScriptedAI
    {
    public:
        explicit BountyBlankAI(Creature* creature) : ScriptedAI(creature) { }

        void Reset() override { }

        void UpdateAI(uint32 /*diff*/) override
        {
            if (!UpdateVictim())
                return;

            DoMeleeAttackIfReady();
        }
    };

    template <typename T, typename = void>
    struct HasCreatureDataId1 : std::false_type {};
    template <typename T>
    struct HasCreatureDataId1<T, std::void_t<decltype(std::declval<T const&>().id1)>> : std::true_type {};

    template <typename T, typename = void>
    struct HasCreatureDataId : std::false_type {};
    template <typename T>
    struct HasCreatureDataId<T, std::void_t<decltype(std::declval<T const&>().id)>> : std::true_type {};

    template <typename T>
    uint32 GetCreatureDataEntrySafe(T const& data)
    {
        if constexpr (HasCreatureDataId1<T>::value)
            return data.id1;
        else if constexpr (HasCreatureDataId<T>::value)
            return data.id;
        else
            return 0u;
    }

    template <typename T, typename = void>
    struct HasSpellSchoolImmuneMask : std::false_type {};
    template <typename T>
    struct HasSpellSchoolImmuneMask<T, std::void_t<decltype(std::declval<T const&>().SpellSchoolImmuneMask)>> : std::true_type {};

    template <typename T>
    uint32 GetSchoolImmuneMaskSafe(T const& tpl)
    {
        if constexpr (HasSpellSchoolImmuneMask<T>::value)
            return tpl.SpellSchoolImmuneMask;
        else
            return 0u;
    }

    template <typename T, typename = void>
    struct HasDamageModifier : std::false_type {};
    template <typename T>
    struct HasDamageModifier<T, std::void_t<decltype(std::declval<T&>().DamageModifier)>> : std::true_type {};

    template <typename T, typename = void>
    struct HasDmgMultiplier : std::false_type {};
    template <typename T>
    struct HasDmgMultiplier<T, std::void_t<decltype(std::declval<T&>().dmg_multiplier)>> : std::true_type {};

    template <typename T, typename = void>
    struct HasModHealthExtra : std::false_type {};
    template <typename T>
    struct HasModHealthExtra<T, std::void_t<decltype(std::declval<T&>().ModHealthExtra)>> : std::true_type {};

    template <typename T, typename = void>
    struct HasBaseAttackTime : std::false_type {};
    template <typename T>
    struct HasBaseAttackTime<T, std::void_t<decltype(std::declval<T&>().BaseAttackTime)>> : std::true_type {};

    template <typename T, typename = void>
    struct HasUnitClass : std::false_type {};
    template <typename T>
    struct HasUnitClass<T, std::void_t<decltype(std::declval<T&>().unit_class)>> : std::true_type {};

    template <typename T>
    float GetDamageModSafe(T const& tpl)
    {
        if constexpr (HasDamageModifier<T>::value)
            return tpl.DamageModifier;
        else if constexpr (HasDmgMultiplier<T>::value)
            return tpl.dmg_multiplier;
        else
            return 1.0f;
    }

    template <typename T>
    void SetDamageModSafe(T& tpl, float val)
    {
        if constexpr (HasDamageModifier<T>::value)
            tpl.DamageModifier = val;
        else if constexpr (HasDmgMultiplier<T>::value)
            tpl.dmg_multiplier = val;
    }

    template <typename T>
    float GetModHealthExtraSafe(T const& tpl)
    {
        if constexpr (HasModHealthExtra<T>::value)
            return tpl.ModHealthExtra;
        else
            return 1.0f;
    }

    template <typename T>
    void SetModHealthExtraSafe(T& tpl, float val)
    {
        if constexpr (HasModHealthExtra<T>::value)
            tpl.ModHealthExtra = val;
    }

    template <typename T>
    uint32 GetBaseAttackTimeSafe(T const& tpl)
    {
        if constexpr (HasBaseAttackTime<T>::value)
            return tpl.BaseAttackTime;
        else
            return 2000u;
    }

    template <typename T>
    void SetBaseAttackTimeSafe(T& tpl, uint32 val)
    {
        if constexpr (HasBaseAttackTime<T>::value)
            tpl.BaseAttackTime = val;
    }

    template <typename T>
    uint32 GetUnitClassSafe(T const& tpl)
    {
        if constexpr (HasUnitClass<T>::value)
            return static_cast<uint32>(tpl.unit_class);
        else
            return 1u;
    }

    template <typename T>
    void SetUnitClassSafe(T& tpl, uint32 val)
    {
        if constexpr (HasUnitClass<T>::value)
            tpl.unit_class = static_cast<decltype(tpl.unit_class)>(val);
    }

    void SetUnitFactionSafe(Unit* unit, uint32 factionId)
    {
        if (unit)
            unit->SetFaction(factionId);
    }

    template <typename M, typename = void>
    struct HasMapIsUnderWater4 : std::false_type {};
    template <typename M>
    struct HasMapIsUnderWater4<M, std::void_t<decltype(std::declval<M const*>()->IsUnderWater(uint32(0), 0.0f, 0.0f, 0.0f))>> : std::true_type {};

    template <typename M, typename = void>
    struct HasMapIsUnderWater3 : std::false_type {};
    template <typename M>
    struct HasMapIsUnderWater3<M, std::void_t<decltype(std::declval<M const*>()->IsUnderWater(0.0f, 0.0f, 0.0f))>> : std::true_type {};

    template <typename M>
    bool IsUnderWaterSafe(M const* map, uint32 phase, float x, float y, float z)
    {
        if (!map)
            return false;
        if constexpr (HasMapIsUnderWater4<M>::value)
            return map->IsUnderWater(phase, x, y, z);
        else if constexpr (HasMapIsUnderWater3<M>::value)
            return map->IsUnderWater(x, y, z);
        else
            return false;
    }

    template <typename M, typename = void>
    struct HasMapIsOutdoors4 : std::false_type {};
    template <typename M>
    struct HasMapIsOutdoors4<M, std::void_t<decltype(std::declval<M const*>()->IsOutdoors(uint32(0), 0.0f, 0.0f, 0.0f))>> : std::true_type {};

    template <typename M, typename = void>
    struct HasMapIsOutdoors3 : std::false_type {};
    template <typename M>
    struct HasMapIsOutdoors3<M, std::void_t<decltype(std::declval<M const*>()->IsOutdoors(0.0f, 0.0f, 0.0f))>> : std::true_type {};

    template <typename M>
    bool IsOutdoorsSafe(M const* map, uint32 phase, float x, float y, float z)
    {
        if (!map)
            return true;
        if constexpr (HasMapIsOutdoors4<M>::value)
            return map->IsOutdoors(phase, x, y, z);
        else if constexpr (HasMapIsOutdoors3<M>::value)
            return map->IsOutdoors(x, y, z);
        else
            return true;
    }

    template <typename M, typename = void>
    struct HasMapIsInLineOfSight7 : std::false_type {};
    template <typename M>
    struct HasMapIsInLineOfSight7<M, std::void_t<decltype(std::declval<M const*>()->isInLineOfSight(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, uint32(0)))>> : std::true_type {};

    template <typename M>
    bool IsInLineOfSightSafe(M const* map, uint32 phase, float x1, float y1, float z1, float x2, float y2, float z2)
    {
        if (!map)
            return true;
        if constexpr (HasMapIsInLineOfSight7<M>::value)
            return map->isInLineOfSight(x1, y1, z1, x2, y2, z2, phase);
        else
            return true;
    }

    template <typename M, typename = void>
    struct HasMapGetAreaId4 : std::false_type {};
    template <typename M>
    struct HasMapGetAreaId4<M, std::void_t<decltype(std::declval<M const*>()->GetAreaId(uint32(0), 0.0f, 0.0f, 0.0f))>> : std::true_type {};

    template <typename M, typename = void>
    struct HasMapGetAreaId3 : std::false_type {};
    template <typename M>
    struct HasMapGetAreaId3<M, std::void_t<decltype(std::declval<M const*>()->GetAreaId(0.0f, 0.0f, 0.0f))>> : std::true_type {};

    template <typename M>
    uint32 GetAreaIdSafe(M const* map, uint32 phase, float x, float y, float z)
    {
        if (!map)
            return 0u;
        if constexpr (HasMapGetAreaId4<M>::value)
            return map->GetAreaId(phase, x, y, z);
        else if constexpr (HasMapGetAreaId3<M>::value)
            return map->GetAreaId(x, y, z);
        else
            return 0u;
    }

    template <typename A, typename = void>
    struct HasAreaFlagsField : std::false_type {};
    template <typename A>
    struct HasAreaFlagsField<A, std::void_t<decltype(std::declval<A const&>().flags)>> : std::true_type {};

    template <typename A, typename = void>
    struct HasAreaZoneField : std::false_type {};
    template <typename A>
    struct HasAreaZoneField<A, std::void_t<decltype(std::declval<A const&>().zone)>> : std::true_type {};

    bool IsMajorCapitalZoneId(uint32 zid)
    {
        switch (zid)
        {
            case 1519u: // Stormwind City
            case 1537u: // Ironforge
            case 1637u: // Orgrimmar
            case 1638u: // Thunder Bluff
            case 1657u: // Darnassus
            case 1497u: // Undercity
            case 3487u: // Silvermoon City
            case 3557u: // The Exodar
            case 3703u: // Shattrath City
            case 4395u: // Dalaran
                return true;
            default:
                return false;
        }
    }

    // Detects Capitals, Cities, Sanctuaries, Neutral/Faction Towns & Rested Hubs via AreaTable.dbc flags
    bool IsProtectedCityOrSanctuaryArea(uint32 areaId, uint32 zoneId = 0u)
    {
        if (IsMajorCapitalZoneId(zoneId) || IsMajorCapitalZoneId(areaId))
            return true;

        // WoW 3.3.5a AreaTable.dbc flags:
        // 0x00000100 = CAPITAL, 0x00000200 = CITY, 0x00000800 = SANCTUARY,
        // 0x00200000 = TOWN, 0x00400000 = REST_ZONE_HORDE, 0x00800000 = REST_ZONE_ALLIANCE
        constexpr uint32 PROTECTED_AREA_MASK = 0x00E00B00u;

        auto checkEntry = [&](uint32 id, uint32& outParent) -> bool
        {
            outParent = 0u;
            if (id == 0u)
                return false;
            AreaTableEntry const* ae = sAreaTableStore.LookupEntry(id);
            if (!ae)
                return false;
            uint32 fl = 0u;
            if constexpr (HasAreaFlagsField<AreaTableEntry>::value)
                fl = ae->flags;
            if constexpr (HasAreaZoneField<AreaTableEntry>::value)
                outParent = ae->zone;
            if (IsMajorCapitalZoneId(outParent))
                return true;
            return (fl & PROTECTED_AREA_MASK) != 0u;
        };

        uint32 parentZone = 0u;
        if (checkEntry(areaId, parentZone))
            return true;
        uint32 dummy = 0u;
        if (parentZone != 0u && parentZone != areaId && checkEntry(parentZone, dummy))
            return true;
        if (zoneId != 0u && zoneId != areaId && zoneId != parentZone && checkEntry(zoneId, dummy))
            return true;
        return false;
    }

    bool IsPlayerInProtectedCityOrSanctuary(Player const* player)
    {
        if (!player)
            return false;
        if (player->HasByteFlag(UNIT_FIELD_BYTES_2, 1, UNIT_BYTE2_FLAG_SANCTUARY))
            return true;
        return IsProtectedCityOrSanctuaryArea(player->GetAreaId(), player->GetZoneId());
    }

    uint64 GetSteadyNowMs()
    {
        return static_cast<uint64>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    std::string FormatGuidHex(uint64 rawGuid)
    {
        std::ostringstream oss;
        oss << "0x" << std::uppercase << std::hex << std::setw(16) << std::setfill('0') << rawGuid;
        return oss.str();
    }

    std::string TrimCopy(std::string const& str)
    {
        size_t first = str.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
            return "";
        size_t last = str.find_last_not_of(" \t\r\n");
        return str.substr(first, last - first + 1);
    }

    std::string StripInlineComment(std::string const& line)
    {
        size_t pos = line.find('#');
        if (pos != std::string::npos)
            return TrimCopy(line.substr(0, pos));
        return TrimCopy(line);
    }

    std::string ToLowerCopy(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    std::set<uint32> ParseUInt32Set(std::string const& str)
    {
        std::set<uint32> result;
        std::stringstream ss(str);
        std::string item;
        while (std::getline(ss, item, ','))
        {
            std::stringstream ss2(item);
            std::string sub;
            while (ss2 >> sub)
            {
                try { result.insert(static_cast<uint32>(std::stoul(sub))); }
                catch (...) {}
            }
        }
        return result;
    }

    std::string SanitizePipeText(std::string s, size_t maxLen = 56u)
    {
        for (char& ch : s)
            if (ch == '|' || ch == '\t' || ch == '\r' || ch == '\n')
                ch = ' ';
        if (s.size() > maxLen)
            s.resize(maxLen);
        return s;
    }

    template <typename T, typename = void>
    struct HasSessionIsHeadless : std::false_type {};
    template <typename T>
    struct HasSessionIsHeadless<T, std::void_t<decltype(std::declval<T*>()->IsHeadless())>> : std::true_type {};

    template <typename T, typename = void>
    struct HasSessionIsBot : std::false_type {};
    template <typename T>
    struct HasSessionIsBot<T, std::void_t<decltype(std::declval<T*>()->IsBot())>> : std::true_type {};

    template <typename SessionT>
    bool IsBotSessionSafe(SessionT* session)
    {
        if constexpr (HasSessionIsHeadless<SessionT>::value)
            if (session->IsHeadless())
                return true;
        if constexpr (HasSessionIsBot<SessionT>::value)
            if (session->IsBot())
                return true;
        return false;
    }

    bool IsLikelyBotPlayer(Player const* player)
    {
        if (!player)
            return true;
        WorldSession* session = const_cast<WorldSession*>(player->GetSession());
        if (!session)
            return true;
        if (IsBotSessionSafe(session))
            return true;
        std::string const& addr = session->GetRemoteAddress();
        if (addr.empty() || addr == "0.0.0.0" || addr == "<none>" || addr == "none" || addr == "<bot>" || addr == "Bot")
            return true;
        return false;
    }

    bool IsPlayerOwnedOrControlled(Unit const* unit)
    {
        if (!unit)
            return false;
        if (unit->IsPlayer())
            return true;
        if (Unit const* owner = unit->GetCharmerOrOwner())
        {
            if (owner->IsPlayer())
                return true;
            if (owner != unit)
                return IsPlayerOwnedOrControlled(owner);
        }
        return false;
    }
    bool IsFriendlyOrCityNPC(Creature const* creature, CreatureTemplate const* cInfo)
    {
        if (!creature || !cInfo)
            return false;
        if (cInfo->npcflag != 0 || creature->GetUInt32Value(UNIT_NPC_FLAGS) != 0)
            return true;
        if (creature->IsCivilian() || creature->IsGuard() || ((cInfo->flags_extra & 0x00008002) != 0))
            return true;
        if (FactionTemplateEntry const* ft = creature->GetFactionTemplateEntry())
        {
            if ((ft->ourMask & 7) != 0 || (ft->friendlyMask & 7) != 0)
                return true;
            if (ft->faction != 0 && ft->faction != 70 && (ft->hostileMask & 7) == 0)
            {
                if (FactionEntry const* fe = sFactionStore.LookupEntry(ft->faction))
                    if (fe->CanHaveReputation())
                        return true;
            }
        }
        return false;
    }

    void GetMapEnv(Map const* map, bool& isDungeon, bool& isRaid, bool& isBattleground)
    {
        isDungeon = false;
        isRaid = false;
        isBattleground = false;
        if (!map)
            return;
        if (map->IsBattlegroundOrArena())
        {
            isBattleground = true;
            return;
        }
        uint32 mapId = map->GetId();
        isRaid = map->IsRaid() && (mapId != 229);
        isDungeon = !isRaid && (map->IsDungeon() || mapId == 229);
    }

    bool IsBossCreature(Creature const* creature, CreatureTemplate const* cInfo)
    {
        if (!creature || !cInfo)
            return false;
        return creature->IsDungeonBoss() ||
               ((cInfo->type_flags & 0x00000004) != 0) ||
               (cInfo->rank == 2) ||
               (cInfo->rank == 3) ||
               creature->isWorldBoss();
    }

    bool IsEliteOrRareCreature(Creature const* creature, CreatureTemplate const* cInfo)
    {
        if (!creature || !cInfo)
            return false;
        return cInfo->rank == 1 || cInfo->rank == 2 || cInfo->rank == 3 || cInfo->rank == 4 || IsBossCreature(creature, cInfo);
    }

    bool IsEligibleHostileTarget(Creature const* creature, CreatureTemplate const* cInfo, Player const* refPlayer)
    {
        if (!creature || !cInfo || !creature->IsInWorld() || creature->IsCritter())
            return false;
        if (creature->IsTrigger() || ((cInfo->flags_extra & 0x00000080) != 0))
            return false;
        if ((creature->GetUInt32Value(UNIT_FIELD_FLAGS) & (UNIT_FLAG_NON_ATTACKABLE | UNIT_FLAG_NOT_SELECTABLE)) != 0)
            return false;
        if (creature->IsPet() || creature->IsGuardian() || IsPlayerOwnedOrControlled(creature))
            return false;
        if (IsFriendlyOrCityNPC(creature, cInfo))
            return false;
        if (refPlayer && !creature->IsHostileTo(refPlayer))
            return false;
        return true;
    }

    // Exact world bearing in WoW orientation degrees [0..359]:
    // 0 = North (+X), 90 = West (+Y), 180 = South (-X), 270 = East (-Y) -> matches client GetPlayerFacing()!
    uint32 ComputeBearingDeg(float px, float py, float tx, float ty)
    {
        float dx = tx - px;
        float dy = ty - py;
        float deg = std::atan2(dy, dx) * (180.0f / 3.14159265f);
        if (deg < 0.0f)
            deg += 360.0f;
        uint32 d = static_cast<uint32>(std::round(deg)) % 360u;
        return d;
    }

    char const* ComputeCompassDir(float px, float py, float tx, float ty)
    {
        // WoW coordinates: +X = North, -X = South, +Y = West, -Y = East
        float dx = tx - px;
        float dy = ty - py;
        float deg = std::atan2(-dy, dx) * (180.0f / 3.14159265f);
        if (deg < 0.0f)
            deg += 360.0f;

        static char const* dirs[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
        uint32 idx = static_cast<uint32>(std::floor((deg + 22.5f) / 45.0f)) % 8u;
        return dirs[idx];
    }

    WorldPacket BuildCreatureQueryPacket(CreatureTemplate const* ci, uint32 entry, LocaleConstant loc_idx)
    {
        std::string Name = ci->Name;
        std::string Title = ci->SubName;

        if (loc_idx >= LOCALE_enUS)
        {
            if (CreatureLocale const* cl = sObjectMgr->GetCreatureLocale(entry))
            {
                ObjectMgr::GetLocaleString(cl->Name, loc_idx, Name);
                ObjectMgr::GetLocaleString(cl->Title, loc_idx, Title);
            }
        }

        WorldPacket data(SMSG_CREATURE_QUERY_RESPONSE, 100);
        data << uint32(entry);
        data << Name;
        data << uint8(0) << uint8(0) << uint8(0);
        data << Title;
        data << ci->IconName;
        data << uint32(ci->type_flags);
        data << uint32(ci->type);
        data << uint32(ci->family);
        data << uint32(ci->rank);
        data << uint32(ci->KillCredit[0]);
        data << uint32(ci->KillCredit[1]);
        for (uint32 i = 0; i < 4; ++i)
            data << uint32(ci->GetModelByIdx(i) ? ci->GetModelByIdx(i)->CreatureDisplayID : 0u);
        data << float(ci->ModHealth);
        data << float(ci->ModMana);
        data << uint8(ci->RacialLeader);

        CreatureQuestItemList const* items = sObjectMgr->GetCreatureQuestItemList(entry);
        for (std::size_t i = 0; i < MAX_CREATURE_QUEST_ITEMS; ++i)
            data << uint32((items && i < items->size()) ? (*items)[i] : 0u);

        data << uint32(ci->movementId);
        return data;
    }

    bool IsActiveCombatEnemy(Creature const* creature, Player const* p)
    {
        if (!creature || !p || !p->IsInWorld() || !p->IsAlive() || p->IsGameMaster() || !p->IsInCombat())
            return false;

        if (creature->GetVictim() == p || creature->IsHostileTo(p))
            return true;

        if (p->getAttackerForHelper() == creature)
            return true;

        // Neutral (Faction 7) bounties in combat: match any player/bot in the victim's group
        if (Unit const* victim = creature->GetVictim())
        {
            Player const* vicPlayer = victim->ToPlayer();
            if (!vicPlayer)
                if (Unit const* owner = victim->GetCharmerOrOwner())
                    vicPlayer = owner->ToPlayer();

            if (vicPlayer)
            {
                if (vicPlayer == p)
                    return true;
                if (vicPlayer->GetGroup() && vicPlayer->GetGroup() == p->GetGroup())
                    return true;
            }
        }
        return false;
    }

    Player* SelectRandomAliveCombatPlayer(Creature* creature, float range)
    {
        if (!creature)
            return nullptr;
        Map* map = creature->FindMap();
        if (!map)
            return nullptr;

        std::vector<Player*> valid;
        auto const& players = map->GetPlayers();
        for (auto itr = players.begin(); itr != players.end(); ++itr)
        {
            Player* p = itr->GetSource();
            if (p && IsActiveCombatEnemy(creature, p) &&
                creature->IsWithinDistInMap(p, range) && creature->IsWithinLOSInMap(p))
            {
                valid.push_back(p);
            }
        }
        if (valid.empty())
            return nullptr;
        return valid[urand(0, static_cast<uint32>(valid.size() - 1))];
    }
}

namespace ObjConfig
{
    constexpr char const* ADDON_PREFIX = "GSO";

    // Distinct Overworld Wanted Bounty Champion Affixes (zero overlap with mod-epic-bosses Dungeon/Raid affixes)
    enum BountyAffixBit : uint8
    {
        BAFX_NONE        = 0,
        BAFX_FLAMEBOUND  = 1 << 0, // 1   - Aura 46231 (Fire) + Ignite Burn DoT
        BAFX_FROSTBORN   = 1 << 1, // 2   - Aura 12544 (Frost Armor) + Frost Nova Cast-Speed Slow
        BAFX_THORNGUARD  = 1 << 2, // 4   - Level-scaled Thorns (467..53307) + Physical Reflect
        BAFX_STORMCALLER = 1 << 3, // 8   - Level-scaled Lightning Shield (9 charges) + Thunderstorm Knockback
        BAFX_SHADOWVEIL  = 1 << 4, // 16  - Aura 16567 (Shadowform) + Shroud Damage Red & Spell Reflect
        BAFX_VENOMOUS    = 1 << 5, // 32  - Aura 22577 (Toxic) + Stackable Poison DoT & Tank Armor Shred
        BAFX_ARCANEBOUND = 1 << 6, // 64  - Aura 45512 (Arcane) + Arcane Explosion (+100% Mana Cost)
        BAFX_TIDECALLER  = 1 << 7  // 128 - Aura 52127 (Water Shield) + Healing Tide Totem (Spawn Group Heal)
    };

    constexpr uint8 BAFX_ALL_MASK = 0xFFu;

    enum DailyKind : uint8
    {
        DAILY_SLAY_ANY        = 0,
        DAILY_SLAY_TYPE       = 1,
        DAILY_SLAY_ELITES     = 2,
        DAILY_DUNGEON_BOSSES  = 3,
        DAILY_RAID_BOSSES     = 4,
        DAILY_COMPLETE_BOUNTY = 5,
        DAILY_COMPLETE_ZONE   = 6
    };

    struct BountySpellDef
    {
        uint32 SpellID = 0;
        uint32 IntervalMs = 12000;
        float HealthPct = 100.0f;
        uint32 TargetType = 0; // 0=Victim, 1=Self, 2=Random
        uint32 EmoteID = 0;
        bool Triggered = true;
    };

    struct BountyEscortDef
    {
        uint32 Count = 0;
        uint32 ModelId = 0;
        bool IsCreatureEntry = false;
        float Scale = 0.0f;
        uint8 WeaponMode = 0;
        uint32 AuraSpellId = 0;
        std::string Name;
        std::string Title;
    };

    struct BountyDonorLootDef
    {
        uint32 DonorEntry = 0;
        uint32 ChancePct = 100;
        uint32 Rolls = 1;
    };

    struct BountyBonusItemDef
    {
        uint32 ItemId = 0;
        uint32 Count = 1;
        uint32 ChancePct = 100;
    };

    struct BountyPresetDef
    {
        std::string Id;
        bool Enabled = true;
        uint8 Tier = 2;             // 1=Lieutenant, 2=Champion, 3=Nemesis
        uint32 Weight = 100;
        bool AllMaps = true;
        std::set<uint32> Maps;
        bool AllZones = true;
        std::set<uint32> Zones;

        std::string Name;
        std::string Title;
        uint32 ModelId = 0;
        bool IsCreatureEntry = false;
        float Scale = 0.0f;
        uint8 WeaponMode = 0;       // 0=Keep, 1=Hide, 2=Copy eEntry, 3=Custom
        uint32 CustomWeapons[3] = { 0, 0, 0 };
        uint32 CreatureType = 7;    // 1..13
        int8 NeutralOverride = -1;  // -1=Use global config, 0=Hostile, 1=Neutral

        uint32 AuraSpellId = 0;
        uint8 AffixMask = 0; // Optional thematic affix pool override from .ini (0 = use global random pool)
        uint32 WeatherType = 0;
        float WeatherGrade = 0.0f;
        uint32 CameraShake = 0;
        uint32 AggroSound = 0;
        uint32 Phase50Model = 0;

        std::string YellSpawn;
        std::string YellAggro;
        std::string YellPhase50;
        std::string YellDeath;
        std::string YellFlee;

        bool SharedHealth = false;
        bool PartnerOnly = false;
        int8 RankOverride = -1;       // -1=Tier default, 0=Normal, 1=Elite, 2=RareElite, 3=Boss, 4=Rare
        int8 EscortRankOverride = -1; // -1=Tier default, 0..4
        float HealthMultOverride = 1.0f;
        float EscortHealthMultOverride = 1.0f;
        float EscortDamageMultOverride = 1.0f;
        std::vector<std::string> PartnerIds;
        std::vector<BountyEscortDef> InlinePartners;

        std::vector<BountySpellDef> Spells;
        std::vector<BountyEscortDef> Escorts;
        std::vector<BountyDonorLootDef> DonorLoot;
        std::vector<BountyBonusItemDef> BonusItems;
    };

    struct ZoneObjectiveState
    {
        bool Active = false;
        bool Completed = false;
        bool EliteOnly = false;
        uint32 MapId = 0;
        uint32 ZoneId = 0;
        uint32 Progress = 0;
        uint32 Goal = 12;
        std::string Title;
    };

    struct BountyState
    {
        bool Active = false;
        bool IsSummonedCarrier = false;
        uint8 Tier = 1;
        uint32 MapId = 0;
        uint32 ZoneId = 0;
        ObjectGuid TargetGuid;
        uint32 TargetEntry = 0;
        uint8 AffixMask = 0;
        std::string PresetId;
        std::string TargetName;
        std::string TargetTitle;
        uint64 ExpireMs = 0; // 0 = unlimited
        uint32 LastDist = 0;
        std::string LastDir = "-";
        uint32 LastBearingDeg = 0;
        bool LastInCombat = false;
        uint32 LastHpPct = 100;
        uint32 LastRemSec = 0;
        bool InCombatGrace = false;
        uint64 CouncilGroupId = 0;
        uint8 CouncilAlive = 1;
        uint8 CouncilTotal = 1;
        bool CouncilShared = false;
        std::vector<ObjectGuid> PartnerGuids;
    };

    struct ActiveBountyCreatureData
    {
        uint32 RefCount = 0;
        bool IsSummonedCarrier = false;
        uint32 CarrierEntry = 0;
        uint8 Tier = 1;
        uint8 AffixMask = 0;
        uint64 ExpireMs = 0;
        uint64 NextPulseMs = 0;
        uint64 NextDotTickMs = 0;
        uint64 NextShadowShroudMs = 0;
        uint64 ShadowShroudUntilMs = 0;
        uint64 NextThornsReapplyMs = 0;
        uint64 NextFrostReapplyMs = 0;
        uint64 NextTideShieldReapplyMs = 0;
        bool StormShieldApplied = false;
        uint64 NextStormReapplyMs = 0;
        uint64 NextTideTotemMs = 0;
        ObjectGuid TideTotemGuid;
        bool Phase50Triggered = false;
        uint32 OriginalDisplayId = 0;

        std::string PresetId;
        uint32 AggroSound = 0;
        uint32 CameraShake = 0;
        uint32 WeatherType = 0;
        float WeatherGrade = 0.0f;
        bool WeatherActive = false;
        uint32 Phase50Model = 0;
        std::string YellAggro;
        std::string YellPhase50;
        std::string YellDeath;
        std::string YellFlee;

        std::vector<uint32> AppliedAuras;
        std::vector<BountySpellDef> Spells;
        std::vector<BountyDonorLootDef> DonorLoot;
        std::vector<BountyBonusItemDef> BonusItems;
        uint64 CouncilGroupId = 0;
        uint8 CouncilSize = 1;
        uint8 CouncilSlotIndex = 0;
        std::vector<ObjectGuid> EscortGuids;
        std::vector<uint32> EscortCarrierEntries;
    };

    struct CouncilGroupState
    {
        uint64 GroupId = 0;
        bool SharedHealth = false;
        bool Rewarded = false;
        uint8 Tier = 2;
        uint8 AffixMask = 0;
        uint64 NextCouncilSpellMs = 0;
        std::string PresetId;
        std::string DisplayName;
        std::vector<ObjectGuid> BossGuids;
        std::vector<ObjectGuid> EscortGuids;
        std::vector<BountyDonorLootDef> DonorLoot;
        std::vector<BountyBonusItemDef> BonusItems;
    };

    struct NativeTemplateBackup
    {
        std::string Name;
        std::string SubName;
        uint32 Type = 0;
        uint32 Rank = 0;
        uint32 TypeFlags = 0;
        uint8 MinLevel = 1;
        uint8 MaxLevel = 1;
        uint32 Expansion = 0;
        float ModHealth = 1.0f;
        float ModHealthExtra = 1.0f;
        float DamageMod = 1.0f;
        uint32 BaseAttackTime = 2000;
        uint32 UnitClass = 1;
        uint32 Faction = 0;
        uint32 UnitFlags = 0;
    };

    struct NativeLocaleBackup
    {
        std::vector<std::string> Name;
        std::vector<std::string> Title;
    };

    struct InstanceObjectiveState
    {
        bool Active = false;
        bool Completed = false;
        bool IsRaid = false;
        uint32 MapId = 0;
        uint32 InstanceId = 0;
        uint32 TrashProgress = 0;
        uint32 TrashGoal = 0;
        uint32 BossProgress = 0;
        uint32 BossGoal = 0;
    };

    struct DailyContractState
    {
        uint8 Kind = DAILY_SLAY_ANY;
        uint32 Param = 0;
        uint32 Progress = 0;
        uint32 Goal = 20;
        bool Completed = false;
        std::string Title;
    };

    struct PlayerObjectivesData
    {
        ZoneObjectiveState Zone;
        BountyState Bounty;
        InstanceObjectiveState Instance;
        std::vector<DailyContractState> Dailies;
        uint64 DailyDaySeed = 0;
        uint32 DailyRerollNonce = 0;
        uint64 NextAutoSpawnMs = 0;
        bool LastFreeBountyActive = false;
        std::unordered_set<uint32> CompletedInstanceIds;

        // Session stats
        uint32 Streak = 0;
        uint32 TotalCompleted = 0;
        uint32 TotalZoneDone = 0;
        uint32 TotalBountiesDone = 0;
        uint32 TotalInstancesDone = 0;
        uint32 TotalDailiesDone = 0;
        uint32 TotalGoldEarned = 0;
        uint32 TotalEmblemsEarned = 0;
        uint64 XpBuffExpireMs = 0;
        uint32 XpBuffPct = 0;
    };

    std::shared_mutex ConfigMutex;
    std::mutex StateMutex;
    std::mutex TemplateBackupMutex;
    std::mutex AddonMutex;
    std::atomic<bool> WorldStarted(false);

    // Master & Addon
    bool Enable = true;
    bool AddonSync = true;
    bool AnnounceChat = true;
    bool AutoGenerateOnEnter = true;
    std::string BountiesDir = "configs/modules/objectives/bounties";

    // 5 Objective Systems
    bool ZoneEnable = true;
    bool BountyEnable = true;
    bool DungeonEnable = true;
    bool RaidEnable = true;
    bool DailyEnable = true;

    // Zone Goals
    uint32 ZoneKillCount = 12;
    uint32 ZoneEliteCount = 4;
    uint32 ZoneEliteChancePct = 25;

    // Bounty Nemesis System (v2.3.1)
    uint32 BountySpawnMode = 1;            // 0 = Promote Existing Mob, 1 = TempSummon Nemesis Carrier (default)
    bool BountyNeutralUntilAttacked = true;
    bool BountyEscortsEnable = true;
    bool BountyAllowInDungeons = false;    // Optional neutral Intruder Bounty inside Dungeons (OFF by default)
    bool BountyAllowInRaids = false;       // Optional neutral Intruder Bounty inside Raids (OFF by default)
    bool BountyAllowInCities = false;      // Protect capitals, cities, towns & sanctuaries from spawns (OFF by default)
    bool BountyWorldAnnounceT3 = true;
	bool BountyLogPoolExhausted = true;
    uint32 BountyScanRadius = 250;
    uint32 BountyAuraSpellId = 46231;
    uint32 BountyMaxHitPctHP = 35;         // Anti-OS cap per single hit/spell on players (% of target MaxHP, 0 = off)
    uint32 BountyCouncilSpellPacingMs = 2800; // Minimum ms between offensive council casts (0 = off)
    bool BountyBossDispelImmune = false;   // Optional: make Rank >= 3 bosses immune to all offensive dispels

    // Auto-Spawn World Events (0 = manual / on-demand only)
    uint32 BountyAutoSpawnIntervalSec = 0;
    uint32 BountyAutoSpawnChancePct = 35;

    // 3 Bounty Tiers (1=Lieutenant, 2=Champion, 3=Nemesis)
    uint32 TierWeight[4]      = { 0, 55, 30, 15 };
    uint32 TierDurationSec[4] = { 0, 480, 600, 900 };
    uint32 TierDmgPct[4]      = { 0, 10, 20, 35 };
    uint32 TierRedPct[4]      = { 0, 15, 30, 45 };
    uint32 TierGold[4]        = { 0, 35, 65, 120 };
    uint32 TierEmblems[4]     = { 0, 1,  3,  5 };
    uint32 TierRank[4]        = { 0, 1,  2,  3 };       // 0=Normal, 1=Elite, 2=RareElite, 3=Boss, 4=Rare
    uint32 TierEscortRank[4]  = { 0, 0,  1,  1 };
    float  TierHealthMod[4]   = { 1.0f, 1.5f, 2.5f, 4.0f };
    float  TierDamageMod[4]   = { 1.0f, 1.15f, 1.35f, 1.65f };

    // Wanted Bounty Champion Affixes
    bool BountyAffixesEnable = true;
    uint32 BountyAffixesCount = 1;
    uint8 BountyAffixesPoolMask = BAFX_ALL_MASK;
    uint32 BountyAffixRewardBonusPct = 25;
    uint32 BountyAffixBonusEmblems = 1;

    // Fine-grained configurable parameters for all 8 Bounty Affixes
    uint32 AffixDispelReapplyDelayMs         = 20000; // 0 = never reapply dispelled Thorns/Frost Armor/Water Shield

    uint32 AffixThornguardDamageRedPct       = 10;
    uint32 AffixThornguardReflectPct         = 5;
    uint32 AffixThornguardReflectCapPctHP    = 5;

    uint32 AffixShadowveilDurationMs         = 3500;
    uint32 AffixShadowveilCooldownMs         = 7000;
    uint32 AffixShadowveilDamageRedPct       = 35;
    uint32 AffixShadowveilSpellReflectPct    = 5;
    uint32 AffixShadowveilReflectCapPctHP    = 5;
    float  AffixShadowveilLashPctHP          = 5.0f;

    float  AffixFrostbornPulsePctHP          = 5.0f;
    uint32 AffixFrostbornCastSlowPct         = 35;
    uint32 AffixFrostbornCastSlowDurationMs  = 5000;

    uint32 AffixStormcallerCharges           = 9;
    float  AffixStormcallerDischargePctHP    = 8.0f;
    float  AffixStormcallerDischargeRadius   = 20.0f;
    float  AffixStormcallerKnockbackYards    = 20.0f;
    uint32 AffixStormcallerReapplyDelayMs    = 8000;

    float  AffixVenomousSplashPctHP          = 3.0f;
    float  AffixVenomousPoisonPctPerStack    = 1.5f;
    uint32 AffixVenomousMaxStacks            = 5;
    uint32 AffixVenomousPoisonDurationMs     = 10000;
    uint32 AffixVenomousArmorRedPct          = 20;
    uint32 AffixVenomousArmorRedDurationMs   = 8000;

    float  AffixFlameboundNovaPctHP          = 6.0f;
    float  AffixFlameboundBurnPctPerTick     = 3.0f;
    uint32 AffixFlameboundBurnDurationMs     = 6000;

    float  AffixArcaneboundExplosionPctHP    = 5.0f;
    float  AffixArcaneboundExplosionRadius   = 20.0f;
    uint32 AffixArcaneboundManaCostPct       = 100;
    uint32 AffixArcaneboundManaCostDurationMs = 5000;

    uint32 AffixTidecallerTotemCooldownMs    = 20000;
    uint32 AffixTidecallerTotemDurationMs    = 15000;
    uint32 AffixTidecallerTotemHpPct         = 10;
    uint32 AffixTidecallerPulseIntervalMs    = 3000;
    float  AffixTidecallerHealPct            = 3.0f;
    float  AffixTidecallerHealRadius         = 40.0f;

    struct TimedDotState
    {
        uint64 ExpireMs = 0;
        uint8 Stacks = 1;
    };

    struct PlayerWeatherState
    {
        bool Active = false;
        bool FadingOut = false;
        uint32 Generation = 0;
        uint32 RawType = 0;
        float CurrentGrade = 0.0f;
        float TargetGrade = 0.0f;
        uint32 StepIndex = 0;
        uint32 TotalSteps = 5;
        uint32 StepIntervalMs = 1200;
        uint64 SourceBossGuid = 0;
    };

    // Atmosphere FX: WeatherVibe-inspired smooth Weather & Dual-Layer Camera Shake
    bool   BountyWeatherEnable       = true;
    uint32 BountyWeatherFadeInSec    = 6;     // 0..30s smooth stepped ramp-in
    uint32 BountyWeatherFadeOutSec   = 8;     // 0..30s smooth stepped fade-out on death/evade/despawn
    uint32 BountyWeatherSteps        = 5;     // 1..12 transition steps
    uint32 BountyWeatherIntensityPct = 100;   // 20..150% grade multiplier (clamped 0.0001..0.9999)
    uint32 BountyWeatherRadius       = 120;   // 40..250 yd player radius

    bool   BountyShakeEnable         = true;
    uint32 BountyShakeIntensityPct   = 100;   // 10..300% amplitude scaling
    uint32 BountyShakeDurationMs     = 1200;  // 300..5000 ms shake duration
    uint32 BountyShakePulses         = 2;     // 1..5 native SMSG_CAMERA_SHAKE pulses (350ms spacing)
    uint32 BountyShakeEvents         = 7;     // Bitmask: 1=Spawn, 2=Aggro, 4=Phase50%, 8=Death
    bool   BountyShakeAllT3          = true;  // Auto-apply epic shake on all Tier 3 Nemesis bosses

    // Instance & Daily goals
    uint32 DungeonTrashCount = 20;
    uint32 DungeonBossCount = 2;
    uint32 RaidTrashCount = 0;
    uint32 RaidBossCount = 3;
    uint32 DailyCount = 3;

    // Rewards
    uint32 EmblemItemId = 0;
    uint32 CustomRewardItemId = 0;         // Optional custom item reward (0 = disabled)
    uint32 CustomRewardItemCount = 1;      // 0 = match objective's Emblem/Badge count, 1-100 = fixed qty
    uint32 CustomRewardItemChancePct = 100; // Drop chance % (1-100)
    uint32 CustomRewardItemMode = 0;       // 0 = Add alongside Emblem/Badge, 1 = Replace Emblem/Badge
    uint32 CustomRewardItemScope = 0;      // 0 = All, 1 = Bounties, 2 = Dun/Raid/T3, 3 = Non-Bounty, 4 = Dungeons Only, 5 = Raids Only
    bool RewardXPEnable = true;
    uint32 ZoneGold = 25;
    uint32 ZoneEmblems = 1;
    uint32 DungeonGold = 60;
    uint32 DungeonEmblems = 3;
    uint32 RaidGold = 120;
    uint32 RaidEmblems = 5;
    uint32 DailyGold = 50;
    uint32 DailyEmblems = 2;

    // XP Bonus System (Per-Objective Completion % + Passive Kill/Bounty/Buff XP)
    uint32 ZoneXpPct          = 100;   // 0..1000% QuestXP multiplier
    uint32 TierXpPct[4]       = { 0, 100, 150, 225 };
    uint32 DungeonXpPct       = 150;
    uint32 RaidXpPct          = 250;
    uint32 DailyXpPct         = 125;
    uint32 KillStreakXpPct    = 5;     // 0..100% passive mob kill XP per active Streak stack
    uint32 BountyKillXpPct    = 50;    // 0..500% bonus kill XP on Bounties/Escorts (Escort 0.5x, T1 1x, T2 1.5x, T3 2x)
    uint32 XpBuffPct          = 15;    // 0..200% temporary XP buff granted on any objective completion (0 = off)
    uint32 XpBuffDurationSec  = 600;   // 0..3600s duration (refreshed on each objective completion)

    // Streak
    bool StreakEnable = true;
    uint32 StreakBonusPct = 10;
    uint32 StreakMax = 5;

    std::set<uint32> ExcludedMaps;
    std::set<uint32> ExcludedZones; // Starter zones / capitals protected from auto-spawn

    // Loaded Community & Built-In Bounty Presets (protected by ConfigMutex)
    std::vector<BountyPresetDef> Presets;
    std::unordered_map<std::string, BountyPresetDef> PresetsById;

    // Unused RAM Carrier Pools (protected by StateMutex)
    std::vector<uint32> CarrierPool[4]; // [0]=Escort, [1]=Tier1, [2]=Tier2, [3]=Tier3
    std::unordered_set<uint32> LeasedCarriers;
    std::unordered_map<uint32, uint32> CarrierRefCounts;
    std::unordered_map<uint64, uint32> GuidCarrierEntry;

    // Native RAM Template Backups (protected by TemplateBackupMutex)
    std::unordered_map<uint32, NativeTemplateBackup> NativeTemplates;
    std::unordered_map<uint32, NativeLocaleBackup> NativeLocales;

    // Runtime state (protected strictly by StateMutex)
    std::unordered_map<uint64, PlayerObjectivesData> PlayerStates;
    std::unordered_map<uint64, ActiveBountyCreatureData> ActiveBounties;
    std::unordered_map<uint64, uint64> UnitVenomUntilMs;
    std::unordered_map<uint64, TimedDotState> UnitBurnDot;
    std::unordered_map<uint64, TimedDotState> UnitPoisonDot;
    std::unordered_map<uint64, ObjectGuid> EscortToBossGuid;
    std::unordered_map<uint64, CouncilGroupState> CouncilGroups;
    std::unordered_map<uint64, uint64> CreatureToCouncilId;
    std::unordered_map<uint64, PlayerWeatherState> PlayerWeatherStates;
    uint64 NextCouncilGroupId = 1;

    // Subscribed human addon clients (protected strictly by AddonMutex)
    std::unordered_map<uint64, ObjectGuid> AddonSubscribers;
}

// Forward declarations
static void SendAddonAllSync(Player* player);
static void SendAddonObjectivesSync(Player* player);
static void SendAddonPresetCatalog(Player* player);
static void BroadcastAddonConfigToAll();
static bool TryStartBountyForPlayer(Player* player, bool notifyIfNone, uint8 requestedTier = 0, std::string const& requestedPreset = "");
static void TryStartZoneObjectiveForPlayer(Player* player, bool forceNew);
static void TryStartInstanceObjectiveForPlayer(Player* player);
static void TickActiveBountyAffixMechanics(Creature* target, Map* map);
static void StartPlayerWeatherFadeIn(Player* player, uint32 rawType, float rawGrade, uint64 sourceBossGuid);
static void StartPlayerWeatherFadeOut(Player* player, uint64 sourceBossGuid = 0);
static void FadeOutBossWeatherForNearby(Map* map, uint64 bossGuid);
static void TriggerPlayerCameraShake(Player* player, uint32 rawShakeId, uint8 eventBit, float eventMult = 1.0f);
static void TriggerBossCameraShakeForNearby(Creature* source, Map* map, uint32 rawShakeId, uint8 tier, uint8 eventBit, float eventMult = 1.0f);

//==================================================================================================
// Bounty Affix Helpers
//==================================================================================================

static uint8 ParseBountyAffixToken(std::string const& tok)
{
    std::string k = ToLowerCopy(TrimCopy(tok));
    if (k == "flamebound" || k == "flame" || k == "fire" || k == "1")        return ObjConfig::BAFX_FLAMEBOUND;
    if (k == "frostborn" || k == "frost" || k == "2")                        return ObjConfig::BAFX_FROSTBORN;
    if (k == "thornguard" || k == "thorn" || k == "thorns" || k == "3")      return ObjConfig::BAFX_THORNGUARD;
    if (k == "stormcaller" || k == "storm" || k == "4")                      return ObjConfig::BAFX_STORMCALLER;
    if (k == "shadowveil" || k == "shadow" || k == "5")                      return ObjConfig::BAFX_SHADOWVEIL;
    if (k == "venomous" || k == "venom" || k == "6")                         return ObjConfig::BAFX_VENOMOUS;
    if (k == "arcanebound" || k == "arcane" || k == "7")                     return ObjConfig::BAFX_ARCANEBOUND;
    if (k == "tidecaller" || k == "tide" || k == "water" || k == "8")        return ObjConfig::BAFX_TIDECALLER;
    return ObjConfig::BAFX_NONE;
}

static uint8 ParseBountyAffixPool(std::string const& str)
{
    std::string low = ToLowerCopy(TrimCopy(str));
    if (low.empty() || low == "all")
        return ObjConfig::BAFX_ALL_MASK;
    if (low == "none" || low == "off" || low == "0")
        return ObjConfig::BAFX_NONE;

    uint8 mask = 0;
    std::stringstream ss(str);
    std::string item;
    while (std::getline(ss, item, ','))
    {
        std::stringstream ss2(item);
        std::string sub;
        while (ss2 >> sub)
            mask |= ParseBountyAffixToken(sub);
    }
    return mask;
}

static uint32 CountBountyAffixBits(uint8 mask)
{
    uint32 n = 0;
    for (uint8 i = 0; i < 8; ++i)
        if ((mask & static_cast<uint8>(1u << i)) != 0)
            ++n;
    return n;
}

static std::string FormatBountyAffixNames(uint8 mask)
{
    if (mask == 0)
        return "";

    static const std::pair<uint8, char const*> names[] = {
        { ObjConfig::BAFX_FLAMEBOUND,  "Flamebound"  },
        { ObjConfig::BAFX_FROSTBORN,   "Frostborn"   },
        { ObjConfig::BAFX_THORNGUARD,  "Thornguard"  },
        { ObjConfig::BAFX_STORMCALLER, "Stormcaller" },
        { ObjConfig::BAFX_SHADOWVEIL,  "Shadowveil"  },
        { ObjConfig::BAFX_VENOMOUS,    "Venomous"    },
        { ObjConfig::BAFX_ARCANEBOUND, "Arcanebound" },
        { ObjConfig::BAFX_TIDECALLER,  "Tidecaller"  },
    };

    std::string out;
    for (auto const& kv : names)
    {
        if ((mask & kv.first) != 0)
        {
            if (!out.empty()) out += ", ";
            out += kv.second;
        }
    }
    return out;
}

static uint32 GetThornsSpellForLevel(uint8 level)
{
    if (level >= 74u) return 53307u; // Rank 8 (73 dmg)
    if (level >= 64u) return 26992u; // Rank 7 (25 dmg)
    if (level >= 54u) return 9910u;  // Rank 6 (18 dmg)
    if (level >= 44u) return 9756u;  // Rank 5 (15 dmg)
    if (level >= 34u) return 8914u;  // Rank 4 (12 dmg)
    if (level >= 24u) return 1075u;  // Rank 3 (9 dmg)
    if (level >= 14u) return 782u;   // Rank 2 (6 dmg)
    return 467u;                     // Rank 1 (3 dmg)
}

static uint32 GetLightningShieldSpellForLevel(uint8 level)
{
    if (level >= 80u) return 49281u; // Rank 11
    if (level >= 75u) return 49280u; // Rank 10
    if (level >= 70u) return 25472u; // Rank 9
    if (level >= 63u) return 25469u; // Rank 8
    if (level >= 56u) return 10432u; // Rank 7
    if (level >= 48u) return 10431u; // Rank 6
    if (level >= 40u) return 8134u;  // Rank 5
    if (level >= 32u) return 945u;   // Rank 4
    if (level >= 24u) return 905u;   // Rank 3
    if (level >= 16u) return 325u;   // Rank 2
    return 324u;                     // Rank 1
}

// Automatically scales .ini default Rank-1 Thorns (467) & Lightning Shield (324) to the boss's level
static uint32 ResolveLevelScaledSpellId(uint32 spellId, uint8 level)
{
    if (spellId == 467u)
        return GetThornsSpellForLevel(level);
    if (spellId == 324u)
        return GetLightningShieldSpellForLevel(level);
    return spellId;
}

static uint32 GetBountyAffixAuraSpell(uint8 bit, uint8 level = 1u)
{
    switch (bit)
    {
        case ObjConfig::BAFX_FLAMEBOUND:  return 46231u;
        case ObjConfig::BAFX_FROSTBORN:   return 12544u;
        case ObjConfig::BAFX_THORNGUARD:  return GetThornsSpellForLevel(level);
        case ObjConfig::BAFX_STORMCALLER: return GetLightningShieldSpellForLevel(level);
        case ObjConfig::BAFX_SHADOWVEIL:  return 16567u;
        case ObjConfig::BAFX_VENOMOUS:    return 22577u;
        case ObjConfig::BAFX_ARCANEBOUND: return 45512u;
        case ObjConfig::BAFX_TIDECALLER:  return 52127u;
        default:                          return 0u;
    }
}

static void DealLoggedAffixDamage(Unit* attacker, Unit* victim, uint32 dmg, SpellSchoolMask schoolMask, uint32 spellId)
{
    if (!attacker || !victim || dmg == 0u || !victim->IsAlive())
        return;

    SpellInfo const* sInfo = (spellId > 0u) ? sSpellMgr->GetSpellInfo(spellId) : nullptr;
    if (sInfo)
    {
        uint32 curHp = victim->GetHealth();
        uint32 overkill = (dmg > curHp) ? (dmg - curHp) : 0u;
        WorldPacket data(SMSG_SPELLNONMELEEDAMAGELOG, 48);
        data << victim->GetPackGUID();
        data << attacker->GetPackGUID();
        data << uint32(spellId);
        data << uint32(dmg);
        data << uint32(overkill);
        data << uint8(schoolMask);
        data << uint32(0); // absorb
        data << uint32(0); // resist
        data << uint8(0);  // physicalLog (false = standard spell combat log)
        data << uint8(0);  // unused
        data << uint32(0); // blocked
        data << uint32(0); // HitInfo (0 = normal hit)
        data << uint8(0);  // extend flag
        attacker->SendMessageToSet(&data, true);
    }
    Unit::DealDamage(attacker, victim, dmg, nullptr, DIRECT_DAMAGE, schoolMask, sInfo, false);
}

static uint8 RollBountyAffixes(uint8 poolMask, uint32 count)
{
    if (poolMask == 0 || count == 0)
        return 0;

    std::vector<uint8> bits;
    for (uint8 i = 0; i < 8; ++i)
    {
        uint8 b = static_cast<uint8>(1u << i);
        if ((poolMask & b) != 0)
            bits.push_back(b);
    }

    if (bits.empty())
        return 0;

    for (size_t i = bits.size(); i > 1; --i)
    {
        size_t j = urand(0, static_cast<uint32>(i - 1));
        std::swap(bits[i - 1], bits[j]);
    }

    uint8 result = 0;
    uint32 target = std::min<uint32>(count, static_cast<uint32>(bits.size()));
    for (uint32 i = 0; i < target; ++i)
        result |= bits[i];
    return result;
}

static char const* GetTierLabel(uint8 tier)
{
    if (tier == 3) return "Nemesis";
    if (tier == 2) return "Champion";
    return "Lieutenant";
}

//==================================================================================================
// Carrier Shell Pool (100% RAM-Only, Zero SQL) & Live Template Patch / Restore
//==================================================================================================

static void BuildCarrierPoolsInRAM()
{
    std::unordered_set<uint32> spawnedEntries;
    {
        auto const& allData = sObjectMgr->GetAllCreatureData();
        for (auto const& kv : allData)
        {
            uint32 e = GetCreatureDataEntrySafe(kv.second);
            if (e > 0)
                spawnedEntries.insert(e);
        }
    }

    auto&& templatesStore = sObjectMgr->GetCreatureTemplates();
    auto const* templatesPtr = [&]()
    {
        if constexpr (std::is_pointer_v<std::remove_reference_t<decltype(templatesStore)>>)
            return templatesStore;
        else
            return &templatesStore;
    }();

    if (!templatesPtr)
        return;

    // Strictly select clean unused normal (rank 0) shells with safe DamageModifier & ModHealth
    // so we NEVER lease an unused 25H raid boss or scripted one-shot NPC with 500x damage!
    std::vector<uint32> cleanCandidates;
    constexpr uint32 SAFE_UNIT_FLAGS2 = 0x00000800u; // UNIT_FLAG2_REGENERATE_POWER (default in ACDB)

    for (auto const& kv : *templatesPtr)
    {
        uint32 entry = kv.first;
        CreatureTemplate const& tpl = kv.second;

        if (entry < 100u || spawnedEntries.count(entry) > 0)
            continue;
        if (tpl.rank != 0u || tpl.ScriptID != 0 || !tpl.AIName.empty())
            continue;
        if (tpl.npcflag != 0 || (tpl.flags_extra & 0x00008082u) != 0)
            continue;
        if ((tpl.unit_flags & (UNIT_FLAG_NON_ATTACKABLE | UNIT_FLAG_NOT_SELECTABLE)) != 0)
            continue;
        if ((tpl.unit_flags2 & ~SAFE_UNIT_FLAGS2) != 0)
            continue;
        if (GetSchoolImmuneMaskSafe(tpl) != 0)
            continue;
        if (tpl.ModHealth < 0.5f || tpl.ModHealth > 2.5f)
            continue;
        if (GetModHealthExtraSafe(tpl) > 1.5f)
            continue;
        float dmgMod = GetDamageModSafe(tpl);
        if (dmgMod <= 0.0f || dmgMod > 2.5f)
            continue;
        uint32 atkTime = GetBaseAttackTimeSafe(tpl);
        if (atkTime > 0u && atkTime < 1500u)
            continue;
        if (tpl.type == CREATURE_TYPE_CRITTER || tpl.type == CREATURE_TYPE_TOTEM ||
            tpl.type == CREATURE_TYPE_NON_COMBAT_PET || tpl.type == CREATURE_TYPE_GAS_CLOUD)
            continue;
        if (tpl.minlevel == 0 || tpl.minlevel > 80 || tpl.maxlevel < tpl.minlevel)
            continue;
        if (!tpl.GetModelByIdx(0) || tpl.GetModelByIdx(0)->CreatureDisplayID == 0)
            continue;

        cleanCandidates.push_back(entry);
        if (cleanCandidates.size() >= 200u)
            break;
    }

    std::vector<uint32> pools[4];
    size_t idx = 0;
    size_t caps[4] = { 64u, 44u, 44u, 48u };
    for (int b = 0; b < 4; ++b)
    {
        while (pools[b].size() < caps[b] && idx < cleanCandidates.size())
            pools[b].push_back(cleanCandidates[idx++]);
    }

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        for (int i = 0; i < 4; ++i)
            ObjConfig::CarrierPool[i] = std::move(pools[i]);
    }

    LOG_INFO("module", "[GlobalScalingObjectives] Built RAM Nemesis Carrier Pools (zero SQL, clean rank-0 shells) -> Escort: {} | T1: {} | T2: {} | T3: {}",
        ObjConfig::CarrierPool[0].size(), ObjConfig::CarrierPool[1].size(),
        ObjConfig::CarrierPool[2].size(), ObjConfig::CarrierPool[3].size());
}

static uint32 LeaseCarrierEntry(uint8 preferredBucket)
{
    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
    uint8 order[4] = { preferredBucket, 1, 2, 0 };
    if (preferredBucket == 3)
    {
        order[0] = 3; order[1] = 2; order[2] = 1; order[3] = 0;
    }
    for (uint8 b : order)
    {
        if (b > 3) continue;
        for (uint32 entry : ObjConfig::CarrierPool[b])
        {
            if (ObjConfig::LeasedCarriers.insert(entry).second)
                return entry;
        }
    }
    return 0u;
}

static void PatchCarrierTemplateInRAM(
    uint32 entry,
    std::string const& name,
    std::string const& title,
    uint32 creatureType,
    uint8 targetRank,
    uint8 refLevel,
    bool isEscort,
    bool useNeutral,
    float targetModHp,
    float targetDmgMod)
{
    CreatureTemplate const* cInfo = sObjectMgr->GetCreatureTemplate(entry);
    if (!cInfo)
        return;

    std::lock_guard<std::mutex> tplLock(ObjConfig::TemplateBackupMutex);
    if (ObjConfig::NativeTemplates.find(entry) == ObjConfig::NativeTemplates.end())
    {
        ObjConfig::NativeTemplateBackup bk;
        bk.Name           = cInfo->Name;
        bk.SubName        = cInfo->SubName;
        bk.Type           = cInfo->type;
        bk.Rank           = cInfo->rank;
        bk.TypeFlags      = cInfo->type_flags;
        bk.MinLevel       = cInfo->minlevel;
        bk.MaxLevel       = cInfo->maxlevel;
        bk.Expansion      = cInfo->expansion;
        bk.ModHealth      = cInfo->ModHealth;
        bk.ModHealthExtra = GetModHealthExtraSafe(*cInfo);
        bk.DamageMod      = GetDamageModSafe(*cInfo);
        bk.BaseAttackTime = GetBaseAttackTimeSafe(*cInfo);
        bk.UnitClass      = GetUnitClassSafe(*cInfo);
        bk.Faction        = cInfo->faction;
        bk.UnitFlags      = cInfo->unit_flags;
        ObjConfig::NativeTemplates[entry] = std::move(bk);
    }

    uint8 clampedLvl  = std::clamp<uint8>(refLevel, 1u, 80u);
    uint8 clampedRank = std::min<uint8>(targetRank, 4u);
    uint8 lvlBonus    = 0u;
    if (!isEscort)
    {
        if (clampedRank == 3u)                           lvlBonus = 3u;
        else if (clampedRank == 2u)                      lvlBonus = 2u;
        else if (clampedRank == 1u || clampedRank == 4u) lvlBonus = 1u;
    }

    uint8 finalLvl   = static_cast<uint8>(std::min<uint32>(83u, static_cast<uint32>(clampedLvl) + lvlBonus));
    uint32 targetExp = (clampedLvl > 70u) ? 2u : ((clampedLvl > 60u) ? 1u : 0u);

    CreatureTemplate* mut = const_cast<CreatureTemplate*>(cInfo);
    if (!name.empty())
        mut->Name = name;
    mut->SubName    = title;
    if (creatureType >= 1u && creatureType <= 13u)
        mut->type = creatureType;
    mut->rank       = clampedRank;
    mut->minlevel   = static_cast<decltype(mut->minlevel)>(finalLvl);
    mut->maxlevel   = static_cast<decltype(mut->maxlevel)>(finalLvl);
    mut->expansion  = static_cast<decltype(mut->expansion)>(targetExp);
    mut->ModHealth  = std::clamp(targetModHp, 0.10f, 50.0f);
    SetModHealthExtraSafe(*mut, 1.0f);
    SetDamageModSafe(*mut, std::clamp(targetDmgMod, 0.10f, 10.0f));
    SetBaseAttackTimeSafe(*mut, 2000u);
    SetUnitClassSafe(*mut, 1u);
    // Patch faction & UNIT_FLAG_IMMUNE_TO_NPC (0x200) BEFORE SummonCreature so wild mobs never aggro on spawn!
    mut->faction    = useNeutral ? 7u : 14u;
    mut->unit_flags = (cInfo->unit_flags & ~0x02060186u) | 0x00000200u;

    if (clampedRank == 3u)
        mut->type_flags |= 0x00000004u;
    else
        mut->type_flags &= ~0x00000004u;

    if (CreatureLocale const* cl = sObjectMgr->GetCreatureLocale(entry))
    {
        if (ObjConfig::NativeLocales.find(entry) == ObjConfig::NativeLocales.end())
            ObjConfig::NativeLocales[entry] = { cl->Name, cl->Title };

        CreatureLocale* mutLoc = const_cast<CreatureLocale*>(cl);
        for (std::string& locN : mutLoc->Name)
            if (!locN.empty() && !name.empty())
                locN = name;
        for (std::string& locT : mutLoc->Title)
            locT = title;
    }
}

static void RestoreAndReleaseCarrierEntry(uint32 entry)
{
    if (entry == 0)
        return;

    {
        std::lock_guard<std::mutex> tplLock(ObjConfig::TemplateBackupMutex);
        auto it = ObjConfig::NativeTemplates.find(entry);
        if (it != ObjConfig::NativeTemplates.end())
        {
            if (CreatureTemplate const* cInfo = sObjectMgr->GetCreatureTemplate(entry))
            {
                CreatureTemplate* mut = const_cast<CreatureTemplate*>(cInfo);
                mut->Name       = it->second.Name;
                mut->SubName    = it->second.SubName;
                mut->type       = it->second.Type;
                mut->rank       = it->second.Rank;
                mut->type_flags = it->second.TypeFlags;
                mut->minlevel   = static_cast<decltype(mut->minlevel)>(it->second.MinLevel);
                mut->maxlevel   = static_cast<decltype(mut->maxlevel)>(it->second.MaxLevel);
                mut->expansion  = static_cast<decltype(mut->expansion)>(it->second.Expansion);
                mut->ModHealth  = it->second.ModHealth;
                SetModHealthExtraSafe(*mut, it->second.ModHealthExtra);
                SetDamageModSafe(*mut, it->second.DamageMod);
                SetBaseAttackTimeSafe(*mut, it->second.BaseAttackTime);
                SetUnitClassSafe(*mut, it->second.UnitClass);
                mut->faction    = it->second.Faction;
                mut->unit_flags = it->second.UnitFlags;
            }
            ObjConfig::NativeTemplates.erase(it);
        }

        auto itLoc = ObjConfig::NativeLocales.find(entry);
        if (itLoc != ObjConfig::NativeLocales.end())
        {
            if (CreatureLocale const* cl = sObjectMgr->GetCreatureLocale(entry))
            {
                CreatureLocale* mutLoc = const_cast<CreatureLocale*>(cl);
                mutLoc->Name  = itLoc->second.Name;
                mutLoc->Title = itLoc->second.Title;
            }
            ObjConfig::NativeLocales.erase(itLoc);
        }
    }

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::CarrierRefCounts.erase(entry);
        ObjConfig::LeasedCarriers.erase(entry);
    }
}

static void TrackSummonedCarrierGuid(uint64 rawGuid, uint32 carrierEntry)
{
    if (carrierEntry == 0)
        return;
    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
    ObjConfig::GuidCarrierEntry[rawGuid] = carrierEntry;
    ++ObjConfig::CarrierRefCounts[carrierEntry];
}

static bool IsTrackedSummonedCarrier(uint64 rawGuid)
{
    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
    return ObjConfig::GuidCarrierEntry.count(rawGuid) > 0;
}

static void ReleaseCarrierByGuid(uint64 rawGuid)
{
    uint32 entryToRestore = 0;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto itG = ObjConfig::GuidCarrierEntry.find(rawGuid);
        if (itG == ObjConfig::GuidCarrierEntry.end())
            return;

        uint32 carrierEntry = itG->second;
        ObjConfig::GuidCarrierEntry.erase(itG);

        auto itR = ObjConfig::CarrierRefCounts.find(carrierEntry);
        if (itR == ObjConfig::CarrierRefCounts.end() || itR->second <= 1u)
        {
            if (itR != ObjConfig::CarrierRefCounts.end())
                ObjConfig::CarrierRefCounts.erase(itR);
            entryToRestore = carrierEntry;
        }
        else
        {
            --itR->second;
        }
    }

    if (entryToRestore > 0)
        RestoreAndReleaseCarrierEntry(entryToRestore);
}

static void BroadcastCarrierQueryToNearby(Creature* creature)
{
    if (!creature || !creature->IsInWorld())
        return;
    Map* map = creature->FindMap();
    if (!map)
        return;

    uint32 entry = creature->GetEntry();
    CreatureTemplate const* ci = sObjectMgr->GetCreatureTemplate(entry);
    if (!ci)
        return;

    auto const& players = map->GetPlayers();
    for (auto itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* p = itr->GetSource();
        if (!p || !p->IsInWorld() || !p->GetSession() || IsLikelyBotPlayer(p))
            continue;
        if (!creature->IsWithinDistInMap(p, 250.0f))
            continue;

        WorldPacket pkt = BuildCreatureQueryPacket(ci, entry, p->GetSession()->GetSessionDbLocaleIndex());
        p->GetSession()->SendPacket(&pkt);
    }
}

//==================================================================================================
// Community .ini Bounty Preset Exporter & Recursive Loader
//==================================================================================================

static uint32 ExportDefaultBountyPresets(std::string const& baseDir, bool forceOverwrite)
{
    struct BuiltinFile
    {
        char const* RelPath;
        char const* Content;
    };

    static const BuiltinFile files[] = {
        {
            "vanilla/ahn_qiraj_sands.ini",
            "# Ahn'Qiraj & Shifting Sands Bounty Presets (Vanilla - Kalimdor)\n"
            "[Khepri_Ra]\n"
            "Enabled      = 1\n"
            "Tier         = 3\n"
            "Weight       = 100\n"
            "Maps         = 1\n"
            "Zones        = all\n"
            "Name         = Khepri-Ra\n"
            "Title        = Herald of the Shifting Sands\n"
            "Model        = e15339\n"
            "Scale        = 0.75\n"
            "WeaponMode   = 2\n"
            "CreatureType = 5\n"
            "Aura         = 46231\n"
            "Weather      = 3 0.9\n"
            "CameraShake  = 65\n"
            "AggroSound   = 8580\n"
            "YellSpawn    = The sands of Ahn'Qiraj stir once more! Kneel before the Shifting Empire!\n"
            "YellAggro    = Mortals dare trespass upon eternal stone?\n"
            "YellPhase50  = Behold the wrath of the Qiraji!\n"
            "YellDeath    = The desert... claims its own...\n"
            "YellFlee     = Your time has run out. The sands shall swallow you another day!\n"
            "Spells       = 16727 12000 100 0 18 1, 20741 15000 75 2 54 1, 8599 0 35 1 15 1\n"
            "Escorts      = 2 e15246 0.70 Obsidian Sentinel|Guard of Khepri-Ra\n"
            "DonorLoot    = 15339 100 2\n"
            "BonusItems   = 49426 2 100\n"
            "\n"
            "[Sandstalker_Vex]\n"
            "Enabled      = 1\n"
            "Tier         = 1\n"
            "Weight       = 100\n"
            "Maps         = 1\n"
            "Zones        = all\n"
            "Name         = Sandstalker Vex\n"
            "Title        = Qiraji Scout\n"
            "Model        = e15246\n"
            "Scale        = 0.75\n"
            "WeaponMode   = 2\n"
            "CreatureType = 5\n"
            "Aura         = 22577\n"
            "YellSpawn    = A Qiraji scout emerges from beneath the dunes!\n"
            "YellAggro    = The hive demands blood!\n"
            "YellDeath    = The swarm... will remember...\n"
            "YellFlee     = Returning to the sands...\n"
            "Spells       = 15496 9000 100 0 18 1\n"
            "Escorts      = 1 e15316 0.85 Silithid Skitterer|Swarm Escort\n"
            "DonorLoot    = 15246 50 1\n"
        },
        {
            "vanilla/scarlet_crusade.ini",
            "# Scarlet Crusade Bounty Presets (Vanilla - Eastern Kingdoms)\n"
            "[Inquisitor_Valen]\n"
            "Enabled      = 1\n"
            "Tier         = 2\n"
            "Weight       = 100\n"
            "Maps         = 0\n"
            "Zones        = all\n"
            "Name         = Inquisitor Valen\n"
            "Title        = Crimson Purifier\n"
            "Model        = e3976\n"
            "Scale        = 1.15\n"
            "WeaponMode   = 2\n"
            "CreatureType = 7\n"
            "Aura         = 23511\n"
            "Weather      = 1 0.7\n"
            "AggroSound   = 5835\n"
            "YellSpawn    = By the Light of the Crusade, the tainted shall be purged!\n"
            "YellAggro    = Heretics! Face the judgment of the Scarlet Flame!\n"
            "YellPhase50  = The Light grants me strength!\n"
            "YellDeath    = My crusade... is unfinished...\n"
            "YellFlee     = The Crusade withdraws to strike again!\n"
            "Spells       = 27577 14000 100 2 0 1, 15589 12000 80 1 37 1\n"
            "Escorts      = 2 e4295 1.0 Scarlet Zealot|Inquisitor's Guard\n"
            "DonorLoot    = 3977 75 1\n"
            "\n"
            "[Zealot_Vanguard]\n"
            "Enabled      = 1\n"
            "Tier         = 1\n"
            "Weight       = 100\n"
            "Maps         = 0\n"
            "Zones        = all\n"
            "Name         = Captain Renwick\n"
            "Title        = Scarlet Outrider\n"
            "Model        = e4302\n"
            "Scale        = 1.10\n"
            "WeaponMode   = 2\n"
            "CreatureType = 7\n"
            "YellSpawn    = A Scarlet patrol leader has been spotted nearby!\n"
            "YellAggro    = For the Scarlet Crusade!\n"
            "YellDeath    = Light... forgive me...\n"
            "YellFlee     = Fall back! Sound the retreat!\n"
            "Spells       = 15496 10000 100 0 18 1\n"
            "Escorts      = 1 e4295 0.95 Scarlet Sentry|Patrol Escort\n"
        },
        {
            "vanilla/blackrock_flame.ini",
            "# Blackrock & Molten Core Bounty Presets (Vanilla - Eastern Kingdoms)\n"
            "[Pyrelord_Ignis]\n"
            "Enabled      = 1\n"
            "Tier         = 3\n"
            "Weight       = 100\n"
            "Maps         = 0\n"
            "Zones        = all\n"
            "Name         = Pyrelord Ignis\n"
            "Title        = Scion of Ragnaros\n"
            "Model        = e12056\n"
            "Scale        = 0.85\n"
            "WeaponMode   = 1\n"
            "CreatureType = 4\n"
            "Aura         = 46231\n"
            "CameraShake  = 65\n"
            "AggroSound   = 8046\n"
            "Phase50Model = 10469\n"
            "YellSpawn    = The core erupts! Ash and flame shall consume this land!\n"
            "YellAggro    = Burn, insects! Feed the eternal fire!\n"
            "YellPhase50  = Feel the true heat of Blackrock!\n"
            "YellDeath    = The flame... fades...\n"
            "YellFlee     = Back to the molten depths!\n"
            "Spells       = 23462 11000 100 1 54 1, 38836 14000 70 0 15 1, 8599 0 30 1 15 1\n"
            "Escorts      = 2 e11667 0.80 Ember Hound|Cinder Escort\n"
            "DonorLoot    = 12056 100 2\n"
            "BonusItems   = 49426 2 100\n"
            "\n"
            "[Cinder_Warden]\n"
            "Enabled      = 1\n"
            "Tier         = 2\n"
            "Weight       = 100\n"
            "Maps         = 0\n"
            "Zones        = all\n"
            "Name         = Cinder Warden Kor\n"
            "Title        = Molten Enforcer\n"
            "Model        = e9017\n"
            "Scale        = 0.90\n"
            "WeaponMode   = 1\n"
            "CreatureType = 4\n"
            "Aura         = 46231\n"
            "YellSpawn    = A blazing elemental warden materializes nearby!\n"
            "YellAggro    = None shall quench the forge!\n"
            "YellDeath    = Extinguished...\n"
            "YellFlee     = The embers disperse...\n"
            "Spells       = 23462 12000 100 1 54 1, 16727 15000 80 0 64 1\n"
            "Escorts      = 2 e11668 0.85 Fire Spawn|Molten Escort\n"
            "DonorLoot    = 9017 75 1\n"
        },
        {
            "vanilla/scourge_plaguelands.ini",
            "# Scourge Bounty Presets (Vanilla - Eastern Kingdoms & Kalimdor)\n"
            "[Dread_Lich_Malakor]\n"
            "Enabled      = 1\n"
            "Tier         = 3\n"
            "Weight       = 100\n"
            "Maps         = 0, 1\n"
            "Zones        = all\n"
            "Name         = Malakor the Undying\n"
            "Title        = Dread Archlich\n"
            "Model        = e15990\n"
            "Scale        = 0.85\n"
            "WeaponMode   = 1\n"
            "CreatureType = 6\n"
            "Aura         = 16567\n"
            "Weather      = 2 0.85\n"
            "CameraShake  = 64\n"
            "AggroSound   = 8809\n"
            "YellSpawn    = A chill of death sweeps the horizon! Malakor has arrived!\n"
            "YellAggro    = Your souls will serve the Scourge for eternity!\n"
            "YellPhase50  = Rise, servants of frost and bone!\n"
            "YellDeath    = Impossible... death cannot claim me...\n"
            "YellFlee     = The cold reclaims the night...\n"
            "Spells       = 20741 11000 100 1 54 1, 15532 14000 80 1 54 1, 467 0 50 1 54 1\n"
            "Escorts      = 2 e10406 0.90 Plagued Ghoul|Malakor's Thrall\n"
            "DonorLoot    = 10440 100 2\n"
            "BonusItems   = 49426 2 100\n"
            "\n"
            "[Plague_Reaper]\n"
            "Enabled      = 1\n"
            "Tier         = 1\n"
            "Weight       = 100\n"
            "Maps         = 0, 1\n"
            "Zones        = all\n"
            "Name         = Deathknight Morvain\n"
            "Title        = Scourge Enforcer\n"
            "Model        = e10440\n"
            "Scale        = 1.05\n"
            "WeaponMode   = 2\n"
            "CreatureType = 6\n"
            "Aura         = 16567\n"
            "YellSpawn    = A Scourge Deathknight stalks the area!\n"
            "YellAggro    = Suffer well!\n"
            "YellDeath    = Finally... silence...\n"
            "YellFlee     = Back into the shadows!\n"
            "Spells       = 15496 10000 100 0 18 1\n"
            "Escorts      = 1 e10411 0.95 Skeletal Soldier|Scourge Guard\n"
        },
        {
            "tbc/burning_legion.ini",
            "# Burning Legion & Outland Bounty Presets (TBC - Map 530)\n"
            "[Overlord_Kazzar]\n"
            "Enabled      = 1\n"
            "Tier         = 3\n"
            "Weight       = 100\n"
            "Maps         = 530\n"
            "Zones        = all\n"
            "Name         = Overlord Kazzar\n"
            "Title        = Doombringer of the Legion\n"
            "Model        = e18728\n"
            "Scale        = 0.70\n"
            "WeaponMode   = 2\n"
            "CreatureType = 3\n"
            "Aura         = 46231\n"
            "Weather      = 3 0.8\n"
            "CameraShake  = 65\n"
            "AggroSound   = 11332\n"
            "YellSpawn    = The Legion's vanguard tears open the sky! Overlord Kazzar has come!\n"
            "YellAggro    = All mortals will perish before the Burning Legion!\n"
            "YellPhase50  = Feel the fury of Argus!\n"
            "YellDeath    = The Legion... is endless...\n"
            "YellFlee     = Back through the Twisting Nether!\n"
            "Spells       = 20741 11000 100 1 54 1, 16727 14000 85 0 18 1, 8599 0 30 1 15 1\n"
            "Escorts      = 2 e17256 0.85 Felguard Ravager|Legion Guard\n"
            "DonorLoot    = 18728 100 2\n"
            "BonusItems   = 49426 2 100\n"
            "\n"
            "[Fel_Houndmaster]\n"
            "Enabled      = 1\n"
            "Tier         = 2\n"
            "Weight       = 100\n"
            "Maps         = 530\n"
            "Zones        = all\n"
            "Name         = Wrath-Scryer Vaelor\n"
            "Title        = Legion Warbringer\n"
            "Model        = e20886\n"
            "Scale        = 0.90\n"
            "WeaponMode   = 2\n"
            "CreatureType = 3\n"
            "Aura         = 23511\n"
            "YellSpawn    = A Wrath-Scryer of the Legion hunts in Outland!\n"
            "YellAggro    = Your resistance is pathetic!\n"
            "YellDeath    = Defeated... by worms...\n"
            "YellFlee     = Retreating to the fel citadel!\n"
            "Spells       = 27577 13000 100 2 0 1, 23462 12000 80 1 54 1\n"
            "Escorts      = 2 e18852 0.90 Fel Stalker|Hound Escort\n"
            "DonorLoot    = 20886 80 1\n"
            "\n"
            "[Legion_Vanguard]\n"
            "Enabled      = 1\n"
            "Tier         = 1\n"
            "Weight       = 100\n"
            "Maps         = 530\n"
            "Zones        = all\n"
            "Name         = Forgemaster Krul\n"
            "Title        = Mo'arg Bruiser\n"
            "Model        = e16943\n"
            "Scale        = 0.95\n"
            "WeaponMode   = 2\n"
            "CreatureType = 3\n"
            "YellSpawn    = A Mo'arg Forgemaster has been sighted nearby!\n"
            "YellAggro    = Smash them to scrap!\n"
            "YellDeath    = Systems... failing...\n"
            "YellFlee     = Abandoning the forge!\n"
            "Spells       = 15496 9500 100 0 18 1\n"
            "Escorts      = 1 e18977 0.95 Fel Imp|Forge Assistant\n"
        },
        {
            "wotlk/northrend_champions.ini",
            "# Northrend & Icecrown Bounty Presets (WotLK - Map 571)\n"
            "[Blood_Prince_Draven]\n"
            "Enabled      = 1\n"
            "Tier         = 3\n"
            "Weight       = 100\n"
            "Maps         = 571\n"
            "Zones        = all\n"
            "Name         = Prince Draven\n"
            "Title        = San'layn Bloodlord\n"
            "Model        = e23953\n"
            "Scale        = 1.15\n"
            "WeaponMode   = 2\n"
            "CreatureType = 6\n"
            "Aura         = 16567\n"
            "Weather      = 2 0.9\n"
            "CameraShake  = 64\n"
            "YellSpawn    = The crimson moon rises! Prince Draven stalks Northrend!\n"
            "YellAggro    = Your blood smells exquisite!\n"
            "YellPhase50  = Savor the agony of the San'layn!\n"
            "YellDeath    = My thirst... remains...\n"
            "YellFlee     = Into the frozen mist...\n"
            "Spells       = 20741 11000 100 1 54 1, 15532 14000 75 1 54 1, 467 0 50 1 54 1\n"
            "Escorts      = 2 e24230 0.95 Crimson Acolyte|Blood Guard\n"
            "DonorLoot    = 23953 100 2\n"
            "BonusItems   = 49426 2 100\n"
            "\n"
            "[Thane_Skadi_Kin]\n"
            "Enabled      = 1\n"
            "Tier         = 2\n"
            "Weight       = 100\n"
            "Maps         = 571\n"
            "Zones        = all\n"
            "Name         = Thane Hrothgar\n"
            "Title        = Stormforged Warlord\n"
            "Model        = e26861\n"
            "Scale        = 0.90\n"
            "WeaponMode   = 2\n"
            "CreatureType = 7\n"
            "Aura         = 12544\n"
            "Weather      = 2 0.7\n"
            "YellSpawn    = A Vrykul Warlord issues a challenge across the tundra!\n"
            "YellAggro    = Show me your mettle, weaklings!\n"
            "YellPhase50  = By the Storm, I will break you!\n"
            "YellDeath    = A worthy... death...\n"
            "YellFlee     = We shall meet again in Valhalla!\n"
            "Spells       = 15659 12000 100 2 53 1, 15589 13000 80 1 37 1\n"
            "Escorts      = 2 e26683 0.95 Vrykul Berserker|Thane's Huskarl\n"
            "DonorLoot    = 26861 80 1\n"
            "\n"
            "[Frost_Ravager]\n"
            "Enabled      = 1\n"
            "Tier         = 1\n"
            "Weight       = 100\n"
            "Maps         = 571\n"
            "Zones        = all\n"
            "Name         = Glacier Crusher\n"
            "Title        = Frozen Colossus\n"
            "Model        = e29375\n"
            "Scale        = 0.80\n"
            "WeaponMode   = 0\n"
            "CreatureType = 5\n"
            "Aura         = 12544\n"
            "YellSpawn    = A massive Frost Giant lumbers into the region!\n"
            "YellAggro    = Crush the little ones!\n"
            "YellDeath    = Shattered...\n"
            "YellFlee     = Returning to the peaks...\n"
            "Spells       = 16727 12000 100 0 64 1\n"
            "Escorts      = 1 e29370 0.85 Ice Shard|Frost Escort\n"
        },
        {
             "community/README_CUSTOM_BOUNTIES.ini",
             R"GSO_README(# ==============================================================================
#  MOD-GLOBAL-SCALING-OBJECTIVES v2.3.1 - CUSTOM & COMMUNITY BOUNTY GUIDE
# ==============================================================================
#
#  IMPORTANT - DO NOT EDIT UPLOADER-PROVIDED .INI FILES!
#  -----------------------------------------------------
#  Avoid adding custom presets inside .ini files shipped with the repository
#  (vanilla/, tbc/, wotlk/, or included community/ packs): future updates may
#  overwrite those files and erase your edits. Always create brand-new .ini
#  files with unique filenames (e.g. community/my_custom_pack.ini), unique
#  [Section_ID] headers, and distinct boss names/titles.
#
#  HOW IT WORKS (100% RAM-Only - ZERO SQL, ZERO MPQ, ZERO Server Restart!)
#  -----------------------------------------------------------------------
#  The module recursively scans EVERY `.ini` file inside:
#      configs/modules/objectives/bounties/
#  (including `vanilla/`, `tbc/`, `wotlk/`, `community/`, or any folder you add).
#
#  QUICK START (4 STEPS)
#  ---------------------
#  1. Create a new `.ini` file in `community/` (e.g. `community/my_pack.ini`).
#  2. Copy one of the templates below, remove the leading `#`, and customize.
#  3. Run `.gsobj reload` in-game (or click "Reload .ini Packs" in `/gsobj`).
#  4. Test immediately anywhere with: `.gsobj bounty <Your_Section_ID>`
#
#  SYNTAX RULES
#  ------------
#  * Every bounty starts with a unique header: `[My_Boss_ID]` (avoid spaces).
#  * Comments start with `#` ANYWHERE on a line (do not use `#` inside texts).
#  * Avoid commas `,` inside `Escorts` or `Partner` names/titles.
#
#  USEFUL GM COMMANDS TO FIND IDS
#  ------------------------------
#  * Map ID & Zone ID : .gps
#  * Creature EntryID : .lookup creature <name>   |  .npc info (target mob)
#  * Spell / Item ID  : .lookup spell <name>      |  .lookup item <name>
#
# ==============================================================================
#  COMPLETE KEY REFERENCE
# ==============================================================================
#
#  --- 1. IDENTITY, TIER, RANK & SPAWN RULES ---
#  Enabled      = 1 | 0          (1 = active, 0 = ignored)
#  Tier         = 1 | 2 | 3      (1=Lieutenant Solo, 2=Champion, 3=Nemesis World)
#  Weight       = 0..10000       (spawn probability; 0 = manual/partner only)
#  Maps         = all  OR  0, 1, 530, 571
#  Zones        = all  OR  comma-separated AreaTable Zone IDs
#  Name         = <Display Name> (REQUIRED)
#  Title        = <Sub-Title>    (optional)
#  Neutral      = 1 | 0          (optional; 1=Yellow defensive, 0=Red hostile)
#  Rank         = 0..4           (optional override: 0=Normal, 1=Elite,
#                                 2=RareElite, 3=Boss Skull, 4=Rare)
#  EscortRank   = 0..4           (optional override for this bounty's escorts)
#  HealthMult       = 0.10..10.0 (optional HP multiplier on top of Tier HealthMod)
#  EscortHealthMult = 0.10..5.0  (optional HP multiplier for this bounty's escorts)
#  EscortDamageMult = 0.10..5.0  (optional damage multiplier for this bounty's escorts)
#
#  --- 2. MULTI-BOSS COUNCILS & SHARED HEALTH (2 TO 10 LINKED BOSSES) ---
#  SharedHealth = 0 | 1          (1 = linked bosses share a single HP % pool
#                                 and die together; 0 = independent HP, softened
#                                 per boss via 1/sqrt(N))
#  PartnerOnly  = 0 | 1          (1 = section only spawns when linked by another
#                                 boss's Partner key, never alone)
#  Partner      = <Format A> OR <Format B>  (up to 9 partners = 10 bosses total)
#      Format A (Section ID reference - full custom spells/yells per partner):
#        Partner = Twin_Sister_B, Council_Mage_C
#      Format B (Inline partner - quick twins/councils in one section):
#        Partner = e34496 0.85 16567 Eydis Darkbane|Dark Twin
#        (Supports: Model Scale [WeaponMode] [AuraSpellID] Name|Title)
#
#  --- 3. APPEARANCE, WEAPONS, AURA & PHASE 50% ---
#  Model        = e<CreatureEntry> OR <DisplayID>
#  Scale        = 0.0..10.0      (0 = keep source model default)
#  WeaponMode   = 0=Keep | 1=Hide | 2=Copy eEntry | 3 <MH> <OH> <Ranged>
#  CreatureType = 1=Beast, 2=Dragonkin, 3=Demon, 4=Elemental, 5=Giant,
#                 6=Undead, 7=Humanoid, 9=Mechanical
#  Aura         = <SpellID>      (46231=Fire, 12544=Frost, 467=Thorns [auto-scaled],
#                                 324=Lightning Shield [auto-scaled 9ch], 23511=Charged,
#                                 16567=Shadowform, 22577=Toxic, 45512=Arcane, 52127=Water Shield)
#  Affixes      = <list|all>     (optional thematic affix pool: flamebound, frostborn,
#                                 thornguard, stormcaller, shadowveil, venomous,
#                                 arcanebound, tidecaller - respects global .conf pool)
#  Weather      = <1=Rain|2=Snow|3=Sandstorm> <0.1..1.0>
#  CameraShake  = 0..65          |  AggroSound = <SoundEntryID>
#  Phase50Model = <DisplayID>    (direct DisplayID only, NOT eEntry)
#  YellSpawn / YellAggro / YellPhase50 / YellDeath / YellFlee
#
#  --- 4. CUSTOM COMBAT SPELLS ---
#  Spells = <SpellID> <IntervalMs> <HealthPct> <TargetType> <EmoteID> <Triggered>, ...
#    IntervalMs : ms cooldown (0 = cast ONCE when HP <= HealthPct)
#    TargetType : 0=Tank/Victim, 1=Self, 2=Random alive combat player (40 yd)
#    EmoteID    : 0=None, 15=Roar, 18=Slash, 37=Whirlwind, 53=CastDir, 54=Omni, 64=Stomp
#    Tested Safe 3.3.5a Spell IDs:
#      15496 = Cleave             | 15589 = Whirlwind          | 16727 = War Stomp
#      23462 = Fire Nova          | 38836 = Magma Blast        | 15532 = Frost Nova
#      15659 = Chain Lightning    | 20741 = Shadow Bolt Volley | 27577 = Charge
#      8599  = Enrage (0 35 1 15 1) | 467 = Thorns (0 50 1 54 1)
#
#  --- 5. ESCORTS (DOUBLE-RING FORMATION) & EXCLUSIVE PER-GUID LOOT ---
#  Escorts    = <Count 1-25> <Model> <Scale> <Name|Title>, ...
#               (Chain multiple packs for armies of 10-30+ mixed guards in concentric rings)
#  DonorLoot  = <DonorEntry> <Chance%> <Rolls>, ...
#  BonusItems = <ItemID> <Count> <Chance%>, ... (Emblems/Badges follow Rewards.EmblemItemId; skipped if 0 or replaced)
#
# ==============================================================================
#  TEMPLATE: SHARED-HEALTH TWIN BOSSES (Copy into community/my_pack.ini)
# ==============================================================================
#
# [My_Twin_Bosses]
# Enabled      = 1
# Tier         = 3
# Weight       = 100
# Maps         = all
# Zones        = all
# Name         = Fjola Dawnwing
# Title        = Light Twin
# Model        = e34497
# Scale        = 0.85
# WeaponMode   = 2
# CreatureType = 6
# Aura         = 23511
# SharedHealth = 1
# Partner      = e34496 0.85 16567 Eydis Darkbane|Dark Twin
# YellSpawn    = Light and shadow descend upon this battlefield!
# YellAggro    = Stand together, sister!
# YellDeath    = Our balance... is broken...
# Spells       = 15659 12000 100 2 53 1, 20741 15000 80 1 54 1
# Escorts      = 2 e34496 0.65 Val'kyr Shadowguard|Twin Guard
# BonusItems   = 49426 3 100
)GSO_README"
        }
    };

    uint32 written = 0;
    std::error_code ec;
    std::filesystem::path root(baseDir);
    std::filesystem::create_directories(root, ec);

    for (auto const& f : files)
    {
        std::filesystem::path fullPath = root / f.RelPath;
        std::filesystem::create_directories(fullPath.parent_path(), ec);
        if (!forceOverwrite && std::filesystem::exists(fullPath, ec))
            continue;

        std::ofstream ofs(fullPath, std::ios::out | std::ios::trunc);
        if (ofs.is_open())
        {
            ofs << f.Content;
            ++written;
        }
    }
    return written;
}

static void ParsePresetFile(
    std::filesystem::path const& path,
    std::vector<ObjConfig::BountyPresetDef>& outPresets,
    std::unordered_map<std::string, ObjConfig::BountyPresetDef>& outById)
{
    std::ifstream ifs(path);
    if (!ifs.is_open())
        return;

    bool inSection = false;
    ObjConfig::BountyPresetDef cur;

    auto commitSection = [&]()
    {
        if (inSection && !cur.Name.empty())
        {
            if (!cur.Id.empty())
                outById[ToLowerCopy(cur.Id)] = cur;
            if (cur.Enabled && !cur.PartnerOnly && cur.Weight > 0)
                outPresets.push_back(cur);
        }
    };

    std::string rawLine;
    while (std::getline(ifs, rawLine))
    {
        std::string line = StripInlineComment(rawLine);
        if (line.empty())
            continue;

        if (line.front() == '[' && line.back() == ']' && line.size() > 2)
        {
            commitSection();
            cur = ObjConfig::BountyPresetDef{};
            cur.Id = TrimCopy(line.substr(1, line.size() - 2));
            inSection = true;
            continue;
        }

        if (!inSection)
            continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;

        std::string key = ToLowerCopy(TrimCopy(line.substr(0, eq)));
        std::string val = TrimCopy(line.substr(eq + 1));
        std::string valLow = ToLowerCopy(val);

        try
        {
            if (key == "enabled")           cur.Enabled = (valLow == "1" || valLow == "true" || valLow == "yes");
            else if (key == "tier")         cur.Tier = static_cast<uint8>(std::clamp<uint32>(static_cast<uint32>(std::stoul(val)), 1u, 3u));
            else if (key == "weight")       cur.Weight = std::min<uint32>(static_cast<uint32>(std::stoul(val)), 10000u);
            else if (key == "sharedhealth") cur.SharedHealth = (valLow == "1" || valLow == "true" || valLow == "yes");
            else if (key == "partneronly")  cur.PartnerOnly = (valLow == "1" || valLow == "true" || valLow == "yes");
            else if (key == "rank")         cur.RankOverride = static_cast<int8>(std::clamp<uint32>(static_cast<uint32>(std::stoul(val)), 0u, 4u));
            else if (key == "escortrank")   cur.EscortRankOverride = static_cast<int8>(std::clamp<uint32>(static_cast<uint32>(std::stoul(val)), 0u, 4u));
            else if (key == "healthmult")       cur.HealthMultOverride = std::clamp(std::stof(val), 0.10f, 10.0f);
            else if (key == "escorthealthmult") cur.EscortHealthMultOverride = std::clamp(std::stof(val), 0.10f, 5.0f);
            else if (key == "escortdamagemult") cur.EscortDamageMultOverride = std::clamp(std::stof(val), 0.10f, 5.0f);
            else if (key == "partner" || key == "partners")
            {
                std::stringstream ss(val);
                std::string tok;
                while (std::getline(ss, tok, ','))
                {
                    std::string t = TrimCopy(tok);
                    if (t.empty())
                        continue;

                    // Format A (Section ID reference): Partner = Boss_B, Boss_C
                    if (t.find(' ') == std::string::npos && t.find('\t') == std::string::npos)
                    {
                        cur.PartnerIds.push_back(t);
                        continue;
                    }

                    // Format B (Inline definition):
                    //   Partner = e15276 0.85 Name|Title
                    //   Partner = e15276 0.85 <AuraSpellID> Name|Title
                    //   Partner = e15276 0.85 <WeaponMode> <AuraSpellID> Name|Title
                    std::stringstream is(t);
                    std::string modelTok;
                    float scaleVal = 0.0f;
                    if (is >> modelTok >> scaleVal)
                    {
                        ObjConfig::BountyEscortDef pd;
                        pd.Count = 1;
                        pd.Scale = std::clamp(scaleVal, 0.0f, 10.0f);
                        if (!modelTok.empty() && (modelTok[0] == 'e' || modelTok[0] == 'E'))
                        {
                            pd.IsCreatureEntry = true;
                            pd.ModelId = static_cast<uint32>(std::stoul(modelTok.substr(1)));
                        }
                        else
                        {
                            pd.IsCreatureEntry = false;
                            pd.ModelId = static_cast<uint32>(std::stoul(modelTok));
                        }

                        std::string rest;
                        std::getline(is, rest);
                        rest = TrimCopy(rest);

                        auto isAllDigits = [](std::string const& s) -> bool
                        {
                            return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
                        };

                        auto popLeadingNumber = [&](uint32& outNum) -> bool
                        {
                            size_t sp = rest.find_first_of(" \t");
                            if (sp == std::string::npos)
                                return false;
                            std::string firstTok = rest.substr(0, sp);
                            if (!isAllDigits(firstTok))
                                return false;
                            try
                            {
                                outNum = static_cast<uint32>(std::stoul(firstTok));
                                rest = TrimCopy(rest.substr(sp + 1));
                                return true;
                            }
                            catch (...) { return false; }
                        };

                        uint32 num1 = 0;
                        if (popLeadingNumber(num1))
                        {
                            uint32 num2 = 0;
                            if (num1 <= 3u && popLeadingNumber(num2))
                            {
                                pd.WeaponMode  = static_cast<uint8>(num1);
                                pd.AuraSpellId = num2;
                            }
                            else
                            {
                                pd.AuraSpellId = num1;
                            }
                        }

                        size_t pipe = rest.find('|');
                        if (pipe != std::string::npos)
                        {
                            pd.Name  = TrimCopy(rest.substr(0, pipe));
                            pd.Title = TrimCopy(rest.substr(pipe + 1));
                        }
                        else
                        {
                            pd.Name = rest;
                        }

                        if (pd.ModelId > 0 && !pd.Name.empty())
                            cur.InlinePartners.push_back(std::move(pd));
                    }
                }
            }
            else if (key == "maps")
            {
                if (valLow.empty() || valLow == "all") { cur.AllMaps = true; cur.Maps.clear(); }
                else { cur.AllMaps = false; cur.Maps = ParseUInt32Set(val); }
            }
            else if (key == "zones")
            {
                if (valLow.empty() || valLow == "all") { cur.AllZones = true; cur.Zones.clear(); }
                else { cur.AllZones = false; cur.Zones = ParseUInt32Set(val); }
            }
            else if (key == "name")         cur.Name = val;
            else if (key == "title")        cur.Title = val;
            else if (key == "model")
            {
                if (!val.empty() && (val[0] == 'e' || val[0] == 'E'))
                {
                    cur.IsCreatureEntry = true;
                    cur.ModelId = static_cast<uint32>(std::stoul(val.substr(1)));
                }
                else
                {
                    cur.IsCreatureEntry = false;
                    cur.ModelId = static_cast<uint32>(std::stoul(val));
                }
            }
            else if (key == "scale")        cur.Scale = std::clamp(std::stof(val), 0.0f, 10.0f);
            else if (key == "weaponmode")
            {
                std::stringstream ss(val);
                uint32 wm = 0;
                if (ss >> wm)
                {
                    cur.WeaponMode = static_cast<uint8>(std::min<uint32>(wm, 3u));
                    if (cur.WeaponMode == 3)
                    {
                        ss >> cur.CustomWeapons[0];
                        ss >> cur.CustomWeapons[1];
                        ss >> cur.CustomWeapons[2];
                    }
                }
            }
            else if (key == "creaturetype") cur.CreatureType = std::clamp<uint32>(static_cast<uint32>(std::stoul(val)), 1u, 13u);
            else if (key == "neutral")      cur.NeutralOverride = (valLow == "1" || valLow == "true") ? 1 : 0;
            else if (key == "aura")         cur.AuraSpellId = static_cast<uint32>(std::stoul(val));
            else if (key == "affixes" || key == "affix") cur.AffixMask = ParseBountyAffixPool(val);
            else if (key == "weather")
            {
                std::stringstream ss(val);
                ss >> cur.WeatherType >> cur.WeatherGrade;
            }
            else if (key == "camerashake")  cur.CameraShake = static_cast<uint32>(std::stoul(val));
            else if (key == "aggrosound")   cur.AggroSound = static_cast<uint32>(std::stoul(val));
            else if (key == "phase50model") cur.Phase50Model = static_cast<uint32>(std::stoul(val));
            else if (key == "yellspawn")    cur.YellSpawn = val;
            else if (key == "yellaggro")    cur.YellAggro = val;
            else if (key == "yellphase50")  cur.YellPhase50 = val;
            else if (key == "yelldeath")    cur.YellDeath = val;
            else if (key == "yellflee")     cur.YellFlee = val;
            else if (key == "spells")
            {
                std::stringstream ss(val);
                std::string tok;
                while (std::getline(ss, tok, ','))
                {
                    std::stringstream is(TrimCopy(tok));
                    ObjConfig::BountySpellDef sd;
                    uint32 trig = 1;
                    if (is >> sd.SpellID >> sd.IntervalMs >> sd.HealthPct >> sd.TargetType >> sd.EmoteID >> trig)
                    {
                        sd.Triggered = (trig != 0);
                        if (sd.SpellID > 0)
                            cur.Spells.push_back(sd);
                    }
                }
            }
            else if (key == "escorts")
            {
                std::stringstream ss(val);
                std::string tok;
                while (std::getline(ss, tok, ','))
                {
                    std::string t = TrimCopy(tok);
                    std::stringstream is(t);
                    ObjConfig::BountyEscortDef ed;
                    std::string modelTok;
                    if (is >> ed.Count >> modelTok >> ed.Scale)
                    {
                        ed.Count = std::min<uint32>(ed.Count, 25u);
                        if (!modelTok.empty() && (modelTok[0] == 'e' || modelTok[0] == 'E'))
                        {
                            ed.IsCreatureEntry = true;
                            ed.ModelId = static_cast<uint32>(std::stoul(modelTok.substr(1)));
                        }
                        else
                        {
                            ed.IsCreatureEntry = false;
                            ed.ModelId = static_cast<uint32>(std::stoul(modelTok));
                        }

                        std::string rest;
                        std::getline(is, rest);
                        rest = TrimCopy(rest);
                        size_t pipe = rest.find('|');
                        if (pipe != std::string::npos)
                        {
                            ed.Name  = TrimCopy(rest.substr(0, pipe));
                            ed.Title = TrimCopy(rest.substr(pipe + 1));
                        }
                        else
                        {
                            ed.Name = rest;
                        }
                        if (ed.Count > 0 && ed.ModelId > 0)
                            cur.Escorts.push_back(std::move(ed));
                    }
                }
            }
            else if (key == "donorloot")
            {
                std::stringstream ss(val);
                std::string tok;
                while (std::getline(ss, tok, ','))
                {
                    std::stringstream is(TrimCopy(tok));
                    ObjConfig::BountyDonorLootDef dl;
                    if (is >> dl.DonorEntry)
                    {
                        is >> dl.ChancePct;
                        is >> dl.Rolls;
                        dl.ChancePct = std::clamp<uint32>(dl.ChancePct, 1u, 100u);
                        dl.Rolls     = std::clamp<uint32>(dl.Rolls, 1u, 5u);
                        if (dl.DonorEntry > 0)
                            cur.DonorLoot.push_back(dl);
                    }
                }
            }
            else if (key == "bonusitems")
            {
                std::stringstream ss(val);
                std::string tok;
                while (std::getline(ss, tok, ','))
                {
                    std::stringstream is(TrimCopy(tok));
                    ObjConfig::BountyBonusItemDef bi;
                    if (is >> bi.ItemId)
                    {
                        is >> bi.Count;
                        is >> bi.ChancePct;
                        bi.Count     = std::clamp<uint32>(bi.Count, 1u, 100u);
                        bi.ChancePct = std::clamp<uint32>(bi.ChancePct, 1u, 100u);
                        if (bi.ItemId > 0)
                            cur.BonusItems.push_back(bi);
                    }
                }
            }
        }
        catch (...) {}
    }

    commitSection();
}

static size_t LoadAllBountyPresetsFromDisk()
{
    std::string dir;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        dir = ObjConfig::BountiesDir;
    }

    std::error_code ec;
    std::filesystem::path root(dir);
    if (!std::filesystem::exists(root, ec))
        ExportDefaultBountyPresets(dir, false);

    std::vector<ObjConfig::BountyPresetDef> loaded;
    std::unordered_map<std::string, ObjConfig::BountyPresetDef> loadedById;
    if (std::filesystem::exists(root, ec))
    {
        for (auto const& entry : std::filesystem::recursive_directory_iterator(root, ec))
        {
            if (entry.is_regular_file(ec) && ToLowerCopy(entry.path().extension().string()) == ".ini")
                ParsePresetFile(entry.path(), loaded, loadedById);
        }
    }

    if (loaded.empty())
    {
        ExportDefaultBountyPresets(dir, false);
        if (std::filesystem::exists(root, ec))
        {
            for (auto const& entry : std::filesystem::recursive_directory_iterator(root, ec))
                if (entry.is_regular_file(ec) && ToLowerCopy(entry.path().extension().string()) == ".ini")
                    ParsePresetFile(entry.path(), loaded, loadedById);
        }
    }

    size_t count = loaded.size();
    {
        std::unique_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        ObjConfig::Presets = std::move(loaded);
        ObjConfig::PresetsById = std::move(loadedById);
    }

    LOG_INFO("module", "[GlobalScalingObjectives] Loaded {} bounty presets ({} total sections) from '{}'.",
        count, ObjConfig::PresetsById.size(), dir);
    return count;
}

//==================================================================================================
// Addon Sync Helpers (Prefix "GSO", Zero Bot Packets)
//==================================================================================================

static bool IsAddonSubscriber(Player const* player)
{
    if (!player)
        return false;
    std::lock_guard<std::mutex> lock(ObjConfig::AddonMutex);
    return ObjConfig::AddonSubscribers.count(player->GetGUID().GetRawValue()) > 0;
}

static void SendAddonPacket(Player* player, std::string const& payload)
{
    if (!player || !player->IsInWorld() || !player->GetSession() || IsLikelyBotPlayer(player))
        return;

    std::string fullMsg = std::string(ObjConfig::ADDON_PREFIX) + "\t" + payload;
    WorldPacket data(SMSG_MESSAGECHAT, 32 + fullMsg.size());
    data << uint8(CHAT_MSG_WHISPER);
    data << int32(LANG_ADDON);
    data << player->GetGUID();
    data << uint32(0);
    data << player->GetGUID();
    data << uint32(fullMsg.size() + 1);
    data << fullMsg;
    data << uint8(0);
    player->SendDirectMessage(&data);
}

static void SendAddonConfigSync(Player* player)
{
    if (!player || !IsAddonSubscriber(player))
        return;

    bool isAdmin = player->GetSession() && player->GetSession()->GetSecurity() >= SEC_ADMINISTRATOR;
    std::ostringstream oss1, oss2, oss3, oss4, oss5, oss6;

    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::AddonSync)
            return;

        oss1 << "CFG1|"
             << (ObjConfig::Enable ? 1 : 0) << "|"
             << (ObjConfig::ZoneEnable ? 1 : 0) << "|"
             << (ObjConfig::BountyEnable ? 1 : 0) << "|"
             << (ObjConfig::DungeonEnable ? 1 : 0) << "|"
             << (ObjConfig::RaidEnable ? 1 : 0) << "|"
             << (ObjConfig::DailyEnable ? 1 : 0) << "|"
             << (ObjConfig::AutoGenerateOnEnter ? 1 : 0) << "|"
             << (ObjConfig::AnnounceChat ? 1 : 0) << "|"
             << (ObjConfig::RewardXPEnable ? 1 : 0) << "|"
             << (ObjConfig::StreakEnable ? 1 : 0) << "|"
             << ObjConfig::ZoneKillCount << "|"
             << ObjConfig::ZoneEliteCount << "|"
             << ObjConfig::BountyScanRadius << "|"
             << ObjConfig::BountySpawnMode << "|"
             << (ObjConfig::BountyNeutralUntilAttacked ? 1 : 0) << "|"
             << (ObjConfig::BountyEscortsEnable ? 1 : 0) << "|"
             << (ObjConfig::BountyAllowInDungeons ? 1 : 0) << "|"
             << ObjConfig::BountyAutoSpawnIntervalSec << "|"
             << ObjConfig::BountyAutoSpawnChancePct << "|"
             << (isAdmin ? 1 : 0) << "|"
             << (ObjConfig::BountyAffixesEnable ? 1 : 0) << "|"
             << ObjConfig::BountyAffixesCount << "|"
             << static_cast<uint32>(ObjConfig::BountyAffixesPoolMask) << "|"
             << (ObjConfig::BountyAllowInCities ? 1 : 0) << "|"
             << (ObjConfig::BountyAllowInRaids ? 1 : 0);

        oss2 << "CFG2|"
             << ObjConfig::EmblemItemId << "|"
             << ObjConfig::ZoneGold << "|" << ObjConfig::ZoneEmblems << "|"
             << ObjConfig::TierGold[1] << "|" << ObjConfig::TierEmblems[1] << "|"
             << ObjConfig::TierGold[2] << "|" << ObjConfig::TierEmblems[2] << "|"
             << ObjConfig::TierGold[3] << "|" << ObjConfig::TierEmblems[3] << "|"
             << ObjConfig::DungeonGold << "|" << ObjConfig::DungeonEmblems << "|"
             << ObjConfig::RaidGold << "|" << ObjConfig::RaidEmblems << "|"
             << ObjConfig::DailyGold << "|" << ObjConfig::DailyEmblems << "|"
             << ObjConfig::StreakBonusPct << "|" << ObjConfig::StreakMax << "|"
             << ObjConfig::BountyAffixRewardBonusPct << "|" << ObjConfig::BountyAffixBonusEmblems << "|"
             << ObjConfig::CustomRewardItemId << "|" << ObjConfig::CustomRewardItemCount << "|"
             << ObjConfig::CustomRewardItemChancePct << "|" << ObjConfig::CustomRewardItemMode << "|"
             << ObjConfig::CustomRewardItemScope;

        uint32 t1Cnt = 0, t2Cnt = 0, t3Cnt = 0;
        for (auto const& pr : ObjConfig::Presets)
        {
            if (pr.Tier == 1) ++t1Cnt;
            else if (pr.Tier == 2) ++t2Cnt;
            else if (pr.Tier == 3) ++t3Cnt;
        }

        oss3 << "CFG3|"
             << ObjConfig::TierWeight[1] << "|" << ObjConfig::TierWeight[2] << "|" << ObjConfig::TierWeight[3] << "|"
             << ObjConfig::TierDurationSec[1] << "|" << ObjConfig::TierDurationSec[2] << "|" << ObjConfig::TierDurationSec[3] << "|"
             << ObjConfig::DungeonTrashCount << "|" << ObjConfig::DungeonBossCount << "|"
             << ObjConfig::RaidBossCount << "|" << ObjConfig::DailyCount << "|"
             << t1Cnt << "|" << t2Cnt << "|" << t3Cnt << "|"
             << ObjConfig::RaidTrashCount;

        oss4 << "CFG4|"
             << ObjConfig::AffixThornguardReflectPct << "|"
             << ObjConfig::AffixShadowveilSpellReflectPct << "|"
             << std::fixed << std::setprecision(1) << ObjConfig::AffixStormcallerKnockbackYards << "|"
             << ObjConfig::AffixFrostbornCastSlowPct << "|"
             << ObjConfig::AffixArcaneboundManaCostPct << "|"
             << std::fixed << std::setprecision(1) << ObjConfig::AffixTidecallerHealPct << "|"
             << ObjConfig::AffixDispelReapplyDelayMs << "|"
             << ObjConfig::AffixStormcallerReapplyDelayMs;

        oss5 << "CFG5|"
             << (ObjConfig::BountyWeatherEnable ? 1 : 0) << "|"
             << ObjConfig::BountyWeatherFadeInSec << "|"
             << ObjConfig::BountyWeatherFadeOutSec << "|"
             << ObjConfig::BountyWeatherSteps << "|"
             << ObjConfig::BountyWeatherIntensityPct << "|"
             << (ObjConfig::BountyShakeEnable ? 1 : 0) << "|"
             << ObjConfig::BountyShakeIntensityPct << "|"
             << ObjConfig::BountyShakeDurationMs << "|"
             << ObjConfig::BountyShakePulses << "|"
             << ObjConfig::BountyShakeEvents << "|"
             << (ObjConfig::BountyShakeAllT3 ? 1 : 0);

        oss6 << "CFG6|"
             << ObjConfig::ZoneXpPct << "|"
             << ObjConfig::TierXpPct[1] << "|"
             << ObjConfig::TierXpPct[2] << "|"
             << ObjConfig::TierXpPct[3] << "|"
             << ObjConfig::DungeonXpPct << "|"
             << ObjConfig::RaidXpPct << "|"
             << ObjConfig::DailyXpPct << "|"
             << ObjConfig::KillStreakXpPct << "|"
             << ObjConfig::BountyKillXpPct << "|"
             << ObjConfig::XpBuffPct << "|"
             << ObjConfig::XpBuffDurationSec;
    }

    SendAddonPacket(player, oss1.str());
    SendAddonPacket(player, oss2.str());
    SendAddonPacket(player, oss3.str());
    SendAddonPacket(player, oss4.str());
    SendAddonPacket(player, oss5.str());
    SendAddonPacket(player, oss6.str());
}

static void SendAddonObjectivesSync(Player* player)
{
    if (!player || !IsAddonSubscriber(player))
        return;

    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::AddonSync)
            return;
    }

    ObjConfig::PlayerObjectivesData snap;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        snap = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()];
    }

    {
        std::ostringstream oss;
        oss << "ZONE|" << (snap.Zone.Active ? 1 : 0) << "|" << (snap.Zone.Completed ? 1 : 0)
            << "|" << (snap.Zone.EliteOnly ? 1 : 0) << "|" << snap.Zone.ZoneId
            << "|" << snap.Zone.Progress << "|" << snap.Zone.Goal
            << "|" << SanitizePipeText(snap.Zone.Title);
        SendAddonPacket(player, oss.str());
    }

    {
        auto fmtGuid = [](uint64 gVal, bool compact) -> std::string
        {
            std::string h = FormatGuidHex(gVal);
            if (compact && h.size() > 2 && h[0] == '0' && (h[1] == 'x' || h[1] == 'X'))
                return h.substr(2);
            return h;
        };

        bool compactGuids = (snap.Bounty.PartnerGuids.size() > 5u);
        std::string allGuids;
        if (snap.Bounty.Active)
        {
            allGuids = fmtGuid(snap.Bounty.TargetGuid.GetRawValue(), compactGuids);
            for (ObjectGuid const& pg : snap.Bounty.PartnerGuids)
            {
                if (pg && pg != snap.Bounty.TargetGuid)
                    allGuids += "," + fmtGuid(pg.GetRawValue(), compactGuids);
            }
        }

        std::string councilTag;
        if (snap.Bounty.Active && snap.Bounty.CouncilTotal > 1)
        {
            councilTag = std::to_string(static_cast<uint32>(snap.Bounty.CouncilAlive)) + "/" +
                         std::to_string(static_cast<uint32>(snap.Bounty.CouncilTotal)) +
                         (snap.Bounty.CouncilShared ? " Shared" : " Council");
        }

        std::ostringstream oss;
        oss << "BOUNTY|" << (snap.Bounty.Active ? 1 : 0) << "|" << static_cast<uint32>(snap.Bounty.Tier)
            << "|" << snap.Bounty.TargetEntry << "|" << snap.Bounty.LastDist << "|" << snap.Bounty.LastDir
            << "|" << snap.Bounty.LastHpPct << "|" << static_cast<uint32>(snap.Bounty.AffixMask)
            << "|" << snap.Bounty.LastRemSec << "|" << (snap.Bounty.InCombatGrace ? 1 : 0)
            << "|" << allGuids
            << "|" << SanitizePipeText(snap.Bounty.TargetName, compactGuids ? 18u : 56u)
            << "|" << SanitizePipeText(snap.Bounty.TargetTitle, compactGuids ? 10u : 56u)
            << "|" << councilTag
            << "|" << snap.Bounty.LastBearingDeg
            << "|" << (snap.Bounty.LastInCombat ? 1 : 0);
        SendAddonPacket(player, oss.str());
    }

    {
        std::ostringstream oss;
        oss << "INST|" << (snap.Instance.Active ? 1 : 0) << "|" << (snap.Instance.Completed ? 1 : 0)
            << "|" << (snap.Instance.IsRaid ? 1 : 0) << "|" << snap.Instance.MapId
            << "|" << snap.Instance.TrashProgress << "|" << snap.Instance.TrashGoal
            << "|" << snap.Instance.BossProgress << "|" << snap.Instance.BossGoal;
        SendAddonPacket(player, oss.str());
    }

    SendAddonPacket(player, "DAILY|CLEAR");
    for (size_t i = 0; i < snap.Dailies.size(); ++i)
    {
        auto const& d = snap.Dailies[i];
        std::ostringstream oss;
        oss << "DAILY|" << (i + 1) << "|" << (d.Completed ? 1 : 0)
            << "|" << d.Progress << "|" << d.Goal << "|" << SanitizePipeText(d.Title);
        SendAddonPacket(player, oss.str());
    }

    {
        uint64 nowMs = GetSteadyNowMs();
        uint32 buffRemSec = (snap.XpBuffExpireMs > nowMs && snap.XpBuffPct > 0)
            ? static_cast<uint32>((snap.XpBuffExpireMs - nowMs) / 1000ULL) : 0u;
        uint32 activeBuffPct = (buffRemSec > 0u) ? snap.XpBuffPct : 0u;
        std::ostringstream oss;
        oss << "STATS|" << snap.Streak << "|" << snap.TotalCompleted
            << "|" << snap.TotalZoneDone << "|" << snap.TotalBountiesDone
            << "|" << snap.TotalInstancesDone << "|" << snap.TotalDailiesDone
            << "|" << snap.TotalGoldEarned << "|" << snap.TotalEmblemsEarned
            << "|" << activeBuffPct << "|" << buffRemSec;
        SendAddonPacket(player, oss.str());
    }
}

static void SendAddonAllSync(Player* player)
{
    SendAddonConfigSync(player);
    SendAddonObjectivesSync(player);
}

static void BroadcastAddonConfigToAll()
{
    std::vector<ObjectGuid> subs;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::AddonMutex);
        for (auto const& kv : ObjConfig::AddonSubscribers)
            subs.push_back(kv.second);
    }

    for (ObjectGuid const& g : subs)
        if (Player* p = ObjectAccessor::FindPlayer(g))
            if (p->IsInWorld())
                SendAddonAllSync(p);
}

// Streams compact preset catalog chunks to the companion addon (<= 220 bytes/msg, gently paced via m_Events)
static void SendAddonPresetCatalog(Player* player)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::AddonSync)
            return;
    }

    struct PresetRow
    {
        std::string Id;
        std::string Name;
        uint8 Tier = 1;
        char Kind = 'S'; // S=Solo, C=Council, A=Army
        uint32 Count = 1;
    };

    std::vector<PresetRow> rows;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        rows.reserve(ObjConfig::Presets.size());
        for (auto const& pr : ObjConfig::Presets)
        {
            if (!pr.Enabled || pr.PartnerOnly)
                continue;

            PresetRow r;
            r.Id   = SanitizePipeText(pr.Id, 36u);
            r.Name = SanitizePipeText(pr.Name, 32u);
            // Strip custom separators (~ and ;) so client parsing is 100% safe
            for (char& ch : r.Id)   if (ch == '~' || ch == ';') ch = '_';
            for (char& ch : r.Name) if (ch == '~' || ch == ';') ch = ' ';
            r.Tier = std::clamp<uint8>(pr.Tier, 1u, 3u);

            uint32 partnerCnt = static_cast<uint32>(pr.PartnerIds.size() + pr.InlinePartners.size());
            uint32 escortCnt  = 0u;
            for (auto const& ed : pr.Escorts)
                escortCnt += ed.Count;

            if (escortCnt >= 10u)
            {
                r.Kind  = 'A';
                r.Count = escortCnt;
            }
            else if (partnerCnt > 0u)
            {
                r.Kind  = 'C';
                r.Count = std::min<uint32>(10u, 1u + partnerCnt);
            }
            else
            {
                r.Kind  = 'S';
                r.Count = escortCnt;
            }
            rows.push_back(std::move(r));
        }
    }

    std::sort(rows.begin(), rows.end(), [](PresetRow const& a, PresetRow const& b)
    {
        if (a.Tier != b.Tier) return a.Tier < b.Tier;
        return a.Name < b.Name;
    });

    // Build packets <= 215 chars each (safe below WoW 3.3.5a 255-byte CHAT_MSG_ADDON cap)
    std::vector<std::string> packets;
    packets.push_back("PRESETS|START|" + std::to_string(rows.size()));

    std::string cur = "PRESETS|ADD|";
    bool hasAny = false;
    for (auto const& r : rows)
    {
        std::string item = r.Id + "~" + r.Name + "~" + std::to_string(static_cast<uint32>(r.Tier)) +
                           "~" + std::string(1, r.Kind) + "~" + std::to_string(r.Count);
        if (hasAny && (cur.size() + 1 + item.size() > 215u))
        {
            packets.push_back(cur);
            cur = "PRESETS|ADD|" + item;
        }
        else
        {
            if (hasAny) cur += ";";
            cur += item;
            hasAny = true;
        }
    }
    if (hasAny)
        packets.push_back(cur);
    packets.push_back("PRESETS|END|" + std::to_string(rows.size()));

    // Send in gentle bursts of 12 packets every 80ms to avoid overwhelming client chat queue
    constexpr size_t BURST_SIZE = 12u;
    size_t totalPkts = packets.size();
    for (size_t offset = 0; offset < totalPkts; offset += BURST_SIZE)
    {
        size_t endIdx = std::min(totalPkts, offset + BURST_SIZE);
        std::vector<std::string> batch(packets.begin() + offset, packets.begin() + endIdx);
        uint32 delayMs = static_cast<uint32>((offset / BURST_SIZE) * 80u);
        if (delayMs == 0u)
        {
            for (std::string const& pkt : batch)
                SendAddonPacket(player, pkt);
        }
        else
        {
            player->m_Events.AddEvent(new ObjCallbackEvent(
                [player, batch = std::move(batch)]()
                {
                    if (!player || !player->IsInWorld())
                        return;
                    for (std::string const& pkt : batch)
                        SendAddonPacket(player, pkt);
                }
            ), player->m_Events.CalculateTime(delayMs));
        }
    }
}

//==================================================================================================
// Atmosphere FX: WeatherVibe-Inspired Smooth Weather & Dual-Layer Camera Shake
//==================================================================================================

static uint32 ResolveWeatherStateForIntensity(uint32 rawType, float grade)
{
    // Legacy .ini shorthand (1=Rain, 2=Snow, 3=Sandstorm) escalates Light -> Medium -> Heavy like WeatherVibe
    if (rawType == 1u) // Rain family
        return (grade <= 0.35f) ? 3u : ((grade <= 0.70f) ? 4u : 5u);
    if (rawType == 2u) // Snow family
        return (grade <= 0.35f) ? 6u : ((grade <= 0.70f) ? 7u : 8u);
    if (rawType == 3u) // Sandstorm family
        return (grade <= 0.35f) ? 22u : ((grade <= 0.70f) ? 41u : 42u);
    // Direct WoW 3.3.5a WeatherState IDs (4/5 Rain, 6/7/8 Snow, 22/41/42 Sandstorm, 86 Thunders, 90/106 Black)
    if (rawType == 4u || rawType == 5u)
        return (grade <= 0.35f) ? 3u : ((grade <= 0.70f) ? 4u : rawType);
    if (rawType == 6u || rawType == 7u || rawType == 8u)
        return (grade <= 0.35f) ? 6u : ((grade <= 0.70f) ? 7u : rawType);
    if (rawType == 22u || rawType == 41u || rawType == 42u)
        return (grade <= 0.35f) ? 22u : ((grade <= 0.70f) ? 41u : rawType);
    return rawType;
}

static void SendSmoothWeatherPacket(Player* player, uint32 state, float grade)
{
    if (!player || !player->IsInWorld() || !player->GetSession() || IsLikelyBotPlayer(player))
        return;
    // WeatherVibe rule: non-fine grades strictly within (0, 1) to avoid 3.3.5a client glitching at 0.0 / 1.0
    float g = (state == 0u) ? 0.0f : std::clamp(grade, 0.0001f, 0.9999f);
    WorldPacket data(SMSG_WEATHER, 9);
    data << uint32(state) << float(g) << uint8(0); // uint8(0) = smooth client interpolation
    player->GetSession()->SendPacket(&data);
}

static void SchedulePlayerWeatherStep(Player* player, uint32 generation, uint32 delayMs)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;
    uint64 pGuid = player->GetGUID().GetRawValue();
    player->m_Events.AddEvent(new ObjCallbackEvent(
        [player, pGuid, generation]()
        {
            if (!player || !player->IsInWorld())
                return;

            uint32 stateToSend = 0u;
            float gradeToSend = 0.0f;
            bool scheduleNext = false;
            uint32 nextDelayMs = 1000u;

            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto it = ObjConfig::PlayerWeatherStates.find(pGuid);
                if (it == ObjConfig::PlayerWeatherStates.end() || it->second.Generation != generation)
                    return;

                auto& ws = it->second;
                ++ws.StepIndex;
                float t = (ws.TotalSteps > 0u)
                    ? std::clamp(static_cast<float>(ws.StepIndex) / static_cast<float>(ws.TotalSteps), 0.0f, 1.0f)
                    : 1.0f;

                if (!ws.FadingOut)
                {
                    float nextG = 0.08f + (ws.TargetGrade - 0.08f) * t;
                    ws.CurrentGrade = std::clamp(nextG, 0.0001f, 0.9999f);
                    stateToSend     = ResolveWeatherStateForIntensity(ws.RawType, ws.CurrentGrade);
                    gradeToSend     = ws.CurrentGrade;
                    if (ws.StepIndex < ws.TotalSteps)
                    {
                        scheduleNext = true;
                        nextDelayMs  = ws.StepIntervalMs;
                    }
                }
                else
                {
                    if (ws.StepIndex >= ws.TotalSteps)
                    {
                        stateToSend = 0u; // WEATHER_STATE_FINE -> natural sky clear
                        gradeToSend = 0.0f;
                        ws.Active = false;
                        ws.FadingOut = false;
                        ws.CurrentGrade = 0.0f;
                        ws.SourceBossGuid = 0;
                    }
                    else
                    {
                        float nextG = ws.TargetGrade * (1.0f - t);
                        ws.CurrentGrade = std::clamp(nextG, 0.0001f, 0.9999f);
                        stateToSend     = ResolveWeatherStateForIntensity(ws.RawType, ws.CurrentGrade);
                        gradeToSend     = ws.CurrentGrade;
                        scheduleNext    = true;
                        nextDelayMs     = ws.StepIntervalMs;
                    }
                }
            }

            SendSmoothWeatherPacket(player, stateToSend, gradeToSend);
            if (scheduleNext)
                SchedulePlayerWeatherStep(player, generation, nextDelayMs);
        }
    ), player->m_Events.CalculateTime(std::max<uint32>(50u, delayMs)));
}

static void StartPlayerWeatherFadeIn(Player* player, uint32 rawType, float rawGrade, uint64 sourceBossGuid)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player) || rawType == 0u)
        return;

    bool wEnable = true;
    uint32 fadeInSec = 6u, steps = 5u, intensPct = 100u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        wEnable   = ObjConfig::Enable && ObjConfig::BountyWeatherEnable;
        fadeInSec = ObjConfig::BountyWeatherFadeInSec;
        steps     = std::clamp<uint32>(ObjConfig::BountyWeatherSteps, 1u, 12u);
        intensPct = std::clamp<uint32>(ObjConfig::BountyWeatherIntensityPct, 20u, 150u);
    }
    if (!wEnable)
        return;

    float scaledGrade = std::clamp((rawGrade > 0.01f ? rawGrade : 0.75f) * (static_cast<float>(intensPct) / 100.0f), 0.12f, 0.9999f);
    uint64 pGuid = player->GetGUID().GetRawValue();
    uint32 gen = 0u;
    uint32 stepMs = (fadeInSec > 0u && steps > 1u) ? std::max<uint32>(250u, (fadeInSec * 1000u) / steps) : 0u;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto& ws = ObjConfig::PlayerWeatherStates[pGuid];
        gen = ++ws.Generation;
        ws.Active         = true;
        ws.FadingOut      = false;
        ws.RawType        = rawType;
        ws.TargetGrade    = scaledGrade;
        ws.SourceBossGuid = sourceBossGuid;
        if (stepMs == 0u)
        {
            ws.CurrentGrade = scaledGrade;
            ws.StepIndex    = 1u;
            ws.TotalSteps   = 1u;
        }
        else
        {
            ws.CurrentGrade   = std::min(scaledGrade, 0.12f);
            ws.StepIndex      = 0u;
            ws.TotalSteps     = steps;
            ws.StepIntervalMs = stepMs;
        }
    }

    if (stepMs == 0u)
    {
        SendSmoothWeatherPacket(player, ResolveWeatherStateForIntensity(rawType, scaledGrade), scaledGrade);
    }
    else
    {
        float initG = std::min(scaledGrade, 0.12f);
        SendSmoothWeatherPacket(player, ResolveWeatherStateForIntensity(rawType, initG), initG);
        SchedulePlayerWeatherStep(player, gen, stepMs);
    }
}

static void StartPlayerWeatherFadeOut(Player* player, uint64 sourceBossGuid)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    uint32 fadeOutSec = 8u, steps = 5u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        fadeOutSec = ObjConfig::BountyWeatherFadeOutSec;
        steps      = std::clamp<uint32>(ObjConfig::BountyWeatherSteps, 1u, 12u);
    }

    uint64 pGuid = player->GetGUID().GetRawValue();
    uint32 gen = 0u;
    uint32 stepMs = (fadeOutSec > 0u && steps > 1u) ? std::max<uint32>(250u, (fadeOutSec * 1000u) / steps) : 0u;
    bool shouldRun = false;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto it = ObjConfig::PlayerWeatherStates.find(pGuid);
        if (it == ObjConfig::PlayerWeatherStates.end() || !it->second.Active)
            return;
        if (sourceBossGuid != 0 && it->second.SourceBossGuid != 0 && it->second.SourceBossGuid != sourceBossGuid)
            return;
        if (it->second.FadingOut)
            return;

        auto& ws = it->second;
        gen = ++ws.Generation;
        ws.FadingOut = true;
        ws.TargetGrade = std::max(0.10f, ws.CurrentGrade);
        ws.StepIndex = 0u;
        ws.TotalSteps = (stepMs == 0u) ? 1u : (steps + 1u);
        ws.StepIntervalMs = stepMs;
        if (stepMs == 0u)
        {
            ws.Active = false;
            ws.FadingOut = false;
            ws.CurrentGrade = 0.0f;
            ws.SourceBossGuid = 0;
        }
        shouldRun = true;
    }

    if (!shouldRun)
        return;

    if (stepMs == 0u)
        SendSmoothWeatherPacket(player, 0u, 0.0f);
    else
        SchedulePlayerWeatherStep(player, gen, stepMs);
}

static void FadeOutBossWeatherForNearby(Map* map, uint64 bossGuid)
{
    if (!map || bossGuid == 0)
        return;
    auto const& players = map->GetPlayers();
    for (auto itr = players.begin(); itr != players.end(); ++itr)
        if (Player* p = itr->GetSource())
            if (p->IsInWorld() && !IsLikelyBotPlayer(p))
                StartPlayerWeatherFadeOut(p, bossGuid);
}

static void TriggerPlayerCameraShake(Player* player, uint32 rawShakeId, uint8 eventBit, float eventMult)
{
    if (!player || !player->IsInWorld() || !player->GetSession() || IsLikelyBotPlayer(player))
        return;

    bool sEnable = true;
    uint32 intensPct = 100u, durMs = 1200u, pulses = 2u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        sEnable   = ObjConfig::Enable && ObjConfig::BountyShakeEnable;
        intensPct = std::clamp<uint32>(ObjConfig::BountyShakeIntensityPct, 10u, 300u);
        durMs     = std::clamp<uint32>(ObjConfig::BountyShakeDurationMs, 300u, 5000u);
        pulses    = std::clamp<uint32>(ObjConfig::BountyShakePulses, 1u, 5u);
    }
    if (!sEnable)
        return;

    uint32 dbcId = (rawShakeId > 0u) ? rawShakeId : 65u;
    float baseAmp = (rawShakeId >= 65u) ? 12.0f : ((rawShakeId >= 60u) ? 9.5f : 8.0f);
    float finalAmp = std::clamp(baseAmp * (static_cast<float>(intensPct) / 100.0f) * eventMult, 2.5f, 36.0f);
    uint32 finalDur = std::clamp<uint32>(static_cast<uint32>(std::round(static_cast<float>(durMs) * std::clamp(eventMult, 0.7f, 1.35f))), 300u, 5000u);

    // Layer 1: Native WoW 3.3.5a SMSG_CAMERA_SHAKE pulses (felt even without the companion addon)
    auto sendNativeShake = [](Player* target, uint32 sid)
    {
        if (!target || !target->IsInWorld() || !target->GetSession())
            return;
        WorldPacket data(SMSG_CAMERA_SHAKE, 8);
        data << uint32(sid) << uint32(0);
        target->GetSession()->SendPacket(&data);
    };
    sendNativeShake(player, dbcId);
    for (uint32 i = 1u; i < pulses; ++i)
    {
        uint32 delay = i * 350u;
        player->m_Events.AddEvent(new ObjCallbackEvent([player, dbcId, sendNativeShake]()
        {
            sendNativeShake(player, dbcId);
        }), player->m_Events.CalculateTime(delay));
    }

    // Layer 2: Smooth damped WorldFrame Camera Shake in GlobalScalingObjectivesUI (zero bots)
    if (IsAddonSubscriber(player))
    {
        std::ostringstream oss;
        oss << "SHAKE|" << std::fixed << std::setprecision(1) << finalAmp
            << "|" << finalDur << "|28|" << static_cast<uint32>(eventBit);
        SendAddonPacket(player, oss.str());
    }
}

static void TriggerBossCameraShakeForNearby(Creature* source, Map* map, uint32 rawShakeId, uint8 tier, uint8 eventBit, float eventMult)
{
    if (!source || !map || !source->IsInWorld())
        return;

    bool sEnable = true, allT3 = true;
    uint32 eventsMask = 7u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        sEnable    = ObjConfig::Enable && ObjConfig::BountyShakeEnable;
        eventsMask = ObjConfig::BountyShakeEvents;
        allT3      = ObjConfig::BountyShakeAllT3;
    }
    if (!sEnable || ((eventsMask & eventBit) == 0u))
        return;

    uint32 effShakeId = rawShakeId;
    if (effShakeId == 0u)
    {
        if (allT3 && tier >= 3u)
            effShakeId = 65u;
        else
            return;
    }

    auto const& players = map->GetPlayers();
    for (auto itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* p = itr->GetSource();
        if (!p || !p->IsInWorld() || !p->GetSession() || IsLikelyBotPlayer(p))
            continue;
        if (!source->IsWithinDistInMap(p, 100.0f))
            continue;
        TriggerPlayerCameraShake(p, effShakeId, eventBit, eventMult);
    }
}

//==================================================================================================
// Bounty Cleanup, Despawn & Carrier Restoration (Zero Leftovers)
//==================================================================================================

static void ReleaseBountyRef(ObjectGuid const& creatureGuid, Map* map, bool yellFlee)
{
    if (!creatureGuid)
        return;

    uint64 raw = creatureGuid.GetRawValue();
    bool removedLast = false;
    bool isSummoned = false;
    std::string fleeText;
    std::vector<uint32> aurasToRemove;
    std::vector<ObjectGuid> bossesToDespawn;
    std::vector<ObjectGuid> escortsToDespawn;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        uint64 councilId = 0;
        auto itC = ObjConfig::CreatureToCouncilId.find(raw);
        if (itC != ObjConfig::CreatureToCouncilId.end())
            councilId = itC->second;

        if (councilId != 0)
        {
            auto itGrp = ObjConfig::CouncilGroups.find(councilId);
            if (itGrp != ObjConfig::CouncilGroups.end())
            {
                removedLast = true;
                isSummoned = true;
                bossesToDespawn  = std::move(itGrp->second.BossGuids);
                escortsToDespawn = std::move(itGrp->second.EscortGuids);
                for (ObjectGuid const& bg : bossesToDespawn)
                {
                    uint64 bRaw = bg.GetRawValue();
                    ObjConfig::CreatureToCouncilId.erase(bRaw);
                    auto itB = ObjConfig::ActiveBounties.find(bRaw);
                    if (itB != ObjConfig::ActiveBounties.end())
                    {
                        if (fleeText.empty() && !itB->second.YellFlee.empty())
                            fleeText = itB->second.YellFlee;
                        if (itB->second.TideTotemGuid)
                            escortsToDespawn.push_back(itB->second.TideTotemGuid);
                        ObjConfig::ActiveBounties.erase(itB);
                    }
                }
                for (ObjectGuid const& eg : escortsToDespawn)
                    ObjConfig::EscortToBossGuid.erase(eg.GetRawValue());
                ObjConfig::CouncilGroups.erase(itGrp);
            }
        }
        else
        {
            auto it = ObjConfig::ActiveBounties.find(raw);
            if (it != ObjConfig::ActiveBounties.end())
            {
                if (it->second.RefCount <= 1u)
                {
                    removedLast      = true;
                    isSummoned       = it->second.IsSummonedCarrier;
                    fleeText         = it->second.YellFlee;
                    aurasToRemove    = std::move(it->second.AppliedAuras);
                    escortsToDespawn = std::move(it->second.EscortGuids);
                    if (it->second.TideTotemGuid)
                        escortsToDespawn.push_back(it->second.TideTotemGuid);
                    bossesToDespawn.push_back(creatureGuid);
                    for (ObjectGuid const& eg : escortsToDespawn)
                        ObjConfig::EscortToBossGuid.erase(eg.GetRawValue());
                    ObjConfig::ActiveBounties.erase(it);
                }
                else
                {
                    --it->second.RefCount;
                }
            }
        }
    }

    if (!removedLast)
        return;

    if (map)
    {
        for (ObjectGuid const& eg : escortsToDespawn)
        {
            if (Creature* esc = map->GetCreature(eg))
            {
                if (esc->IsInWorld())
                    esc->DespawnOrUnsummon();
            }
            else
            {
                ReleaseCarrierByGuid(eg.GetRawValue());
            }
        }

        bool yelled = false;
        for (ObjectGuid const& bg : bossesToDespawn)
        {
            FadeOutBossWeatherForNearby(map, bg.GetRawValue());
            if (Creature* c = map->GetCreature(bg))
            {
                if (c->IsInWorld())
                {
                    if (yellFlee && !yelled && !fleeText.empty() && c->IsAlive())
                    {
                        c->Yell(fleeText, LANG_UNIVERSAL);
                        yelled = true;
                    }

                    if (isSummoned)
                    {
                        if (c->IsAlive())
                            c->DespawnOrUnsummon();
                    }
                    else
                    {
                        for (uint32 auraId : aurasToRemove)
                            if (auraId > 0 && c->HasAura(auraId))
                                c->RemoveAurasDueToSpell(auraId);
                    }
                }
            }
            else if (isSummoned)
            {
                ReleaseCarrierByGuid(bg.GetRawValue());
            }
        }
    }
    else if (isSummoned)
    {
        for (ObjectGuid const& eg : escortsToDespawn)
            ReleaseCarrierByGuid(eg.GetRawValue());
        for (ObjectGuid const& bg : bossesToDespawn)
            ReleaseCarrierByGuid(bg.GetRawValue());
    }
}

static void ClearPlayerBounty(Player* player, bool yellFlee = false)
{
    if (!player)
        return;

    ObjectGuid oldGuid;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto& st = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()];
        if (st.Bounty.Active)
            oldGuid = st.Bounty.TargetGuid;
        st.Bounty = ObjConfig::BountyState{};
    }

    if (oldGuid)
        ReleaseBountyRef(oldGuid, player->FindMap(), yellFlee);
}

//==================================================================================================
// Bounty Combat Spell & Phase50 Event (Non-Intrusive Post-Cast Cooldown Cycle)
//==================================================================================================

struct BountySpellTimer
{
    uint32 CooldownMs = 0;
    bool FiredOnce = false;
};

class BountyCombatEvent : public BasicEvent
{
public:
    BountyCombatEvent(Creature* creature, uint64 guid, std::vector<BountySpellTimer> timers)
        : _creature(creature), _guid(guid), _timers(std::move(timers)) { }

    bool Execute(uint64, uint32) override
    {
        if (!_creature || !_creature->IsInWorld() || !_creature->IsAlive() || _creature->isDead())
            return true;

        std::vector<ObjConfig::BountySpellDef> spells;
        uint32 phase50Model = 0;
        std::string phase50Yell;
        bool phase50Done = false;
        uint32 origDisplay = 0;
        uint64 councilGroupId = 0;
        uint8 councilSlotIndex = 0;
        uint32 shakeId = 0;
        uint8 bossTier = 1;
        bool weatherActive = false;

        {
            std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
            auto it = ObjConfig::ActiveBounties.find(_guid);
            if (it == ObjConfig::ActiveBounties.end())
                return true;
            spells           = it->second.Spells;
            phase50Model     = it->second.Phase50Model;
            phase50Yell      = it->second.YellPhase50;
            phase50Done      = it->second.Phase50Triggered;
            origDisplay      = it->second.OriginalDisplayId;
            councilGroupId   = it->second.CouncilGroupId;
            councilSlotIndex = it->second.CouncilSlotIndex;
            shakeId          = it->second.CameraShake;
            bossTier         = it->second.Tier;
            weatherActive    = it->second.WeatherActive;
        }

        if (_timers.size() != spells.size())
            _timers.assign(spells.size(), BountySpellTimer{});

        if (!_creature->IsInCombat())
        {
            uint32 pacingMs = 0u;
            {
                std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                pacingMs = ObjConfig::BountyCouncilSpellPacingMs;
            }
            // Stagger initial offensive casts across council members based on configured pacing
            uint32 staggerMs = (councilGroupId != 0 && pacingMs > 0u)
                ? (static_cast<uint32>(councilSlotIndex) * pacingMs + urand(0u, std::min<uint32>(1200u, pacingMs)))
                : 0u;
            for (size_t i = 0; i < spells.size(); ++i)
            {
                _timers[i].FiredOnce = false;
                _timers[i].CooldownMs = (spells[i].IntervalMs > 0) ? (spells[i].IntervalMs / 2 + staggerMs) : 0;
            }
            if (weatherActive)
            {
                {
                    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                    auto it = ObjConfig::ActiveBounties.find(_guid);
                    if (it != ObjConfig::ActiveBounties.end())
                        it->second.WeatherActive = false;
                }
                FadeOutBossWeatherForNearby(_creature->FindMap(), _guid);
            }
            if (phase50Done && _creature->GetHealthPct() >= 98.0f)
            {
                if (origDisplay > 0 && _creature->GetDisplayId() != origDisplay)
                    _creature->SetDisplayId(origDisplay);
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto it = ObjConfig::ActiveBounties.find(_guid);
                if (it != ObjConfig::ActiveBounties.end())
                    it->second.Phase50Triggered = false;
            }
            _creature->m_Events.AddEvent(new BountyCombatEvent(_creature, _guid, std::move(_timers)), _creature->m_Events.CalculateTime(1000));
            return true;
        }

        // Tick Overworld Champion Affixes directly on the creature every second in combat
        if (Map* cMap = _creature->FindMap())
            TickActiveBountyAffixMechanics(_creature, cMap);

        // Phase 50% transition (Morph + Yell + Roar + Epic Phase Camera Shake)
        if (!phase50Done && _creature->GetHealthPct() <= 50.0f && (phase50Model > 0 || !phase50Yell.empty() || shakeId > 0 || bossTier >= 3u))
        {
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto it = ObjConfig::ActiveBounties.find(_guid);
                if (it != ObjConfig::ActiveBounties.end())
                    it->second.Phase50Triggered = true;
            }
            if (phase50Model > 0)
            {
                _creature->SetDisplayId(phase50Model);
                _creature->CastSpell(_creature, 24085, true);
            }
            if (!phase50Yell.empty())
                _creature->Yell(phase50Yell, LANG_UNIVERSAL);
            if (phase50Model > 0 || !phase50Yell.empty())
                _creature->HandleEmoteCommand(15);
            TriggerBossCameraShakeForNearby(_creature, _creature->FindMap(), shakeId, bossTier, 4u, 1.15f);
        }

        for (size_t i = 0; i < spells.size(); ++i)
        {
            if (_timers[i].CooldownMs > 1000) _timers[i].CooldownMs -= 1000;
            else _timers[i].CooldownMs = 0;
        }

        bool busy = _creature->HasUnitState(UNIT_STATE_CASTING) ||
                    _creature->IsNonMeleeSpellCast(false) ||
                    _creature->HasUnitState(UNIT_STATE_STUNNED | UNIT_STATE_CONFUSED | UNIT_STATE_FLEEING);

        if (!busy)
        {
            for (size_t i = 0; i < spells.size(); ++i)
            {
                auto const& sp = spells[i];
                auto& tm = _timers[i];
                if (tm.CooldownMs > 0 || (sp.IntervalMs == 0 && tm.FiredOnce))
                    continue;
                if (_creature->GetHealthPct() > sp.HealthPct)
                    continue;

                uint32 resolvedSpellId = ResolveLevelScaledSpellId(sp.SpellID, _creature->GetLevel());
                SpellInfo const* sInfo = sSpellMgr->GetSpellInfo(resolvedSpellId);
                if (!sInfo)
                    continue;

                Unit* tgt = nullptr;
                if (sp.TargetType == 0)      tgt = _creature->GetVictim();
                else if (sp.TargetType == 1) tgt = _creature;
                else if (sp.TargetType == 2) { tgt = SelectRandomAliveCombatPlayer(_creature, 40.0f); if (!tgt) tgt = _creature->GetVictim(); }

                if (tgt == _creature && !sInfo->IsPositive())
                    tgt = _creature->GetVictim();
                if (!tgt)
                    continue;

                // Enforce the configured pacing window between offensive council casts (0 = disabled)
                uint32 pacingMs = 0u;
                if (councilGroupId != 0 && !sInfo->IsPositive() && sp.IntervalMs > 0)
                {
                    std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                    pacingMs = ObjConfig::BountyCouncilSpellPacingMs;
                }

                bool isOffensiveTimed = (pacingMs > 0u);
                uint64 nowMs = 0;
                if (isOffensiveTimed)
                {
                    nowMs = GetSteadyNowMs();
                    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                    auto itGrp = ObjConfig::CouncilGroups.find(councilGroupId);
                    if (itGrp != ObjConfig::CouncilGroups.end() && nowMs < itGrp->second.NextCouncilSpellMs)
                        continue;
                }

                if (_creature->CastSpell(tgt, resolvedSpellId, sp.Triggered) == SPELL_CAST_OK)
                {
                    if (isOffensiveTimed)
                    {
                        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                        auto itGrp = ObjConfig::CouncilGroups.find(councilGroupId);
                        if (itGrp != ObjConfig::CouncilGroups.end())
                            itGrp->second.NextCouncilSpellMs = nowMs + static_cast<uint64>(pacingMs);
                    }
                    if (sp.EmoteID > 0)
                        _creature->HandleEmoteCommand(sp.EmoteID);
                    if (sp.IntervalMs == 0) tm.FiredOnce = true;
                    else tm.CooldownMs = sp.IntervalMs;
                    break;
                }
            }
        }

        _creature->m_Events.AddEvent(new BountyCombatEvent(_creature, _guid, std::move(_timers)), _creature->m_Events.CalculateTime(1000));
        return true;
    }

private:
    Creature* _creature;
    uint64 _guid;
    std::vector<BountySpellTimer> _timers;
};

//==================================================================================================
// Rewards, Donor Loot & Daily Contracts
//==================================================================================================

static bool IsChatAnnounceEnabled()
{
    std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
    return ObjConfig::AnnounceChat;
}

static uint8 GetMinLevelForCurrencyItem(uint32 itemId)
{
    switch (itemId)
    {
        // WotLK Emblems (Heroism, Valor, Conquest, Triumph, Frost) -> Level 80+
        case 40752u:
        case 40753u:
        case 45624u:
        case 47241u:
        case 49426u:
            return 80u;
        // TBC Badge of Justice -> Level 70+
        case 29434u:
            return 70u;
        default:
            return 0u;
    }
}

static void GrantBountyDonorAndBonusLoot(Player* player, std::vector<ObjConfig::BountyDonorLootDef> const& donors, std::vector<ObjConfig::BountyBonusItemDef> const& bonusItems, uint8 bountyTier = 1)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    bool announce = IsChatAnnounceEnabled();
    uint8 playerLvl = player->GetLevel();

    uint32 activeEmblemId = 0u, customItemId = 0u, customItemMode = 0u, customItemScope = 0u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        activeEmblemId  = ObjConfig::EmblemItemId;
        customItemId    = ObjConfig::CustomRewardItemId;
        customItemMode  = ObjConfig::CustomRewardItemMode;
        customItemScope = ObjConfig::CustomRewardItemScope;
    }
    bool customReplacesBountyEmblem = (customItemId > 0u && customItemMode == 1u) &&
        (customItemScope == 0u || customItemScope == 1u || (customItemScope == 2u && bountyTier >= 3u));

    for (auto const& dl : donors)
    {
        CreatureTemplate const* donorTpl = sObjectMgr->GetCreatureTemplate(dl.DonorEntry);
        if (!donorTpl || donorTpl->lootid == 0)
            continue;

        for (uint32 r = 0; r < dl.Rolls; ++r)
        {
            if (dl.ChancePct < 100u && urand(1, 100) > dl.ChancePct)
                continue;

            Loot tempLoot;
            tempLoot.FillLoot(donorTpl->lootid, LootTemplates_Creature, player, true, true);
            if (tempLoot.items.empty())
                continue;

            std::vector<uint32> validItems;
            for (LootItem const& li : tempLoot.items)
            {
                uint8 minCurrLvl = GetMinLevelForCurrencyItem(li.itemid);
                if (minCurrLvl > 0 && playerLvl < minCurrLvl)
                    continue;
                if (ItemTemplate const* proto = sObjectMgr->GetItemTemplate(li.itemid))
                    if (proto->Class != ITEM_CLASS_QUEST && proto->Quality >= ITEM_QUALITY_UNCOMMON)
                        validItems.push_back(li.itemid);
            }
            if (validItems.empty())
                continue;

            uint32 picked = validItems[urand(0, static_cast<uint32>(validItems.size() - 1))];
            if (player->AddItem(picked, 1))
            {
                if (announce && player->GetSession())
                    if (ItemTemplate const* proto = sObjectMgr->GetItemTemplate(picked))
                        ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r Bounty Trophy Loot: |cffffd700[{}]|r", proto->Name1);
            }
        }
    }

    for (auto const& bi : bonusItems)
    {
        if (bi.ItemId == 0 || bi.Count == 0)
            continue;

        uint32 finalItemId = bi.ItemId;
        // If .ini BonusItems specifies a WotLK Emblem or TBC Badge (e.g. 49426), follow the server's active Currency Preset!
        if (GetMinLevelForCurrencyItem(finalItemId) > 0u)
        {
            if (activeEmblemId == 0u || customReplacesBountyEmblem)
                continue; // Currency disabled (None/Off) or replaced by Custom Item -> never drop Frost Emblems!
            finalItemId = activeEmblemId;
        }

        uint8 minCurrLvl = GetMinLevelForCurrencyItem(finalItemId);
        if (minCurrLvl > 0 && playerLvl < minCurrLvl)
            continue;
        if (bi.ChancePct < 100u && urand(1, 100) > bi.ChancePct)
            continue;
        if (ItemTemplate const* proto = sObjectMgr->GetItemTemplate(finalItemId))
        {
            if (player->AddItem(finalItemId, bi.Count) && announce && player->GetSession())
                ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r Bounty Bonus Item: |cffffd700[{}] x{}|r", proto->Name1, bi.Count);
        }
    }
}

static std::vector<ObjConfig::DailyContractState> BuildDailyContracts(uint64 daySeed, uint32 nonce, uint32 count)
{
    struct TemplateDef
    {
        uint8 Kind;
        uint32 Param;
        uint32 Goal;
        char const* Title;
    };

    static const TemplateDef pool[] = {
        { ObjConfig::DAILY_SLAY_ANY,        0, 25, "Skirmisher: Slay 25 enemies" },
        { ObjConfig::DAILY_SLAY_TYPE,       1, 15, "Beast Hunt: Slay 15 Beasts" },
        { ObjConfig::DAILY_SLAY_TYPE,       3, 15, "Demon Purge: Slay 15 Demons" },
        { ObjConfig::DAILY_SLAY_TYPE,       6, 15, "Undead Cleanse: Slay 15 Undead" },
        { ObjConfig::DAILY_SLAY_TYPE,       7, 15, "Outlaw Sweep: Slay 15 Humanoids" },
        { ObjConfig::DAILY_SLAY_TYPE,       4, 12, "Elemental Quench: Slay 12 Elementals" },
        { ObjConfig::DAILY_SLAY_TYPE,       2, 12, "Wyrm Slayer: Slay 12 Dragonkin" },
        { ObjConfig::DAILY_SLAY_ELITES,     0, 8,  "Elite Hunter: Slay 8 Elites or Rares" },
        { ObjConfig::DAILY_DUNGEON_BOSSES,  0, 3,  "Dungeon Explorer: Defeat 3 Dungeon Bosses" },
        { ObjConfig::DAILY_RAID_BOSSES,     0, 2,  "Raid Conqueror: Defeat 2 Raid Bosses" },
        { ObjConfig::DAILY_COMPLETE_BOUNTY, 0, 2,  "Bounty Tracker: Complete 2 Bounty Hunts" },
        { ObjConfig::DAILY_COMPLETE_ZONE,   0, 2,  "Zone Liberator: Complete 2 Zone Objectives" },
    };

    constexpr size_t poolSize = sizeof(pool) / sizeof(pool[0]);
    std::vector<size_t> indices(poolSize);
    for (size_t i = 0; i < poolSize; ++i)
        indices[i] = i;

    uint64 seed = (daySeed + 1ULL) * 0x9E3779B97F4A7C15ULL + static_cast<uint64>(nonce) * 0xBF58476D1CE4E5B9ULL + 4242ULL;
    auto nextRand = [&](uint32 maxExcl) -> uint32
    {
        if (maxExcl <= 1) return 0;
        seed ^= seed >> 12;
        seed ^= seed << 25;
        seed ^= seed >> 27;
        return static_cast<uint32>((seed * 2685821657736338717ULL) % maxExcl);
    };

    for (size_t i = poolSize; i > 1; --i)
    {
        size_t j = nextRand(static_cast<uint32>(i));
        std::swap(indices[i - 1], indices[j]);
    }

    uint32 targetCount = std::clamp<uint32>(count, 1u, 3u);
    std::vector<ObjConfig::DailyContractState> out;
    out.reserve(targetCount);
    for (size_t i = 0; i < poolSize && out.size() < targetCount; ++i)
    {
        TemplateDef const& def = pool[indices[i]];
        ObjConfig::DailyContractState d;
        d.Kind = def.Kind;
        d.Param = def.Param;
        d.Goal = def.Goal;
        d.Progress = 0;
        d.Completed = false;
        d.Title = def.Title;
        out.push_back(std::move(d));
    }
    return out;
}

static void EnsureDailyContractsInitialized(Player* player, bool forceReroll)
{
    if (!player || IsLikelyBotPlayer(player))
        return;

    bool modOn = false, dailyOn = false;
    uint32 dailyCount = 3;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn      = ObjConfig::Enable;
        dailyOn    = ObjConfig::DailyEnable;
        dailyCount = ObjConfig::DailyCount;
    }

    if (!modOn || !dailyOn)
        return;

    uint64 today = static_cast<uint64>(std::time(nullptr) / 86400);
    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
    auto& st = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()];
    if (forceReroll || st.DailyDaySeed != today || st.Dailies.size() != dailyCount)
    {
        if (forceReroll) ++st.DailyRerollNonce;
        else st.DailyRerollNonce = 0;

        st.DailyDaySeed = today;
        st.Dailies = BuildDailyContracts(today, st.DailyRerollNonce, dailyCount);
    }
}

static thread_local bool s_inObjectiveAwardXP = false;

static void AwardObjectiveCompletion(Player* player, char const* kindLabel, std::string const& title, uint32 baseGold, uint32 baseEmblems, uint8 statBucket, float extraRewardMult = 1.0f, uint8 bountyTier = 0, uint32 xpPct = 100u)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    bool announce = true, xpOn = true, streakOn = true;
    uint32 emblemItemId = 0, streakBonusPct = 10, streakMax = 5;
    uint32 xpBuffPctCfg = 15, xpBuffDurSecCfg = 600;
    uint32 customItemId = 0, customItemCount = 1, customItemChance = 100, customItemMode = 0, customItemScope = 0;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        announce         = ObjConfig::AnnounceChat;
        xpOn             = ObjConfig::RewardXPEnable;
        streakOn         = ObjConfig::StreakEnable;
        emblemItemId     = ObjConfig::EmblemItemId;
        customItemId     = ObjConfig::CustomRewardItemId;
        customItemCount  = ObjConfig::CustomRewardItemCount;
        customItemChance = ObjConfig::CustomRewardItemChancePct;
        customItemMode   = ObjConfig::CustomRewardItemMode;
        customItemScope  = ObjConfig::CustomRewardItemScope;
        streakBonusPct   = ObjConfig::StreakBonusPct;
        streakMax        = ObjConfig::StreakMax;
        xpBuffPctCfg     = ObjConfig::XpBuffPct;
        xpBuffDurSecCfg  = ObjConfig::XpBuffDurationSec;
    }

    uint32 maxLevel = std::max<uint32>(1u, sWorld->getIntConfig(CONFIG_MAX_PLAYER_LEVEL));
    bool belowMaxLvl = (player->GetLevel() < maxLevel);
    bool grantedXpBuff = false;
    uint32 newStreak = 0;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto& st = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()];
        if (streakOn)
            st.Streak = std::min<uint32>(streakMax, st.Streak + 1u);
        newStreak = st.Streak;
        ++st.TotalCompleted;
        if (statBucket == 1) ++st.TotalZoneDone;
        else if (statBucket == 2) ++st.TotalBountiesDone;
        else if (statBucket == 3 || statBucket == 5) ++st.TotalInstancesDone;
        else if (statBucket == 4) ++st.TotalDailiesDone;
        if (xpOn && belowMaxLvl && xpBuffPctCfg > 0u && xpBuffDurSecCfg > 0u)
        {
            st.XpBuffPct      = xpBuffPctCfg;
            st.XpBuffExpireMs = GetSteadyNowMs() + static_cast<uint64>(xpBuffDurSecCfg) * 1000ULL;
            grantedXpBuff     = true;
        }
    }

    float streakMult = (streakOn && newStreak > 0)
        ? (1.0f + static_cast<float>(newStreak * streakBonusPct) / 100.0f)
        : 1.0f;
    float totalMult = streakMult * std::max(1.0f, extraRewardMult);

    float goldLevelMult = 1.0f;
    if (belowMaxLvl)
    {
        float lvlRatio = static_cast<float>(player->GetLevel()) / static_cast<float>(maxLevel);
        goldLevelMult = lvlRatio * lvlRatio;
    }

    uint32 finalGold = (baseGold > 0)
        ? std::max<uint32>(1u, static_cast<uint32>(std::round(static_cast<float>(baseGold) * totalMult * goldLevelMult)))
        : 0u;
    if (finalGold > 0)
        player->ModifyMoney(static_cast<int32>(finalGold * 10000u));

    uint32 awardedXP = 0;
    if (xpOn && belowMaxLvl && xpPct > 0u)
    {
        if (QuestXPEntry const* xpEntry = sQuestXPStore.LookupEntry(player->GetLevel()))
        {
            uint32 diffIdx = (statBucket == 3 || statBucket == 5) ? 6u : ((statBucket == 2) ? 5u : 4u);
            uint32 baseXp = xpEntry->Exp[diffIdx];
            if (baseXp > 0)
            {
                float objXpMult = static_cast<float>(xpPct) / 100.0f;
                awardedXP = static_cast<uint32>(std::round(static_cast<float>(baseXp) * sWorld->getRate(RATE_XP_QUEST) * totalMult * objXpMult));
                if (awardedXP > 0)
                {
                    s_inObjectiveAwardXP = true;
                    player->GiveXP(awardedXP, nullptr);
                    s_inObjectiveAwardXP = false;
                }
            }
        }
    }

    bool customScopeMatch = (customItemScope == 0u) ||
                            (customItemScope == 1u && statBucket == 2u) ||
                            (customItemScope == 2u && (statBucket == 3u || statBucket == 5u || (statBucket == 2u && bountyTier >= 3u))) ||
                            (customItemScope == 3u && statBucket != 2u) ||
                            (customItemScope == 4u && statBucket == 3u) ||
                            (customItemScope == 5u && statBucket == 5u);
    ItemTemplate const* customProto = (customItemId > 0u && customScopeMatch) ? sObjectMgr->GetItemTemplate(customItemId) : nullptr;
    bool replaceEmblem = (customProto != nullptr) && (customItemMode == 1u);

    uint32 awardedEmblems = 0;
    std::string awardedCurrencyName;
    uint8 minEmblemLvl = GetMinLevelForCurrencyItem(emblemItemId);
    if (!replaceEmblem && emblemItemId > 0 && baseEmblems > 0 && player->GetLevel() >= minEmblemLvl)
    {
        if (ItemTemplate const* embProto = sObjectMgr->GetItemTemplate(emblemItemId))
        {
            if (player->AddItem(emblemItemId, baseEmblems))
            {
                awardedEmblems = baseEmblems;
                awardedCurrencyName = embProto->Name1;
            }
        }
    }

    uint32 awardedCustomQty = 0;
    std::string awardedCustomName;
    if (customProto)
    {
        uint8 minCustomLvl = GetMinLevelForCurrencyItem(customItemId);
        uint32 desiredQty  = (customItemCount == 0u) ? baseEmblems : customItemCount;
        if (desiredQty > 0u && player->GetLevel() >= minCustomLvl &&
            (customItemChance >= 100u || urand(1, 100) <= customItemChance))
        {
            if (player->AddItem(customItemId, desiredQty))
            {
                awardedCustomQty  = desiredQty;
                awardedCustomName = customProto->Name1;
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto& st = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()];
        st.TotalGoldEarned += finalGold;
        st.TotalEmblemsEarned += awardedEmblems;
    }

    if (announce && player->GetSession())
    {
        std::ostringstream msg;
        msg << "|cff33ccff[Objectives]|r " << kindLabel << " Complete: " << title << " -> ";
        if (finalGold > 0)        msg << "+" << finalGold << "g ";
        if (awardedXP > 0)        msg << "+" << awardedXP << " XP ";
        if (awardedEmblems > 0)   msg << "+" << awardedEmblems << " [" << (awardedCurrencyName.empty() ? "Emblem" : awardedCurrencyName) << "] ";
        if (awardedCustomQty > 0) msg << "+" << awardedCustomQty << " [" << awardedCustomName << "] ";
        if (streakOn && newStreak > 0) msg << "(Streak x" << newStreak << ") ";
        if (grantedXpBuff) msg << "|cffcc88ff[XP Buff +" << xpBuffPctCfg << "% / " << (xpBuffDurSecCfg / 60u) << "m]|r";
        ChatHandler(player->GetSession()).PSendSysMessage("{}", msg.str());
    }

    if (IsAddonSubscriber(player))
    {
        std::ostringstream oss;
        oss << "COMPLETE|" << kindLabel << "|" << SanitizePipeText(title)
            << "|" << finalGold << "|" << awardedEmblems << "|" << awardedXP << "|" << newStreak
            << "|" << awardedCustomQty << "|" << SanitizePipeText(awardedCustomName, 36u);
        SendAddonPacket(player, oss.str());
    }
}

static void AdvanceDailyContracts(Player* player, uint8 eventKind, uint32 creatureType = 0)
{
    if (!player || IsLikelyBotPlayer(player))
        return;

    bool modOn = false, dailyOn = false;
    uint32 dailyGold = 50, dailyEmb = 2, dailyXp = 125;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn     = ObjConfig::Enable;
        dailyOn   = ObjConfig::DailyEnable;
        dailyGold = ObjConfig::DailyGold;
        dailyEmb  = ObjConfig::DailyEmblems;
        dailyXp   = ObjConfig::DailyXpPct;
    }

    if (!modOn || !dailyOn)
        return;

    EnsureDailyContractsInitialized(player, false);

    std::vector<std::string> newlyCompleted;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto& st = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()];
        for (auto& d : st.Dailies)
        {
            if (d.Completed) continue;
            bool match = (d.Kind == eventKind) && (eventKind != ObjConfig::DAILY_SLAY_TYPE || d.Param == creatureType);
            if (!match) continue;
            ++d.Progress;
            if (d.Progress >= d.Goal)
            {
                d.Progress = d.Goal;
                d.Completed = true;
                newlyCompleted.push_back(d.Title);
            }
        }
    }

    for (std::string const& t : newlyCompleted)
        AwardObjectiveCompletion(player, "Daily Contract", t, dailyGold, dailyEmb, 4, 1.0f, 0, dailyXp);
}

//==================================================================================================
// Zone, Bounty (TempSummon Nemesis + Fallback Promote) & Instance Objective Spawners
//==================================================================================================

static void TryStartZoneObjectiveForPlayer(Player* player, bool forceNew)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    Map* map = player->FindMap();
    if (!map)
        return;

    bool isDun = false, isRaid = false, isBG = false;
    GetMapEnv(map, isDun, isRaid, isBG);
    if (isDun || isRaid || isBG)
        return;
    if (IsPlayerInProtectedCityOrSanctuary(player))
        return;

    uint32 mapId = map->GetId();
    uint32 zoneId = player->GetZoneId();

    bool modOn = false, zoneOn = false;
    uint32 killGoal = 12, eliteGoal = 4, eliteChance = 25;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn       = ObjConfig::Enable;
        zoneOn      = ObjConfig::ZoneEnable && (ObjConfig::ExcludedMaps.count(mapId) == 0);
        killGoal    = ObjConfig::ZoneKillCount;
        eliteGoal   = ObjConfig::ZoneEliteCount;
        eliteChance = ObjConfig::ZoneEliteChancePct;
    }

    if (!modOn || !zoneOn)
        return;

    if (!forceNew)
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto const& z = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()].Zone;
        if (z.Active && !z.Completed && z.MapId == mapId && z.ZoneId == zoneId)
            return;
    }

    std::list<Creature*> nearby;
    Acore::AnyUnitInObjectRangeCheck check(player, 180.0f);
    Acore::CreatureListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(player, nearby, check);
    Cell::VisitObjects(player, searcher, 180.0f);

    uint32 hostileCount = 0, eliteCount = 0;
    for (Creature* c : nearby)
    {
        if (!c || !c->IsAlive() || c->isDead()) continue;
        CreatureTemplate const* cInfo = c->GetCreatureTemplate();
        if (!IsEligibleHostileTarget(c, cInfo, player)) continue;
        ++hostileCount;
        if (IsEliteOrRareCreature(c, cInfo)) ++eliteCount;
    }

    if (hostileCount == 0)
        return;

    bool pickElite = (eliteCount >= 2u) && (urand(1, 100) <= eliteChance);

    ObjConfig::ZoneObjectiveState z;
    z.Active    = true;
    z.Completed = false;
    z.EliteOnly = pickElite;
    z.MapId     = mapId;
    z.ZoneId    = zoneId;
    z.Progress  = 0;
    z.Goal      = pickElite ? eliteGoal : killGoal;
    z.Title     = pickElite
        ? ("Elite Purge: Defeat " + std::to_string(z.Goal) + " Elites")
        : ("Zone Skirmish: Defeat " + std::to_string(z.Goal) + " Enemies");

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerStates[player->GetGUID().GetRawValue()].Zone = std::move(z);
    }

    SendAddonObjectivesSync(player);
}

static bool SelectBountyPreset(uint32 mapId, uint32 zoneId, uint8 requestedTier, std::string const& requestedName, ObjConfig::BountyPresetDef& outPreset)
{
    std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
    if (ObjConfig::Presets.empty())
        return false;

    std::string reqLow = ToLowerCopy(TrimCopy(requestedName));
    if (!reqLow.empty())
    {
        for (auto const& pr : ObjConfig::Presets)
        {
            if (ToLowerCopy(pr.Id) == reqLow || ToLowerCopy(pr.Name).find(reqLow) != std::string::npos)
            {
                outPreset = pr;
                return true;
            }
        }
    }

    uint8 targetTier = requestedTier;
    if (targetTier < 1 || targetTier > 3)
    {
        uint32 w1 = ObjConfig::TierWeight[1];
        uint32 w2 = ObjConfig::TierWeight[2];
        uint32 w3 = ObjConfig::TierWeight[3];
        uint32 sum = w1 + w2 + w3;
        if (sum == 0)
            targetTier = 1;
        else
        {
            uint32 roll = urand(1, sum);
            if (roll <= w1) targetTier = 1;
            else if (roll <= w1 + w2) targetTier = 2;
            else targetTier = 3;
        }
    }

    auto collectCandidates = [&](bool strictMap, bool strictTier) -> std::vector<ObjConfig::BountyPresetDef const*>
    {
        std::vector<ObjConfig::BountyPresetDef const*> list;
        for (auto const& pr : ObjConfig::Presets)
        {
            if (!pr.Enabled) continue;
            if (strictTier && pr.Tier != targetTier) continue;
            if (strictMap)
            {
                if (!pr.AllMaps && pr.Maps.count(mapId) == 0) continue;
                if (!pr.AllZones && pr.Zones.count(zoneId) == 0) continue;
            }
            list.push_back(&pr);
        }
        return list;
    };

    auto pool = collectCandidates(true, true);
    if (pool.empty()) pool = collectCandidates(true, false);
    if (pool.empty()) pool = collectCandidates(false, true);
    if (pool.empty()) pool = collectCandidates(false, false);
    if (pool.empty()) return false;

    uint32 totalW = 0;
    for (auto const* pr : pool) totalW += std::max<uint32>(1u, pr->Weight);
    uint32 pick = urand(1, totalW);
    uint32 acc = 0;
    for (auto const* pr : pool)
    {
        acc += std::max<uint32>(1u, pr->Weight);
        if (pick <= acc)
        {
            outPreset = *pr;
            if (requestedTier >= 1 && requestedTier <= 3)
                outPreset.Tier = requestedTier;
            return true;
        }
    }

    outPreset = *pool.front();
    return true;
}

static void ApplyModelAndWeapons(Creature* creature, uint32 modelId, bool isEntry, float scale, uint8 weaponMode, uint32 const customWeapons[3], uint32& outDisplayId)
{
    outDisplayId = creature->GetDisplayId();
    uint32 targetDisplay = 0;
    float resolvedScale = scale;

    if (modelId > 0)
    {
        if (isEntry)
        {
            if (CreatureTemplate const* srcTpl = sObjectMgr->GetCreatureTemplate(modelId))
            {
                if (CreatureModel const* mod = srcTpl->GetModelByIdx(0))
                {
                    targetDisplay = mod->CreatureDisplayID;
                    if (resolvedScale <= 0.0f && mod->DisplayScale > 0.0f)
                        resolvedScale = mod->DisplayScale;
                }
            }
        }
        else
        {
            targetDisplay = modelId;
        }
    }

    if (targetDisplay > 0)
    {
        creature->SetNativeDisplayId(targetDisplay);
        creature->SetDisplayId(targetDisplay);
        outDisplayId = targetDisplay;
    }

    if (resolvedScale > 0.05f)
        creature->SetObjectScale(resolvedScale);

    if (weaponMode == 1)
    {
        for (uint32 i = 0; i < 3; ++i)
            creature->SetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID + i, 0);
    }
    else if (weaponMode == 2 && isEntry && modelId > 0)
    {
        int8 eqId = 1;
        EquipmentInfo const* einfo = sObjectMgr->GetEquipmentInfo(modelId, eqId);
        if (!einfo) { eqId = -1; einfo = sObjectMgr->GetEquipmentInfo(modelId, eqId); }
        if (einfo)
            for (uint32 i = 0; i < 3; ++i)
                creature->SetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID + i, einfo->ItemEntry[i]);
    }
        else if (weaponMode == 3)
    {
        for (uint32 i = 0; i < 3; ++i)
            creature->SetUInt32Value(UNIT_VIRTUAL_ITEM_SLOT_ID + i, customWeapons[i]);
    }
}

static float ResolveLocalGroundZ(Map* map, uint32 phase, float x, float y, float refZ, bool allowDeepFallback)
{
    if (!map)
        return refZ;
    float z = map->GetHeight(phase, x, y, refZ + 2.8f, true, 40.0f);
    if ((!std::isfinite(z) || z <= -50000.0f) && allowDeepFallback)
        z = map->GetHeight(phase, x, y, refZ + 5.0f, true, 300.0f);
    if ((!std::isfinite(z) || z <= -50000.0f) && allowDeepFallback)
        z = map->GetHeight(phase, x, y, 2000.0f, true, 4000.0f);
    if (!std::isfinite(z) || z <= -50000.0f)
        return -100000.0f;
    return z;
}

static bool HasOverheadObstruction(Map* map, uint32 phase, float x, float y, float z)
{
    if (!map)
        return false;
    // Detect stone bridges, archways, low roofs, or ledges overhanging the ground spot (e.g. Zul'Gurub bridges)
    float zAbove = map->GetHeight(phase, x, y, z + 18.0f, true, 20.0f);
    if (std::isfinite(zAbove) && zAbove > z + 2.2f)
        return true;
    // Also probe a vertical VMAP ray upward 6 yd (catches tree trunks, arch undersides & beams)
    if (!IsInLineOfSightSafe(map, phase, x, y, z + 1.2f, x, y, z + 6.5f))
        return true;
    return false;
}

// Scores an open spawn spot: rejects underwater, overhead bridges/arches, steep cliffs, and wall/pillar clipping
static int32 EvaluateOpenSpawnSpot(
    Map* map,
    uint32 phase,
    float x,
    float y,
    float refZ,
    bool isInstance,
    bool allowInCities,
    bool allowDeepFallback,
    float checkRadius,
    float maxDeltaZ,
    float& outZ)
{
    float z = ResolveLocalGroundZ(map, phase, x, y, refZ, allowDeepFallback);
    if (!std::isfinite(z) || z <= -50000.0f)
        return -1000;

    if (!allowDeepFallback && std::abs(z - refZ) > maxDeltaZ)
        return -500;

    if (IsUnderWaterSafe(map, phase, x, y, z))
        return -800;

    int32 score = 0;

    if (!isInstance)
    {
        if (!allowInCities)
        {
            uint32 candArea = GetAreaIdSafe(map, phase, x, y, z);
            if (candArea != 0u && IsProtectedCityOrSanctuaryArea(candArea))
                return -900;
        }
        if (HasOverheadObstruction(map, phase, x, y, z))
            return -600;
        score += IsOutdoorsSafe(map, phase, x, y, z) ? 20 : -30;
    }

    // 360-degree 8-ray VMAP & slope clearance test so large bosses/councils never spawn inside pillars/walls
    constexpr float STEP_ANG = 6.28318530f / 8.0f;
    int32 clearRays = 0;
    for (int i = 0; i < 8; ++i)
    {
        float a  = static_cast<float>(i) * STEP_ANG;
        float nx = x + checkRadius * std::cos(a);
        float ny = y + checkRadius * std::sin(a);
        float nz = ResolveLocalGroundZ(map, phase, nx, ny, z, false);
        if (!std::isfinite(nz) || nz <= -50000.0f)
            continue;
        if (std::abs(nz - z) > 2.2f)
            continue;
        if (IsUnderWaterSafe(map, phase, nx, ny, nz))
            continue;
        if (!IsInLineOfSightSafe(map, phase, x, y, z + 1.8f, nx, ny, nz + 1.8f))
            continue;
        if (!isInstance && !IsInLineOfSightSafe(map, phase, x, y, z + 3.8f, nx, ny, nz + 3.8f))
            continue;
        ++clearRays;
    }

    // Require at least half the circle to be open terrain (rejects tight alcoves, walls & tree interiors)
    if (clearRays < 4)
        return -400 + clearRays * 10;

    score += clearRays * 12; // max 96
    outZ = z;
    return score;
}

// Places a Council Partner or Escort cleanly around center without clipping into walls, pillars, cliffs, or bridges
static Position ComputeSafeFormationPos(
    Map* map,
    uint32 phase,
    Position const& center,
    float desiredRadius,
    float desiredAngle,
    bool isInstance,
    bool allowInCities)
{
    float tx = center.GetPositionX();
    float ty = center.GetPositionY();
    float tz = center.GetPositionZ();
    float orient = center.GetOrientation();

    if (!map || desiredRadius <= 0.2f)
        return center;

    static constexpr float scaleFactors[4] = { 1.0f, 0.72f, 0.48f, 0.25f };
    static constexpr float angleNudges[3]  = { 0.0f, 0.35f, -0.35f };

    for (float sf : scaleFactors)
    {
        float r = desiredRadius * sf;
        for (float dn : angleNudges)
        {
            if (sf < 0.99f && dn != 0.0f)
                continue;

            float ang = desiredAngle + dn;
            float bx = tx + r * std::cos(ang);
            float by = ty + r * std::sin(ang);
            float bz = ResolveLocalGroundZ(map, phase, bx, by, tz, false);
            if (!std::isfinite(bz) || bz <= -50000.0f)
                continue;
            if (std::abs(bz - tz) > 3.5f)
                continue;
            if (IsUnderWaterSafe(map, phase, bx, by, bz))
                continue;
            if (!isInstance && !allowInCities)
            {
                uint32 slotArea = GetAreaIdSafe(map, phase, bx, by, bz);
                if (slotArea != 0u && IsProtectedCityOrSanctuaryArea(slotArea))
                    continue;
            }
            if (!isInstance && HasOverheadObstruction(map, phase, bx, by, bz))
                continue;
            // Verify clear VMAP ray from formation center to slot at waist & chest height
            if (!IsInLineOfSightSafe(map, phase, tx, ty, tz + 1.8f, bx, by, bz + 1.8f))
                continue;
            if (!isInstance && !IsInLineOfSightSafe(map, phase, tx, ty, tz + 3.5f, bx, by, bz + 3.5f))
                continue;

            return Position(bx, by, bz, orient);
        }
    }

    return center;
}

static bool ComputeSafeGroundSpawnPos(Player* player, Map* map, bool isInstance, bool allowInCities, uint8 targetTier, uint32 scanRadius, bool isLargeEncounter, Position& outPos)
{
    uint32 phase = player->GetPhaseMask();
    uint32 playerZone = player->GetZoneId();
    float px = player->GetPositionX();
    float py = player->GetPositionY();
    float pz = player->GetPositionZ();
    float orient = player->GetOrientation();
    float clearRadius = isLargeEncounter ? 5.5f : 3.5f;

    if (!isInstance)
    {
        float maxSearch = (targetTier == 3)
            ? std::clamp(static_cast<float>(scanRadius), 110.0f, 160.0f)
            : 95.0f;

        std::list<Creature*> nearby;
        Acore::AnyUnitInObjectRangeCheck check(player, maxSearch);
        Acore::CreatureListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(player, nearby, check);
        Cell::VisitObjects(player, searcher, maxSearch);

        std::vector<Creature*> sameZoneLv80Near; // 32..110 yd, same zone, Lv 80+
        std::vector<Creature*> sameZoneLv80Far;  // 110..160 yd, same zone, Lv 80+
        std::vector<Creature*> sameZoneAnyNear;  // 32..95 yd, same zone, any hostile
        std::vector<Creature*> anyHostileNear;   // 32..120 yd, any zone fallback

        for (Creature* c : nearby)
        {
            if (!c || !c->IsAlive() || c->isDead())
                continue;
            CreatureTemplate const* cInfo = c->GetCreatureTemplate();
            if (!IsEligibleHostileTarget(c, cInfo, player))
                continue;
            if (!allowInCities && IsProtectedCityOrSanctuaryArea(c->GetAreaId(), c->GetZoneId()))
                continue;

            float d = player->GetExactDist2d(c);
            if (d < 32.0f)
                continue;

            bool sameZone = (c->GetZoneId() == playerZone);
            if (sameZone && c->GetLevel() >= 80)
            {
                if (d <= 110.0f) sameZoneLv80Near.push_back(c);
                else             sameZoneLv80Far.push_back(c);
            }
            if (sameZone && d <= 95.0f)
                sameZoneAnyNear.push_back(c);
            if (d <= 120.0f)
                anyHostileNear.push_back(c);
        }

        std::vector<Creature*> const* pool = nullptr;
        if (targetTier == 3)
        {
            if (!sameZoneLv80Near.empty())     pool = &sameZoneLv80Near;
            else if (!sameZoneLv80Far.empty()) pool = &sameZoneLv80Far;
            else if (!sameZoneAnyNear.empty()) pool = &sameZoneAnyNear;
            else if (!anyHostileNear.empty())  pool = &anyHostileNear;
        }
        else
        {
            if (!sameZoneAnyNear.empty())      pool = &sameZoneAnyNear;
            else if (!sameZoneLv80Near.empty()) pool = &sameZoneLv80Near;
            else if (!anyHostileNear.empty())  pool = &anyHostileNear;
        }

        if (pool && !pool->empty())
        {
            // Shuffle a subset of anchors so we pick a genuinely open, unclipped clearing!
            std::vector<Creature*> shuffled = *pool;
            for (size_t i = shuffled.size(); i > 1; --i)
            {
                size_t j = urand(0, static_cast<uint32>(i - 1));
                std::swap(shuffled[i - 1], shuffled[j]);
            }

            Position bestPos;
            int32 bestScore = -9999;
            size_t maxAnchors = std::min<size_t>(shuffled.size(), 14u);

            for (size_t aIdx = 0; aIdx < maxAnchors; ++aIdx)
            {
                Creature* anchor = shuffled[aIdx];
                float ax = anchor->GetPositionX();
                float ay = anchor->GetPositionY();
                float az = anchor->GetPositionZ();
                float ao = anchor->GetOrientation();

                // Candidate 0: Anchor's exact standing position (guaranteed walkable navmesh!)
                float candZ = az;
                int32 sc = EvaluateOpenSpawnSpot(map, phase, ax, ay, az, false, allowInCities, false, clearRadius, 2.5f, candZ);
                if (sc > bestScore)
                {
                    bestScore = sc;
                    bestPos = Position(ax, ay, candZ, ao);
                }
                if (bestScore >= 104)
                {
                    outPos = bestPos;
                    return true;
                }

                // Candidates 1..5: Radial offsets around anchor with LOS verification from anchor
                float baseAng = static_cast<float>(urand(0, 359)) * (3.14159265f / 180.0f);
                for (int k = 0; k < 5; ++k)
                {
                    float ang = baseAng + static_cast<float>(k) * (6.28318530f / 5.0f);
                    float off = static_cast<float>(urand(4, 9));
                    float tx = ax + off * std::cos(ang);
                    float ty = ay + off * std::sin(ang);
                    float tz = az;
                    int32 offSc = EvaluateOpenSpawnSpot(map, phase, tx, ty, az, false, allowInCities, false, clearRadius, 3.0f, tz);
                    if (offSc > bestScore && IsInLineOfSightSafe(map, phase, ax, ay, az + 1.8f, tx, ty, tz + 1.8f))
                    {
                        bestScore = offSc;
                        bestPos = Position(tx, ty, tz, ao);
                    }
                    if (bestScore >= 104)
                    {
                        outPos = bestPos;
                        return true;
                    }
                }
            }

            if (bestScore > -500)
            {
                outPos = bestPos;
                return true;
            }
        }
    }

    // Player-relative fallback: test 12 fan angles & distances to avoid cliffs, walls, pillars, bridges & towns
    float baseDist = isInstance ? 16.0f : ((targetTier == 3) ? static_cast<float>(urand(50, 75)) : static_cast<float>(urand(38, 58)));
    static constexpr float fanOffsets[12] = { 0.0f, 0.30f, -0.30f, 0.65f, -0.65f, 1.05f, -1.05f, 1.57f, -1.57f, 2.20f, -2.20f, 3.14f };

    Position bestFallback;
    int32 bestFallbackScore = -9999;
    bool playerFlying = player->IsFlying();

    for (float dAng : fanOffsets)
    {
        float ang = orient + dAng;
        float tx = px + baseDist * std::cos(ang);
        float ty = py + baseDist * std::sin(ang);
        float tz = pz;
        int32 sc = EvaluateOpenSpawnSpot(map, phase, tx, ty, pz, isInstance, allowInCities, playerFlying, clearRadius, 6.0f, tz);
        if (sc > bestFallbackScore)
        {
            bestFallbackScore = sc;
            bestFallback = Position(tx, ty, tz, orient + 3.14159265f);
        }
        if (bestFallbackScore >= 104)
        {
            outPos = bestFallback;
            return true;
        }
    }

    if (bestFallbackScore > -600)
    {
        outPos = bestFallback;
        return true;
    }

    float tx = px + baseDist * std::cos(orient);
    float ty = py + baseDist * std::sin(orient);
    float tz = ResolveLocalGroundZ(map, phase, tx, ty, pz, true);
    if (!std::isfinite(tz) || tz <= -50000.0f)
        tz = pz;
    if (!isInstance && !allowInCities)
    {
        uint32 fbArea = GetAreaIdSafe(map, phase, tx, ty, tz);
        if (fbArea != 0u && IsProtectedCityOrSanctuaryArea(fbArea))
            return false;
    }
    outPos = Position(tx, ty, tz, orient + 3.14159265f);
    return true;
}

static void ApplyBossCCImmunity(Creature* boss)
{
    if (!boss)
        return;

    static constexpr Mechanics ccMechanics[] =
    {
        MECHANIC_CHARM,
        MECHANIC_DISORIENTED,
        MECHANIC_DISARM,
        MECHANIC_DISTRACT,
        MECHANIC_FEAR,
        MECHANIC_GRIP,
        MECHANIC_ROOT,
        MECHANIC_SLEEP,
        MECHANIC_SNARE,
        MECHANIC_STUN,
        MECHANIC_FREEZE,
        MECHANIC_KNOCKOUT,
        MECHANIC_SILENCE,
        MECHANIC_POLYMORPH,
        MECHANIC_BANISH,
        MECHANIC_HORROR,
        MECHANIC_SAPPED,
        MECHANIC_SHACKLE,
        MECHANIC_TURN,
        MECHANIC_DAZE,
        MECHANIC_INTERRUPT
    };

    for (Mechanics m : ccMechanics)
        boss->ApplySpellImmune(0, IMMUNITY_MECHANIC, m, true);

    boss->ApplySpellImmune(0, IMMUNITY_EFFECT, SPELL_EFFECT_KNOCK_BACK, true);
    boss->ApplySpellImmune(0, IMMUNITY_EFFECT, SPELL_EFFECT_STEAL_BENEFICIAL_BUFF, true);

    bool dispelImmune = false;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        dispelImmune = ObjConfig::BountyBossDispelImmune;
    }
    if (dispelImmune)
        boss->ApplySpellImmune(0, IMMUNITY_EFFECT, SPELL_EFFECT_DISPEL, true);
}

static bool TryStartBountyForPlayer(Player* player, bool notifyIfNone, uint8 requestedTier, std::string const& requestedPreset)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return false;

    Map* map = player->FindMap();
    if (!map)
        return false;

    bool isDun = false, isRaid = false, isBG = false;
    GetMapEnv(map, isDun, isRaid, isBG);
    if (isBG)
        return false;

    uint32 mapId = map->GetId();
    uint32 zoneId = player->GetZoneId();

    bool modOn = false, bountyOn = false, allowDun = false, allowRaid = false, allowCities = false, afxOn = true, defaultNeutral = true, escortsOn = true, worldAnnT3 = true;
    uint32 spawnMode = 1, scanRadius = 250, fallbackAuraId = 46231, afxCount = 1;
    uint8 afxPool = ObjConfig::BAFX_ALL_MASK;
    uint32 tierDur[4]    = { 0, 480, 600, 900 };
    uint32 tierRank[4]   = { 0, 1, 2, 3 };
    uint32 tierEscRnk[4] = { 0, 0, 1, 1 };
    float  tierHpMod[4]  = { 1.0f, 1.5f, 2.5f, 4.0f };
    float  tierDmgMod[4] = { 1.0f, 1.15f, 1.35f, 1.65f };

    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn          = ObjConfig::Enable;
        bountyOn       = ObjConfig::BountyEnable && (ObjConfig::ExcludedMaps.count(mapId) == 0);
        allowDun       = ObjConfig::BountyAllowInDungeons;
        allowRaid      = ObjConfig::BountyAllowInRaids;
        allowCities    = ObjConfig::BountyAllowInCities;
        spawnMode      = ObjConfig::BountySpawnMode;
        defaultNeutral = ObjConfig::BountyNeutralUntilAttacked;
        escortsOn      = ObjConfig::BountyEscortsEnable;
        worldAnnT3     = ObjConfig::BountyWorldAnnounceT3;
        scanRadius     = ObjConfig::BountyScanRadius;
        fallbackAuraId = ObjConfig::BountyAuraSpellId;
        afxOn          = ObjConfig::BountyAffixesEnable;
        afxCount       = ObjConfig::BountyAffixesCount;
        afxPool        = ObjConfig::BountyAffixesPoolMask;
        for (int i = 1; i <= 3; ++i)
        {
            tierDur[i]    = ObjConfig::TierDurationSec[i];
            tierRank[i]   = ObjConfig::TierRank[i];
            tierEscRnk[i] = ObjConfig::TierEscortRank[i];
            tierHpMod[i]  = ObjConfig::TierHealthMod[i];
            tierDmgMod[i] = ObjConfig::TierDamageMod[i];
        }
    }

    if (!modOn || !bountyOn)
        return false;

    if (isDun && !allowDun)
    {
        if (notifyIfNone && player->GetSession())
            ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r Dungeon Bounties are disabled (enable 'In Dun' in /gsobj config or '.gsobj set indungeons on').");
        return false;
    }
    if (isRaid && !allowRaid)
    {
        if (notifyIfNone && player->GetSession())
            ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r Raid Bounties are disabled (enable 'In Raid' in /gsobj config or '.gsobj set inraids on').");
        return false;
    }

    if (!isDun && !isRaid && !allowCities && IsPlayerInProtectedCityOrSanctuary(player))
    {
        if (notifyIfNone && player->GetSession())
            ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r Cannot spawn bounties inside cities, towns, or sanctuaries (use '.gsobj set incities on' to override).");
        return false;
    }

    ClearPlayerBounty(player, false);

    // -------------------------------------------------------------------------
    // MODE 1 (DEFAULT): TempSummon Nemesis Carrier + Multi-Boss Councils (2-10) + Escorts
    // Strictly NO silent fallback to Mode 0 (reports clear diagnostic error on failure)
    // -------------------------------------------------------------------------
    if (spawnMode == 1)
    {
        ObjConfig::BountyPresetDef preset;
        if (!SelectBountyPreset(mapId, zoneId, requestedTier, requestedPreset, preset))
        {
            if (notifyIfNone && player->GetSession())
                ChatHandler(player->GetSession()).PSendSysMessage("|cffff5555[Objectives]|r No matching .ini bounty preset found (run '.gsobj reload' or '.gsobj export').");
            LOG_ERROR("module", "[GlobalScalingObjectives] TempSummon failed: no matching preset (map={}, zone={}, reqTier={}, reqName='{}').",
                mapId, zoneId, static_cast<uint32>(requestedTier), requestedPreset);
            SendAddonObjectivesSync(player);
            return false;
        }

         // Resolve optional Council Partners (up to 9 partners = 10 linked bosses max)
        std::vector<ObjConfig::BountyPresetDef> councilDefs;
        councilDefs.push_back(preset);
        {
            std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
            for (std::string const& pid : preset.PartnerIds)
            {
                if (councilDefs.size() >= 10u)
                    break;
                auto itP = ObjConfig::PresetsById.find(ToLowerCopy(TrimCopy(pid)));
                if (itP != ObjConfig::PresetsById.end())
                    councilDefs.push_back(itP->second);
            }
        }
        for (auto const& ip : preset.InlinePartners)
        {
            if (councilDefs.size() >= 10u)
                break;
            ObjConfig::BountyPresetDef pDef;
            pDef.Id              = preset.Id + "_Partner";
            pDef.Tier            = preset.Tier;
            pDef.Name            = ip.Name;
            pDef.Title           = ip.Title;
            pDef.ModelId         = ip.ModelId;
            pDef.IsCreatureEntry = ip.IsCreatureEntry;
            pDef.Scale           = ip.Scale;
            pDef.WeaponMode      = (ip.WeaponMode > 0) ? ip.WeaponMode : (ip.IsCreatureEntry ? 2 : 0);
            pDef.CreatureType    = preset.CreatureType;
            pDef.NeutralOverride = preset.NeutralOverride;
            pDef.AuraSpellId     = (ip.AuraSpellId > 0) ? ip.AuraSpellId : preset.AuraSpellId;
            pDef.Spells          = preset.Spells;
            councilDefs.push_back(std::move(pDef));
        }

        uint8 targetTier = std::clamp<uint8>(preset.Tier, 1, 3);
        uint32 totalBosses = static_cast<uint32>(councilDefs.size());
        bool isCouncil = (totalBosses > 1u);
        bool sharedHp  = isCouncil && preset.SharedHealth;

        // Multi-boss balancing:
        // - SharedHealth = 1: +15% per extra partner to offset cleave/multi-DoT scaling
        // - Independent HP  : softened per boss (1 / sqrt(N)) so 2-10 boss councils stay fair
        float councilHpMult = 1.0f;
        if (isCouncil)
        {
            councilHpMult = sharedHp
                ? (1.0f + 0.15f * static_cast<float>(totalBosses - 1u))
                : (1.0f / std::sqrt(static_cast<float>(totalBosses)));
        }

        uint8 refLevel = static_cast<uint8>(std::clamp<uint32>(player->GetLevel(), 1u, 80u));
        bool isLargeEncounter = isCouncil || (!preset.Escorts.empty());
        Position spawnPos;
        if (!ComputeSafeGroundSpawnPos(player, map, (isDun || isRaid), allowCities, targetTier, scanRadius, isLargeEncounter, spawnPos))
        {
            if (notifyIfNone && player->GetSession())
                ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r No valid open wilderness spot found outside nearby cities, towns, or sanctuaries.");
            SendAddonObjectivesSync(player);
            return false;
        }
        float tx = spawnPos.GetPositionX();
        float ty = spawnPos.GetPositionY();
        float tz = spawnPos.GetPositionZ();
        uint8 assignedAffixes = 0u;
        if (afxOn && afxCount > 0)
        {
            uint8 preferredPool = (preset.AffixMask != 0) ? static_cast<uint8>(preset.AffixMask & afxPool) : 0u;
            if (preferredPool != 0)
            {
                assignedAffixes = RollBountyAffixes(preferredPool, afxCount);
                uint32 rolled = CountBountyAffixBits(assignedAffixes);
                if (rolled < afxCount)
                {
                    uint8 remPool = static_cast<uint8>(afxPool & static_cast<uint8>(~assignedAffixes));
                    if (remPool != 0)
                        assignedAffixes |= RollBountyAffixes(remPool, afxCount - rolled);
                }
            }
            else
            {
                assignedAffixes = RollBountyAffixes(afxPool, afxCount);
            }
        }

        bool useNeutral = (preset.NeutralOverride >= 0) ? (preset.NeutralOverride != 0) : defaultNeutral;
        if (isDun || isRaid)
            useNeutral = true;

        uint64 nowMs = GetSteadyNowMs();
        uint32 durSec = tierDur[targetTier];
        uint64 expireMs = (durSec > 0) ? (nowMs + static_cast<uint64>(durSec) * 1000ULL) : 0ULL;

        struct SpawnedBossEntry
        {
            TempSummon* UnitPtr = nullptr;
            uint32 CarrierEntry = 0;
            uint32 OrigDisplay  = 0;
            std::vector<uint32> Auras;
            ObjConfig::BountyPresetDef Def;
        };

        std::vector<SpawnedBossEntry> spawnedBosses;
        constexpr float TWO_PI = 6.28318530f;

        float councilDmgMult = isCouncil ? std::max(0.40f, 1.0f / std::pow(static_cast<float>(totalBosses), 0.35f)) : 1.0f;

        for (uint32 bIdx = 0; bIdx < totalBosses; ++bIdx)
        {
            ObjConfig::BountyPresetDef const& def = councilDefs[bIdx];
            uint8 bossRank  = (def.RankOverride >= 0) ? static_cast<uint8>(def.RankOverride) : static_cast<uint8>(tierRank[targetTier]);
            float bossHpMod = std::max(0.15f, tierHpMod[targetTier] * def.HealthMultOverride * councilHpMult);
            float bossDmgMod = std::max(0.25f, tierDmgMod[targetTier] * councilDmgMult);

            bool bossNeutral = (def.NeutralOverride >= 0) ? (def.NeutralOverride != 0) : useNeutral;
            if (isDun || isRaid)
                bossNeutral = true;

            uint32 cEntry = LeaseCarrierEntry(std::min<uint8>(bossRank, 3u));
            if (cEntry == 0)
            {
                if (bIdx == 0)
                {
                    if (notifyIfNone && player->GetSession())
                        ChatHandler(player->GetSession()).PSendSysMessage("|cffff5555[Objectives]|r TempSummon carrier pool exhausted (no unused RAM template available).");

                    bool logExhausted = false;
                    {
                        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                        logExhausted = ObjConfig::Enable && ObjConfig::BountyEnable && ObjConfig::BountyLogPoolExhausted;
                    }
                    if (logExhausted)
                        LOG_ERROR("module", "[GlobalScalingObjectives] TempSummon failed: CarrierPool exhausted for T{}.", static_cast<uint32>(targetTier));

                    SendAddonObjectivesSync(player);
                    return false;
                }
                break;
            }

            PatchCarrierTemplateInRAM(cEntry, def.Name, def.Title, def.CreatureType, bossRank, refLevel, false, bossNeutral, bossHpMod, bossDmgMod);

            Position bPos = spawnPos;
            if (isCouncil)
            {
                float cRad = (totalBosses == 2u) ? 4.5f : ((totalBosses <= 5u) ? 6.5f : 9.0f);
                float cAng = spawnPos.GetOrientation() + (TWO_PI / static_cast<float>(totalBosses)) * static_cast<float>(bIdx);
                bPos = ComputeSafeFormationPos(map, player->GetPhaseMask(), spawnPos, cRad, cAng, (isDun || isRaid), allowCities);
            }

            TempSummon* boss = map->SummonCreature(cEntry, bPos, nullptr, 0);
            if (!boss)
            {
                RestoreAndReleaseCarrierEntry(cEntry);
                if (bIdx == 0)
                {
                    if (notifyIfNone && player->GetSession())
                        ChatHandler(player->GetSession()).PSendSysMessage("|cffff5555[Objectives]|r Failed to summon bounty '{}' (carrier {}).", def.Name, cEntry);
                    LOG_ERROR("module", "[GlobalScalingObjectives] map->SummonCreature failed for preset '{}' (carrier {}).", def.Id, cEntry);
                    SendAddonObjectivesSync(player);
                    return false;
                }
                continue;
            }

            TrackSummonedCarrierGuid(boss->GetGUID().GetRawValue(), cEntry);
            boss->SetTempSummonType(TEMPSUMMON_MANUAL_DESPAWN);
            boss->SetHomePosition(bPos);
            boss->AIM_Initialize(new BountyBlankAI(boss));

            SetUnitFactionSafe(boss, bossNeutral ? 7u : 14u);
            boss->SetReactState(bossNeutral ? REACT_DEFENSIVE : REACT_AGGRESSIVE);
            boss->SetUInt32Value(UNIT_FIELD_FLAGS, (boss->GetUInt32Value(UNIT_FIELD_FLAGS) & ~0x02060186u) | 0x00000200u); // UNIT_FLAG_IMMUNE_TO_NPC
            boss->SetUInt32Value(UNIT_FIELD_FLAGS_2, (boss->GetUInt32Value(UNIT_FIELD_FLAGS_2) & ~(0x00000001u | 0x00000040u)) | 0x00000800u);
            boss->CombatStop(true);
            boss->RemoveAllAuras();

            if (bossRank >= 3u)
                ApplyBossCCImmunity(boss);

            uint32 origDisp = 0;
            ApplyModelAndWeapons(boss, def.ModelId, def.IsCreatureEntry, def.Scale, def.WeaponMode, def.CustomWeapons, origDisp);
            boss->SetName(def.Name);
            BroadcastCarrierQueryToNearby(boss);

            uint8 bossAuraLvl = boss->GetLevel();
            uint32 stormChargesCfg = 9u;
            {
                std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                stormChargesCfg = ObjConfig::AffixStormcallerCharges;
            }

            std::vector<uint32> aurasToCast;
            if (def.AuraSpellId > 0)
                aurasToCast.push_back(ResolveLevelScaledSpellId(def.AuraSpellId, bossAuraLvl));
            if (bIdx == 0)
            {
                for (uint8 i = 0; i < 8; ++i)
                {
                    uint8 bit = static_cast<uint8>(1u << i);
                    if ((assignedAffixes & bit) != 0)
                    {
                        uint32 sp = GetBountyAffixAuraSpell(bit, bossAuraLvl);
                        if (sp > 0 && std::find(aurasToCast.begin(), aurasToCast.end(), sp) == aurasToCast.end())
                            aurasToCast.push_back(sp);
                    }
                }
            }
            if (aurasToCast.empty() && fallbackAuraId > 0)
                aurasToCast.push_back(ResolveLevelScaledSpellId(fallbackAuraId, bossAuraLvl));

            uint32 expectedStormSpell = GetLightningShieldSpellForLevel(bossAuraLvl);
            for (uint32 auraId : aurasToCast)
            {
                if (auraId > 0 && !boss->HasAura(auraId))
                {
                    boss->CastSpell(boss, auraId, true);
                    if (auraId == expectedStormSpell)
                    {
                        if (Aura* lsAura = boss->GetAura(auraId))
                            lsAura->SetCharges(static_cast<uint8>(std::clamp<uint32>(stormChargesCfg, 1u, 20u)));
                    }
                }
            }

            spawnedBosses.push_back({ boss, cEntry, origDisp, std::move(aurasToCast), def });
        }

        TempSummon* leadBoss = spawnedBosses.front().UnitPtr;
        uint32 leadCarrier = spawnedBosses.front().CarrierEntry;
        bool spawnedCouncil = (spawnedBosses.size() > 1u);
        if (!spawnedCouncil)
            sharedHp = false;

        // Spawn themed Escorts in a clean wide single/double ring formation outside the boss(es)
        std::vector<ObjectGuid> escortGuids;
        std::vector<uint32> escortCarriers;
        if (escortsOn && !preset.Escorts.empty())
        {
            uint32 totalEscorts = 0;
            for (auto const& ed : preset.Escorts)
                totalEscorts += ed.Count;

            float baseRadius = (targetTier == 3) ? 9.0f : ((targetTier == 2) ? 7.5f : 6.5f);
            if (spawnedCouncil)
                baseRadius += (totalBosses > 5u) ? 6.5f : 4.0f;

            struct EscortRingSlot { float Radius; float Angle; };
            std::vector<EscortRingSlot> ringSlots;
            ringSlots.reserve(totalEscorts);
            uint32 remEsc = totalEscorts;
            uint32 ringIdx = 0;
            while (remEsc > 0)
            {
                uint32 ringCap = 6u + ringIdx * 6u; // 6, 12, 18, 24, 30...
                uint32 ringCnt = std::min<uint32>(ringCap, remEsc);
                float r = baseRadius + static_cast<float>(ringIdx) * 4.5f;
                float step = TWO_PI / static_cast<float>(std::max<uint32>(1u, ringCnt));
                float phaseOff = (ringIdx % 2u == 1u) ? (step * 0.5f) : 0.0f;
                for (uint32 j = 0; j < ringCnt; ++j)
                    ringSlots.push_back({ r, spawnPos.GetOrientation() + static_cast<float>(j) * step + phaseOff + 0.35f });
                remEsc -= ringCnt;
                ++ringIdx;
            }

            uint32 idxGlobal = 0;
            for (auto const& ed : preset.Escorts)
            {
                uint32 escCarrier = LeaseCarrierEntry(0);
                if (escCarrier == 0)
                    continue;

                uint8 escRank = (preset.EscortRankOverride >= 0) ? static_cast<uint8>(preset.EscortRankOverride) : static_cast<uint8>(tierEscRnk[targetTier]);
                float escHpBase = (escRank >= 3u) ? 2.5f : ((escRank == 2u) ? 1.75f : ((escRank == 1u) ? 1.25f : 1.0f));
                float escHpMod  = std::clamp(escHpBase * preset.EscortHealthMultOverride, 0.10f, 25.0f);
                float escDmgMod = std::clamp(preset.EscortDamageMultOverride, 0.10f, 5.0f);
                PatchCarrierTemplateInRAM(escCarrier, ed.Name.empty() ? "Bounty Guard" : ed.Name, ed.Title, preset.CreatureType, escRank, refLevel, true, useNeutral, escHpMod, escDmgMod);

                uint32 spawnedForCarrier = 0;
                for (uint32 k = 0; k < ed.Count; ++k)
                {
                    float radius = (idxGlobal < ringSlots.size()) ? ringSlots[idxGlobal].Radius : baseRadius;
                    float eAng   = (idxGlobal < ringSlots.size()) ? ringSlots[idxGlobal].Angle  : spawnPos.GetOrientation();
                    ++idxGlobal;

                    Position escPos = ComputeSafeFormationPos(map, player->GetPhaseMask(), spawnPos, radius, eAng, (isDun || isRaid), allowCities);
                    if (TempSummon* esc = map->SummonCreature(escCarrier, escPos, nullptr, 0))
                    {
                        ++spawnedForCarrier;
                        TrackSummonedCarrierGuid(esc->GetGUID().GetRawValue(), escCarrier);
                        esc->SetTempSummonType(TEMPSUMMON_MANUAL_DESPAWN);
                        esc->SetHomePosition(escPos);
                        esc->AIM_Initialize(new BountyBlankAI(esc));
                        SetUnitFactionSafe(esc, useNeutral ? 7u : 14u);
                        esc->SetReactState(useNeutral ? REACT_DEFENSIVE : REACT_AGGRESSIVE);
                        esc->SetUInt32Value(UNIT_FIELD_FLAGS, (esc->GetUInt32Value(UNIT_FIELD_FLAGS) & ~0x02060186u) | 0x00000200u); // UNIT_FLAG_IMMUNE_TO_NPC
                        esc->SetUInt32Value(UNIT_FIELD_FLAGS_2, (esc->GetUInt32Value(UNIT_FIELD_FLAGS_2) & ~(0x00000001u | 0x00000040u)) | 0x00000800u);
                        esc->CombatStop(true);
                        esc->RemoveAllAuras();
                        uint32 zeroW[3] = { 0, 0, 0 };
                        uint32 dummyDisp = 0;
                        ApplyModelAndWeapons(esc, ed.ModelId, ed.IsCreatureEntry, ed.Scale, ed.IsCreatureEntry ? 2 : 0, zeroW, dummyDisp);
                        if (!ed.Name.empty())
                            esc->SetName(ed.Name);
                        BroadcastCarrierQueryToNearby(esc);
                        escortGuids.push_back(esc->GetGUID());
                    }
                }

                if (spawnedForCarrier > 0)
                    escortCarriers.push_back(escCarrier);
                else
                    RestoreAndReleaseCarrierEntry(escCarrier);
            }
        }

        uint64 councilGroupId = 0;
        std::vector<ObjectGuid> allBossGuids;
        allBossGuids.reserve(spawnedBosses.size());
        for (auto const& sb : spawnedBosses)
            allBossGuids.push_back(sb.UnitPtr->GetGUID());

        {
            std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
            if (spawnedCouncil)
            {
                councilGroupId = ObjConfig::NextCouncilGroupId++;
                ObjConfig::CouncilGroupState grp;
                grp.GroupId      = councilGroupId;
                grp.SharedHealth = sharedHp;
                grp.Rewarded     = false;
                grp.Tier         = targetTier;
                grp.AffixMask    = assignedAffixes;
                grp.PresetId     = preset.Id;
                grp.DisplayName  = preset.Name;
                grp.BossGuids    = allBossGuids;
                grp.EscortGuids  = escortGuids;
                grp.DonorLoot    = preset.DonorLoot;
                grp.BonusItems   = preset.BonusItems;
                ObjConfig::CouncilGroups[councilGroupId] = std::move(grp);
            }

            for (size_t i = 0; i < spawnedBosses.size(); ++i)
            {
                auto const& sb = spawnedBosses[i];
                uint64 bRaw = sb.UnitPtr->GetGUID().GetRawValue();

                ObjConfig::ActiveBountyCreatureData data;
                data.RefCount             = 1;
                data.IsSummonedCarrier    = true;
                data.CarrierEntry         = sb.CarrierEntry;
                data.Tier                 = targetTier;
                data.AffixMask            = (i == 0) ? assignedAffixes : 0u;
                data.StormShieldApplied   = (i == 0) && ((assignedAffixes & ObjConfig::BAFX_STORMCALLER) != 0);
                data.ExpireMs             = expireMs;
                data.OriginalDisplayId    = sb.OrigDisplay;
                data.PresetId             = sb.Def.Id;
                data.AggroSound           = sb.Def.AggroSound;
                data.CameraShake          = sb.Def.CameraShake;
                data.WeatherType          = sb.Def.WeatherType;
                data.WeatherGrade         = sb.Def.WeatherGrade;
                data.Phase50Model         = sb.Def.Phase50Model;
                data.YellAggro            = sb.Def.YellAggro;
                data.YellPhase50          = sb.Def.YellPhase50;
                data.YellDeath            = sb.Def.YellDeath;
                data.YellFlee             = sb.Def.YellFlee;
                data.AppliedAuras         = sb.Auras;
                data.Spells               = sb.Def.Spells;
                data.DonorLoot            = (i == 0) ? preset.DonorLoot : sb.Def.DonorLoot;
                data.BonusItems           = (i == 0) ? preset.BonusItems : sb.Def.BonusItems;
                data.CouncilGroupId       = councilGroupId;
                data.CouncilSize          = static_cast<uint8>(spawnedBosses.size());
                data.CouncilSlotIndex     = static_cast<uint8>(i);
                data.EscortGuids          = (i == 0) ? escortGuids : std::vector<ObjectGuid>{};
                data.EscortCarrierEntries = (i == 0) ? escortCarriers : std::vector<uint32>{};

                ObjConfig::ActiveBounties[bRaw] = std::move(data);
                if (councilGroupId != 0)
                    ObjConfig::CreatureToCouncilId[bRaw] = councilGroupId;
            }

            for (ObjectGuid const& eg : escortGuids)
                ObjConfig::EscortToBossGuid[eg.GetRawValue()] = leadBoss->GetGUID();

            ObjConfig::BountyState b;
            b.Active            = true;
            b.IsSummonedCarrier = true;
            b.Tier              = targetTier;
            b.MapId             = mapId;
            b.ZoneId            = zoneId;
            b.TargetGuid        = leadBoss->GetGUID();
            b.TargetEntry       = leadCarrier;
            b.AffixMask         = assignedAffixes;
            b.PresetId          = preset.Id;
            b.TargetName        = preset.Name;
            b.TargetTitle       = preset.Title;
            b.ExpireMs          = expireMs;
            b.LastDist          = static_cast<uint32>(player->GetExactDist2d(leadBoss));
            b.LastDir           = ComputeCompassDir(player->GetPositionX(), player->GetPositionY(), leadBoss->GetPositionX(), leadBoss->GetPositionY());
            b.LastBearingDeg    = ComputeBearingDeg(player->GetPositionX(), player->GetPositionY(), leadBoss->GetPositionX(), leadBoss->GetPositionY());
            b.LastInCombat      = leadBoss->IsInCombat();
            b.LastHpPct         = 100;
            b.LastRemSec        = durSec;
            b.CouncilGroupId    = councilGroupId;
            b.CouncilAlive      = static_cast<uint8>(allBossGuids.size());
            b.CouncilTotal      = static_cast<uint8>(allBossGuids.size());
            b.CouncilShared     = sharedHp;
            b.PartnerGuids      = allBossGuids;
            ObjConfig::PlayerStates[player->GetGUID().GetRawValue()].Bounty = std::move(b);
        }

        for (size_t i = 0; i < spawnedBosses.size(); ++i)
        {
            auto const& sb = spawnedBosses[i];
            bool needEvt = !sb.Def.Spells.empty() || sb.Def.Phase50Model > 0 || !sb.Def.YellPhase50.empty() || sb.Def.WeatherType > 0 || sb.Def.CameraShake > 0 || targetTier >= 3u || (i == 0 && assignedAffixes != 0);
            if (needEvt)
            {
                std::vector<BountySpellTimer> initTimers(sb.Def.Spells.size());
                sb.UnitPtr->m_Events.AddEvent(
                    new BountyCombatEvent(sb.UnitPtr, sb.UnitPtr->GetGUID().GetRawValue(), std::move(initTimers)),
                    sb.UnitPtr->m_Events.CalculateTime(1000));
            }
        }

        if (!preset.YellSpawn.empty())
            leadBoss->Yell(preset.YellSpawn, LANG_UNIVERSAL);

        TriggerBossCameraShakeForNearby(leadBoss, map, preset.CameraShake, targetTier, 1u, 0.75f);

        std::string afxStr = FormatBountyAffixNames(assignedAffixes);
        std::string councilMsg;
        if (spawnedCouncil)
        {
            councilMsg = " (" + std::to_string(spawnedBosses.size()) + " bosses" + (sharedHp ? ", Shared HP" : "") + ")";
        }

        if (IsChatAnnounceEnabled() && player->GetSession())
        {
            ChatHandler(player->GetSession()).PSendSysMessage(
                "|cff33ccff[Objectives]|r [T{} {} | TempSummon #{}] |cffffaa33{}|r{}{} appeared {} yd {}{}!",
                static_cast<uint32>(targetTier), GetTierLabel(targetTier), leadCarrier, preset.Name,
                councilMsg,
                afxStr.empty() ? "" : (" [" + afxStr + "]"),
                static_cast<uint32>(player->GetExactDist2d(leadBoss)),
                ComputeCompassDir(player->GetPositionX(), player->GetPositionY(), leadBoss->GetPositionX(), leadBoss->GetPositionY()),
                useNeutral ? " (Neutral until attacked)" : "");
        }

        if (targetTier == 3 && worldAnnT3 && !isDun && !isRaid)
        {
            std::string worldMsg = "|cffff6633[World Bounty - Nemesis]|r " + preset.Name + councilMsg +
                (preset.Title.empty() ? "" : (" <" + preset.Title + ">")) +
                " has appeared near " + player->GetName() + "!";
            sWorldSessionMgr->SendServerMessage(SERVER_MSG_STRING, worldMsg);
        }

        SendAddonObjectivesSync(player);
        return true;
    }

    // -------------------------------------------------------------------------
    // MODE 0 (OR FALLBACK): Promote Existing Hostile Mob (Strict Per-GUID)
    // -------------------------------------------------------------------------
    if (isDun || isRaid)
        return false;

    std::list<Creature*> candidates;
    Acore::AnyUnitInObjectRangeCheck check(player, static_cast<float>(scanRadius));
    Acore::CreatureListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(player, candidates, check);
    Cell::VisitObjects(player, searcher, static_cast<float>(scanRadius));

    std::vector<Creature*> tierRare, tierElite, tierNormal;
    for (Creature* c : candidates)
    {
        if (!c || !c->IsAlive() || c->isDead()) continue;
        CreatureTemplate const* cInfo = c->GetCreatureTemplate();
        if (!IsEligibleHostileTarget(c, cInfo, player)) continue;
        if (cInfo->rank == 2 || cInfo->rank == 4 || cInfo->rank == 3) tierRare.push_back(c);
        else if (cInfo->rank == 1) tierElite.push_back(c);
        else tierNormal.push_back(c);
    }

    Creature* chosen = nullptr;
    if (!tierRare.empty())       chosen = tierRare[urand(0, static_cast<uint32>(tierRare.size() - 1))];
    else if (!tierElite.empty()) chosen = tierElite[urand(0, static_cast<uint32>(tierElite.size() - 1))];
    else if (!tierNormal.empty()) chosen = tierNormal[urand(0, static_cast<uint32>(tierNormal.size() - 1))];

    if (!chosen)
    {
        if (notifyIfNone && player->GetSession())
            ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r No hostile bounty targets found within {} yd.", scanRadius);
        SendAddonObjectivesSync(player);
        return false;
    }

    uint8 targetTier = (requestedTier >= 1 && requestedTier <= 3) ? requestedTier : 1;
    uint32 durSec = tierDur[targetTier];
    uint64 expireMs = (durSec > 0) ? (GetSteadyNowMs() + static_cast<uint64>(durSec) * 1000ULL) : 0ULL;
    uint8 assignedAffixes = (afxOn && afxCount > 0) ? RollBountyAffixes(afxPool, afxCount) : 0u;
    std::vector<uint32> aurasToCast;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto& activeEntry = ObjConfig::ActiveBounties[chosen->GetGUID().GetRawValue()];
        if (activeEntry.RefCount == 0)
        {
            activeEntry.RefCount = 1;
            activeEntry.IsSummonedCarrier = false;
            activeEntry.Tier = targetTier;
            activeEntry.AffixMask = assignedAffixes;
            activeEntry.ExpireMs = expireMs;
            uint8 chosenLvl = chosen->GetLevel();
            activeEntry.StormShieldApplied = ((assignedAffixes & ObjConfig::BAFX_STORMCALLER) != 0);
            if (assignedAffixes != 0)
            {
                for (uint8 i = 0; i < 8; ++i)
                {
                    uint8 bit = static_cast<uint8>(1u << i);
                    if ((assignedAffixes & bit) != 0)
                    {
                        uint32 sp = GetBountyAffixAuraSpell(bit, chosenLvl);
                        if (sp > 0) { activeEntry.AppliedAuras.push_back(sp); aurasToCast.push_back(sp); }
                    }
                }
            }
            else if (fallbackAuraId > 0)
            {
                uint32 sp = ResolveLevelScaledSpellId(fallbackAuraId, chosenLvl);
                activeEntry.AppliedAuras.push_back(sp);
                aurasToCast.push_back(sp);
            }
        }
        else
        {
            ++activeEntry.RefCount;
            assignedAffixes = activeEntry.AffixMask;
        }
    }

    uint32 stormChargesMode0 = 9u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        stormChargesMode0 = ObjConfig::AffixStormcallerCharges;
    }
    uint32 expectedStormMode0 = GetLightningShieldSpellForLevel(chosen->GetLevel());
    for (uint32 auraId : aurasToCast)
    {
        if (auraId > 0 && !chosen->HasAura(auraId))
        {
            chosen->CastSpell(chosen, auraId, true);
            if ((assignedAffixes & ObjConfig::BAFX_STORMCALLER) != 0 && auraId == expectedStormMode0)
                if (Aura* lsAura = chosen->GetAura(auraId))
                    lsAura->SetCharges(static_cast<uint8>(std::clamp<uint32>(stormChargesMode0, 1u, 20u)));
        }
    }

    if (assignedAffixes != 0)
    {
        std::vector<BountySpellTimer> emptyTimers;
        chosen->m_Events.AddEvent(new BountyCombatEvent(chosen, chosen->GetGUID().GetRawValue(), std::move(emptyTimers)), chosen->m_Events.CalculateTime(1000));
    }

    ObjConfig::BountyState b;
    b.Active      = true;
    b.Tier        = targetTier;
    b.MapId       = mapId;
    b.ZoneId      = zoneId;
    b.TargetGuid  = chosen->GetGUID();
    b.TargetEntry = chosen->GetEntry();
    b.AffixMask   = assignedAffixes;
    b.TargetName  = chosen->GetName();
    b.ExpireMs    = expireMs;
    b.LastDist       = static_cast<uint32>(player->GetExactDist2d(chosen));
    b.LastDir        = ComputeCompassDir(player->GetPositionX(), player->GetPositionY(), chosen->GetPositionX(), chosen->GetPositionY());
    b.LastBearingDeg = ComputeBearingDeg(player->GetPositionX(), player->GetPositionY(), chosen->GetPositionX(), chosen->GetPositionY());
    b.LastInCombat   = chosen->IsInCombat();
    b.LastHpPct      = static_cast<uint32>(chosen->GetHealthPct());
    b.LastRemSec  = durSec;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerStates[player->GetGUID().GetRawValue()].Bounty = b;
    }

    if (IsChatAnnounceEnabled() && player->GetSession())
    {
        std::string afxStr = FormatBountyAffixNames(assignedAffixes);
        ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r New Wanted Bounty: |cffffaa33{}|r{} ({} yd {})",
            b.TargetName, afxStr.empty() ? "" : (" [" + afxStr + "]"), b.LastDist, b.LastDir);
    }

    SendAddonObjectivesSync(player);
    return true;
}

static void TryStartInstanceObjectiveForPlayer(Player* player)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    Map* map = player->FindMap();
    if (!map)
        return;

    bool isDun = false, isRaid = false, isBG = false;
    GetMapEnv(map, isDun, isRaid, isBG);

    uint64 pGuid = player->GetGUID().GetRawValue();
    if (!isDun && !isRaid)
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerStates[pGuid].Instance.Active = false;
        return;
    }

    uint32 mapId = map->GetId();
    uint32 instId = map->GetInstanceId();

    bool modOn = false, enabledHere = false;
    uint32 trashGoal = 20, bossGoal = 2;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn       = ObjConfig::Enable && (ObjConfig::ExcludedMaps.count(mapId) == 0);
        enabledHere = modOn && (isRaid ? ObjConfig::RaidEnable : ObjConfig::DungeonEnable);
        trashGoal   = isRaid ? ObjConfig::RaidTrashCount : ObjConfig::DungeonTrashCount;
        bossGoal    = isRaid ? ObjConfig::RaidBossCount : ObjConfig::DungeonBossCount;
    }

    if (!enabledHere)
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerStates[pGuid].Instance.Active = false;
        return;
    }

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto& st = ObjConfig::PlayerStates[pGuid];
        if (st.Instance.Active && st.Instance.InstanceId == instId && st.Instance.MapId == mapId)
            return;

        if (instId != 0 && st.CompletedInstanceIds.count(instId) > 0)
        {
            st.Instance = { true, true, isRaid, mapId, instId, trashGoal, trashGoal, bossGoal, bossGoal };
            return;
        }

        st.Instance = { true, false, isRaid, mapId, instId, 0, trashGoal, 0, bossGoal };
    }

    SendAddonObjectivesSync(player);
}

class TideTotemPulseEvent : public BasicEvent
{
public:
    TideTotemPulseEvent(Creature* totem, ObjectGuid bossGuid, uint64 expireMs, uint32 pulseMs, float healPct, float healRadius)
        : _totem(totem), _bossGuid(bossGuid), _expireMs(expireMs), _pulseMs(pulseMs), _healPct(healPct), _healRadius(healRadius) { }

    bool Execute(uint64, uint32) override
    {
        if (!_totem || !_totem->IsInWorld() || !_totem->IsAlive() || _totem->isDead())
            return true;

        Map* map = _totem->FindMap();
        if (!map)
            return true;

        uint64 nowMs = GetSteadyNowMs();
        if (nowMs >= _expireMs)
        {
            _totem->DespawnOrUnsummon();
            return true;
        }

        Creature* boss = map->GetCreature(_bossGuid);
        if (!boss || !boss->IsInWorld() || !boss->IsAlive() || boss->isDead() || !boss->IsInCombat())
        {
            _totem->DespawnOrUnsummon();
            return true;
        }

        // Collect strictly the spawn group's members (boss + council partners + escorts), NEVER random wild mobs or self
        std::vector<ObjectGuid> groupGuids;
        {
            std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
            auto itB = ObjConfig::ActiveBounties.find(_bossGuid.GetRawValue());
            if (itB == ObjConfig::ActiveBounties.end())
            {
                _totem->DespawnOrUnsummon();
                return true;
            }

            groupGuids.push_back(_bossGuid);
            for (ObjectGuid const& eg : itB->second.EscortGuids)
                groupGuids.push_back(eg);

            if (itB->second.CouncilGroupId != 0)
            {
                auto itGrp = ObjConfig::CouncilGroups.find(itB->second.CouncilGroupId);
                if (itGrp != ObjConfig::CouncilGroups.end())
                {
                    for (ObjectGuid const& bg : itGrp->second.BossGuids)
                        if (std::find(groupGuids.begin(), groupGuids.end(), bg) == groupGuids.end())
                            groupGuids.push_back(bg);
                    for (ObjectGuid const& eg : itGrp->second.EscortGuids)
                        if (std::find(groupGuids.begin(), groupGuids.end(), eg) == groupGuids.end())
                            groupGuids.push_back(eg);
                }
            }
        }

        bool healedAny = false;
        for (ObjectGuid const& mg : groupGuids)
        {
            if (mg == _totem->GetGUID()) // Totem NEVER heals itself
                continue;

            Creature* member = map->GetCreature(mg);
            if (!member || !member->IsInWorld() || !member->IsAlive() || member->isDead())
                continue;
            if (!_totem->IsWithinDistInMap(member, _healRadius))
                continue;
            if (member->GetHealth() >= member->GetMaxHealth())
                continue;

            uint32 healAmt = std::max<uint32>(1u, static_cast<uint32>(
                std::round(static_cast<double>(member->GetMaxHealth()) * (static_cast<double>(_healPct) / 100.0))));
            member->ModifyHealth(static_cast<int32>(healAmt));
            healedAny = true;
        }

        if (healedAny)
            _totem->CastSpell(_totem, 39609u, true);

        _totem->m_Events.AddEvent(
            new TideTotemPulseEvent(_totem, _bossGuid, _expireMs, _pulseMs, _healPct, _healRadius),
            _totem->m_Events.CalculateTime(std::max<uint32>(1000u, _pulseMs)));
        return true;
    }

private:
    Creature* _totem;
    ObjectGuid _bossGuid;
    uint64 _expireMs;
    uint32 _pulseMs;
    float _healPct;
    float _healRadius;
};

static void SpawnTidecallerTotem(Creature* boss, Map* map, uint32 durationMs, uint32 hpPct, uint32 pulseMs, float healPct, float healRadius)
{
    if (!boss || !map || !boss->IsInWorld() || !boss->IsAlive())
        return;

    uint32 totemCarrier = LeaseCarrierEntry(0);
    if (totemCarrier == 0)
        return;

    uint8 refLvl = static_cast<uint8>(std::clamp<uint32>(boss->GetLevel(), 1u, 80u));
    PatchCarrierTemplateInRAM(totemCarrier, "Healing Tide Totem", "Tidecaller's Totem", CREATURE_TYPE_TOTEM, 0u, refLvl, true, false, 1.0f, 0.1f);

    float ang = static_cast<float>(urand(0, 359)) * (3.14159265f / 180.0f);
    float tx = boss->GetPositionX() + 3.5f * std::cos(ang);
    float ty = boss->GetPositionY() + 3.5f * std::sin(ang);
    float tz = map->GetHeight(boss->GetPhaseMask(), tx, ty, boss->GetPositionZ() + 5.0f, true, 30.0f);
    if (!std::isfinite(tz) || tz <= -50000.0f)
        tz = boss->GetPositionZ();

    Position pos(tx, ty, tz, boss->GetOrientation());
    TempSummon* totem = map->SummonCreature(totemCarrier, pos, nullptr, durationMs);
    if (!totem)
    {
        RestoreAndReleaseCarrierEntry(totemCarrier);
        return;
    }

    TrackSummonedCarrierGuid(totem->GetGUID().GetRawValue(), totemCarrier);
    totem->SetTempSummonType(TEMPSUMMON_TIMED_DESPAWN);
    totem->SetReactState(REACT_PASSIVE);
    totem->SetControlled(true, UNIT_STATE_ROOT);
    SetUnitFactionSafe(totem, 14u); // Hostile so players can immediately focus & destroy it
    totem->SetUInt32Value(UNIT_FIELD_FLAGS, (totem->GetUInt32Value(UNIT_FIELD_FLAGS) & ~0x02060186u) | 0x00000200u);

    uint32 zeroW[3] = { 0, 0, 0 };
    uint32 dummyDisp = 0;
    ApplyModelAndWeapons(totem, 10467u, true, 1.0f, 1u, zeroW, dummyDisp); // Entry 10467 = Mana Tide Totem visual
    totem->SetName("Healing Tide Totem");
    BroadcastCarrierQueryToNearby(totem);

    uint32 totemHp = std::max<uint32>(1u, static_cast<uint32>(
        std::round(static_cast<double>(boss->GetMaxHealth()) * (static_cast<double>(std::clamp<uint32>(hpPct, 1u, 100u)) / 100.0))));
    totem->SetMaxHealth(totemHp);
    totem->SetHealth(totemHp);
    totem->CastSpell(totem, 39609u, true);

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto it = ObjConfig::ActiveBounties.find(boss->GetGUID().GetRawValue());
        if (it != ObjConfig::ActiveBounties.end())
            it->second.TideTotemGuid = totem->GetGUID();
    }

    uint64 expireMs = GetSteadyNowMs() + static_cast<uint64>(durationMs);
    totem->m_Events.AddEvent(
        new TideTotemPulseEvent(totem, boss->GetGUID(), expireMs, pulseMs, healPct, healRadius),
        totem->m_Events.CalculateTime(std::max<uint32>(1000u, pulseMs)));
}

static void TickActiveBountyAffixMechanics(Creature* target, Map* map)
{
    if (!target || !map || !target->IsInWorld() || !target->IsAlive() || target->isDead())
        return;

    uint32 dispelReapplyMs = 20000u;
    uint32 shadowDurMs = 3500u, shadowCdMs = 7000u;
    float shadowLashPct = 5.0f;
    float frostPulsePct = 5.0f;
    uint32 frostSlowPct = 35u, frostSlowDurMs = 5000u;
    uint32 stormCharges = 9u, stormReapplyMs = 8000u;
    float stormDischargePct = 8.0f, stormRadius = 20.0f, stormKbYards = 20.0f;
    float venomSplashPct = 3.0f, venomDotPctPerStack = 1.5f;
    uint32 venomMaxStacks = 5u, venomDurMs = 10000u;
    float flameNovaPct = 6.0f, flameBurnPct = 3.0f;
    uint32 flameBurnDurMs = 6000u;
    float arcaneExpPct = 5.0f, arcaneRadius = 20.0f;
    uint32 arcaneManaPct = 100u, arcaneManaDurMs = 5000u;
    uint32 tideCdMs = 20000u, tideDurMs = 15000u, tideHpPct = 10u, tidePulseMs = 3000u;
    float tideHealPct = 3.0f, tideHealRadius = 40.0f;

    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::Enable || !ObjConfig::BountyEnable || !ObjConfig::BountyAffixesEnable)
            return;
        dispelReapplyMs     = ObjConfig::AffixDispelReapplyDelayMs;
        shadowDurMs         = ObjConfig::AffixShadowveilDurationMs;
        shadowCdMs          = ObjConfig::AffixShadowveilCooldownMs;
        shadowLashPct       = ObjConfig::AffixShadowveilLashPctHP;
        frostPulsePct       = ObjConfig::AffixFrostbornPulsePctHP;
        frostSlowPct        = ObjConfig::AffixFrostbornCastSlowPct;
        frostSlowDurMs      = ObjConfig::AffixFrostbornCastSlowDurationMs;
        stormCharges        = ObjConfig::AffixStormcallerCharges;
        stormDischargePct   = ObjConfig::AffixStormcallerDischargePctHP;
        stormRadius         = ObjConfig::AffixStormcallerDischargeRadius;
        stormKbYards        = ObjConfig::AffixStormcallerKnockbackYards;
        stormReapplyMs      = ObjConfig::AffixStormcallerReapplyDelayMs;
        venomSplashPct      = ObjConfig::AffixVenomousSplashPctHP;
        venomDotPctPerStack = ObjConfig::AffixVenomousPoisonPctPerStack;
        venomMaxStacks      = ObjConfig::AffixVenomousMaxStacks;
        venomDurMs          = ObjConfig::AffixVenomousPoisonDurationMs;
        flameNovaPct        = ObjConfig::AffixFlameboundNovaPctHP;
        flameBurnPct        = ObjConfig::AffixFlameboundBurnPctPerTick;
        flameBurnDurMs      = ObjConfig::AffixFlameboundBurnDurationMs;
        arcaneExpPct        = ObjConfig::AffixArcaneboundExplosionPctHP;
        arcaneRadius        = ObjConfig::AffixArcaneboundExplosionRadius;
        arcaneManaPct       = ObjConfig::AffixArcaneboundManaCostPct;
        arcaneManaDurMs     = ObjConfig::AffixArcaneboundManaCostDurationMs;
        tideCdMs            = ObjConfig::AffixTidecallerTotemCooldownMs;
        tideDurMs           = ObjConfig::AffixTidecallerTotemDurationMs;
        tideHpPct           = ObjConfig::AffixTidecallerTotemHpPct;
        tidePulseMs         = ObjConfig::AffixTidecallerPulseIntervalMs;
        tideHealPct         = ObjConfig::AffixTidecallerHealPct;
        tideHealRadius      = ObjConfig::AffixTidecallerHealRadius;
    }

    uint64 rawGuid = target->GetGUID().GetRawValue();
    uint64 nowMs = GetSteadyNowMs();
    uint8 affixMask = 0;
    bool shouldPulse = false;
    bool shouldTickDots = false;
    bool triggerShadowShroud = false;
    bool checkStormDischarge = false;
    bool reapplyStormShield = false;
    bool checkThornsReapply = false;
    bool checkFrostReapply = false;
    bool checkTideShieldReapply = false;
    bool spawnTideTotem = false;
    ObjectGuid existingTotemGuid;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto it = ObjConfig::ActiveBounties.find(rawGuid);
        if (it == ObjConfig::ActiveBounties.end() || it->second.AffixMask == 0)
            return;

        if (!target->IsInCombat())
        {
            it->second.NextPulseMs             = 0;
            it->second.NextDotTickMs           = 0;
            it->second.NextShadowShroudMs      = 0;
            it->second.ShadowShroudUntilMs     = 0;
            it->second.NextThornsReapplyMs     = 0;
            it->second.NextFrostReapplyMs      = 0;
            it->second.NextTideShieldReapplyMs = 0;
            it->second.NextStormReapplyMs      = 0;
            it->second.NextTideTotemMs         = 0;
            return;
        }

        affixMask = it->second.AffixMask;

        // 1. Main 7s affix pulse
        if (it->second.NextPulseMs == 0)
            it->second.NextPulseMs = nowMs + 4000ULL;
        else if (nowMs >= it->second.NextPulseMs)
        {
            it->second.NextPulseMs = nowMs + 7000ULL;
            shouldPulse = true;
        }

        // 2. DoT tick (every 2s for Flamebound Burn & Venomous stackable Poison)
        if ((affixMask & (ObjConfig::BAFX_FLAMEBOUND | ObjConfig::BAFX_VENOMOUS)) != 0)
        {
            if (it->second.NextDotTickMs == 0)
                it->second.NextDotTickMs = nowMs + 2000ULL;
            else if (nowMs >= it->second.NextDotTickMs)
            {
                it->second.NextDotTickMs = nowMs + 2000ULL;
                shouldTickDots = true;
            }
        }

        // 3. Shadowveil configurable Duration & Cooldown
        if ((affixMask & ObjConfig::BAFX_SHADOWVEIL) != 0)
        {
            if (it->second.NextShadowShroudMs == 0)
                it->second.NextShadowShroudMs = nowMs + 3000ULL;
            else if (nowMs >= it->second.NextShadowShroudMs)
            {
                it->second.ShadowShroudUntilMs = nowMs + static_cast<uint64>(shadowDurMs);
                it->second.NextShadowShroudMs  = nowMs + static_cast<uint64>(std::max<uint32>(shadowCdMs, shadowDurMs + 1000u));
                triggerShadowShroud = true;
            }
        }

        // 4. Dispellable/charge aura refresh (20s counterplay window after dispel or charge depletion)
        if ((affixMask & ObjConfig::BAFX_THORNGUARD) != 0)
        {
            if (it->second.NextThornsReapplyMs > 0 && nowMs >= it->second.NextThornsReapplyMs)
            {
                it->second.NextThornsReapplyMs = 0;
                checkThornsReapply = true;
            }
        }
        if ((affixMask & ObjConfig::BAFX_FROSTBORN) != 0)
        {
            if (it->second.NextFrostReapplyMs > 0 && nowMs >= it->second.NextFrostReapplyMs)
            {
                it->second.NextFrostReapplyMs = 0;
                checkFrostReapply = true;
            }
        }
        if ((affixMask & ObjConfig::BAFX_TIDECALLER) != 0)
        {
            if (it->second.NextTideShieldReapplyMs > 0 && nowMs >= it->second.NextTideShieldReapplyMs)
            {
                it->second.NextTideShieldReapplyMs = 0;
                checkTideShieldReapply = true;
            }
        }

        // 5. Stormcaller Lightning Shield 9-charge cycle
        if ((affixMask & ObjConfig::BAFX_STORMCALLER) != 0)
        {
            if (it->second.StormShieldApplied)
                checkStormDischarge = true;
            else if (it->second.NextStormReapplyMs > 0 && nowMs >= it->second.NextStormReapplyMs)
            {
                it->second.NextStormReapplyMs = 0;
                reapplyStormShield = true;
            }
        }

        // 6. Tidecaller Healing Tide Totem cycle
        if ((affixMask & ObjConfig::BAFX_TIDECALLER) != 0)
        {
            existingTotemGuid = it->second.TideTotemGuid;
            if (it->second.NextTideTotemMs == 0)
                it->second.NextTideTotemMs = nowMs + 5000ULL;
            else if (nowMs >= it->second.NextTideTotemMs)
            {
                it->second.NextTideTotemMs = nowMs + static_cast<uint64>(std::max<uint32>(5000u, tideCdMs));
                spawnTideTotem = true;
            }
        }
    }

    auto collectCombatEnemiesInRange = [&](float radius) -> std::vector<Player*>
    {
        std::vector<Player*> out;
        auto const& players = map->GetPlayers();
        for (auto itr = players.begin(); itr != players.end(); ++itr)
        {
            Player* p = itr->GetSource();
            if (p && IsActiveCombatEnemy(target, p) && target->IsWithinDistInMap(p, radius))
                out.push_back(p);
        }
        return out;
    };

    // Thornguard: if dispelled, schedule configurable counterplay window before re-applying level-scaled Thorns (0 = stays dispelled)
    if ((affixMask & ObjConfig::BAFX_THORNGUARD) != 0 && dispelReapplyMs > 0u)
    {
        uint32 thornsId = GetThornsSpellForLevel(target->GetLevel());
        if (!target->HasAura(thornsId))
        {
            if (checkThornsReapply)
                target->CastSpell(target, thornsId, true);
            else
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto it = ObjConfig::ActiveBounties.find(rawGuid);
                if (it != ObjConfig::ActiveBounties.end() && it->second.NextThornsReapplyMs == 0)
                    it->second.NextThornsReapplyMs = nowMs + static_cast<uint64>(std::max<uint32>(1000u, dispelReapplyMs));
            }
        }
    }

    // Frostborn: if Frost Armor (12544) is dispelled, re-apply after DispelReapplyDelayMs (0 = stays dispelled)
    if ((affixMask & ObjConfig::BAFX_FROSTBORN) != 0 && dispelReapplyMs > 0u)
    {
        if (!target->HasAura(12544u))
        {
            if (checkFrostReapply)
                target->CastSpell(target, 12544u, true);
            else
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto it = ObjConfig::ActiveBounties.find(rawGuid);
                if (it != ObjConfig::ActiveBounties.end() && it->second.NextFrostReapplyMs == 0)
                    it->second.NextFrostReapplyMs = nowMs + static_cast<uint64>(std::max<uint32>(1000u, dispelReapplyMs));
            }
        }
    }

    // Tidecaller: if Water Shield (52127) is dispelled or runs out of charges, re-apply after DispelReapplyDelayMs (0 = stays dispelled)
    if ((affixMask & ObjConfig::BAFX_TIDECALLER) != 0 && dispelReapplyMs > 0u)
    {
        if (!target->HasAura(52127u))
        {
            if (checkTideShieldReapply)
                target->CastSpell(target, 52127u, true);
            else
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto it = ObjConfig::ActiveBounties.find(rawGuid);
                if (it != ObjConfig::ActiveBounties.end() && it->second.NextTideShieldReapplyMs == 0)
                    it->second.NextTideShieldReapplyMs = nowMs + static_cast<uint64>(std::max<uint32>(1000u, dispelReapplyMs));
            }
        }
    }

    // Stormcaller: check if 9-charge Lightning Shield reached 0 charges -> Thunderstorm Discharge!
    if (checkStormDischarge)
    {
        uint32 lsSpellId = GetLightningShieldSpellForLevel(target->GetLevel());
        if (!target->HasAura(lsSpellId))
        {
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto it = ObjConfig::ActiveBounties.find(rawGuid);
                if (it != ObjConfig::ActiveBounties.end())
                {
                    it->second.StormShieldApplied = false;
                    it->second.NextStormReapplyMs = (stormReapplyMs > 0u)
                        ? (nowMs + static_cast<uint64>(std::max<uint32>(1000u, stormReapplyMs)))
                        : 0ULL;
                }
            }

            target->HandleEmoteCommand(54);
            target->CastSpell(target, 46292u, true); // Visual lightning nova burst (no native knockback)
            auto victims = collectCombatEnemiesInRange(stormRadius);
            for (Player* p : victims)
            {
                uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(p->GetMaxHealth() * (stormDischargePct / 100.0)));
                DealLoggedAffixDamage(target, p, dmg, SPELL_SCHOOL_MASK_NATURE, 51490u); // Logged as Thunderstorm
                if (stormKbYards > 0.1f)
                {
                    float speedXY = std::clamp(stormKbYards, 1.0f, 50.0f);
                    float speedZ  = std::clamp(stormKbYards * 0.4f, 4.0f, 12.0f);
                    p->KnockbackFrom(target->GetPositionX(), target->GetPositionY(), speedXY, speedZ);
                }
            }
        }
    }
    else if (reapplyStormShield)
    {
        uint32 lsSpellId = GetLightningShieldSpellForLevel(target->GetLevel());
        target->CastSpell(target, lsSpellId, true);
        if (Aura* lsAura = target->GetAura(lsSpellId))
            lsAura->SetCharges(static_cast<uint8>(std::clamp<uint32>(stormCharges, 1u, 20u)));
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto it = ObjConfig::ActiveBounties.find(rawGuid);
        if (it != ObjConfig::ActiveBounties.end())
            it->second.StormShieldApplied = true;
    }

    // Tidecaller: summon Healing Tide Totem if none alive
    if (spawnTideTotem)
    {
        bool totemAlive = false;
        if (existingTotemGuid)
            if (Creature* oldTotem = map->GetCreature(existingTotemGuid))
                totemAlive = oldTotem->IsInWorld() && oldTotem->IsAlive() && !oldTotem->isDead();
        if (!totemAlive)
            SpawnTidecallerTotem(target, map, tideDurMs, tideHpPct, tidePulseMs, tideHealPct, tideHealRadius);
    }

    // Shadowveil: Shroud activation + Shadow Lash on tank
    if (triggerShadowShroud)
    {
        target->CastSpell(target, 24085u, true);
        if (Unit* victim = target->GetVictim())
        {
            if (victim->IsAlive() && target->IsWithinDistInMap(victim, 30.0f))
            {
                target->HandleEmoteCommand(54);
                uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(victim->GetMaxHealth() * (shadowLashPct / 100.0)));
                DealLoggedAffixDamage(target, victim, dmg, SPELL_SCHOOL_MASK_SHADOW, 16567u);
            }
        }
    }

    // DoT Ticks (Flamebound Burn & Venomous stackable Poison)
    if (shouldTickDots)
    {
        auto victims = collectCombatEnemiesInRange(45.0f);
        for (Player* p : victims)
        {
            uint64 pGuid = p->GetGUID().GetRawValue();

            if ((affixMask & ObjConfig::BAFX_FLAMEBOUND) != 0 && flameBurnPct > 0.0f)
            {
                bool burnActive = false;
                {
                    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                    auto itB = ObjConfig::UnitBurnDot.find(pGuid);
                    if (itB != ObjConfig::UnitBurnDot.end())
                    {
                        if (nowMs < itB->second.ExpireMs)
                            burnActive = true;
                        else
                            ObjConfig::UnitBurnDot.erase(itB);
                    }
                }
                if (burnActive)
                {
                    uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(p->GetMaxHealth() * (flameBurnPct / 100.0)));
                    DealLoggedAffixDamage(target, p, dmg, SPELL_SCHOOL_MASK_FIRE, 12654u); // Logged as Ignite
                }
            }

            if ((affixMask & ObjConfig::BAFX_VENOMOUS) != 0 && venomDotPctPerStack > 0.0f)
            {
                uint8 stacks = 0;
                {
                    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                    auto itP = ObjConfig::UnitPoisonDot.find(pGuid);
                    if (itP != ObjConfig::UnitPoisonDot.end())
                    {
                        // If healer cleansed/dispelled the Poison aura (2818), clear stacks immediately!
                        if (nowMs >= itP->second.ExpireMs || !p->HasAura(2818u))
                            ObjConfig::UnitPoisonDot.erase(itP);
                        else
                            stacks = itP->second.Stacks;
                    }
                }
                if (stacks > 0)
                {
                    double pct = (static_cast<double>(venomDotPctPerStack) * static_cast<double>(stacks)) / 100.0;
                    uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(p->GetMaxHealth() * pct));
                    DealLoggedAffixDamage(target, p, dmg, SPELL_SCHOOL_MASK_NATURE, 2818u); // Logged as Deadly Poison
                }
            }
        }
    }

    if (!shouldPulse)
        return;

    // Main 7s pulses
    if ((affixMask & ObjConfig::BAFX_FLAMEBOUND) != 0)
    {
        auto victims = collectCombatEnemiesInRange(15.0f);
        if (!victims.empty())
        {
            target->HandleEmoteCommand(54);
            target->CastSpell(target, 24085u, true);
            for (Player* p : victims)
            {
                p->CastSpell(p, 24085u, true);
                uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(p->GetMaxHealth() * (flameNovaPct / 100.0)));
                DealLoggedAffixDamage(target, p, dmg, SPELL_SCHOOL_MASK_FIRE, 23462u); // Logged as Fire Nova
                if (flameBurnDurMs > 0u && flameBurnPct > 0.0f)
                {
                    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                    ObjConfig::UnitBurnDot[p->GetGUID().GetRawValue()] = { nowMs + static_cast<uint64>(flameBurnDurMs), 1u };
                }
            }
        }
    }

    if ((affixMask & ObjConfig::BAFX_FROSTBORN) != 0)
    {
        auto victims = collectCombatEnemiesInRange(15.0f);
        if (!victims.empty())
        {
            target->HandleEmoteCommand(54);
            target->CastSpell(target, 24085u, true);
            int32 slowBp = -static_cast<int32>(std::clamp<uint32>(frostSlowPct, 1u, 90u));
            for (Player* p : victims)
            {
                uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(p->GetMaxHealth() * (frostPulsePct / 100.0)));
                DealLoggedAffixDamage(target, p, dmg, SPELL_SCHOOL_MASK_FROST, 15532u); // Logged as Frost Nova
                if (frostSlowPct > 0u && frostSlowDurMs > 0u)
                {
                    target->CastCustomSpell(p, 5760u, &slowBp, nullptr, nullptr, true);
                    if (Aura* slowAur = p->GetAura(5760u, target->GetGUID()))
                    {
                        slowAur->SetMaxDuration(static_cast<int32>(frostSlowDurMs));
                        slowAur->SetDuration(static_cast<int32>(frostSlowDurMs));
                    }
                }
            }
        }
    }

    if ((affixMask & ObjConfig::BAFX_VENOMOUS) != 0)
    {
        auto victims = collectCombatEnemiesInRange(15.0f);
        if (!victims.empty())
        {
            target->HandleEmoteCommand(54);
            for (Player* p : victims)
            {
                uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(p->GetMaxHealth() * (venomSplashPct / 100.0)));
                DealLoggedAffixDamage(target, p, dmg, SPELL_SCHOOL_MASK_NATURE, 22577u);
                if (venomMaxStacks > 0u && venomDurMs > 0u)
                {
                    uint8 newStacks = 1u;
                    {
                        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                        auto& entry = ObjConfig::UnitPoisonDot[p->GetGUID().GetRawValue()];
                        if (nowMs < entry.ExpireMs && p->HasAura(2818u))
                            entry.Stacks = static_cast<uint8>(std::min<uint32>(venomMaxStacks, static_cast<uint32>(entry.Stacks) + 1u));
                        else
                            entry.Stacks = 1u;
                        entry.ExpireMs = nowMs + static_cast<uint64>(venomDurMs);
                        newStacks = entry.Stacks;
                    }
                    target->AddAura(2818u, p);
                    if (Aura* pAur = p->GetAura(2818u))
                    {
                        pAur->SetStackAmount(newStacks);
                        pAur->SetMaxDuration(static_cast<int32>(venomDurMs));
                        pAur->SetDuration(static_cast<int32>(venomDurMs));
                    }
                }
            }
        }
    }

    if ((affixMask & ObjConfig::BAFX_ARCANEBOUND) != 0)
    {
        auto victims = collectCombatEnemiesInRange(arcaneRadius);
        if (!victims.empty())
        {
            target->HandleEmoteCommand(54);
            target->CastSpell(target, 24085u, true);
            int32 manaBp = static_cast<int32>(std::clamp<uint32>(arcaneManaPct, 0u, 500u));
            for (Player* p : victims)
            {
                uint32 dmg = std::max<uint32>(1u, static_cast<uint32>(p->GetMaxHealth() * (arcaneExpPct / 100.0)));
                DealLoggedAffixDamage(target, p, dmg, SPELL_SCHOOL_MASK_ARCANE, 1449u); // Logged as Arcane Explosion
                if (arcaneManaPct > 0u && arcaneManaDurMs > 0u)
                {
                    target->CastCustomSpell(p, 50566u, &manaBp, nullptr, nullptr, true); // Mind Warp (+X% Mana Cost)
                    if (Aura* mAur = p->GetAura(50566u, target->GetGUID()))
                    {
                        mAur->SetMaxDuration(static_cast<int32>(arcaneManaDurMs));
                        mAur->SetDuration(static_cast<int32>(arcaneManaDurMs));
                    }
                }
            }
        }
    }
}

static void SchedulePlayerRadarLoop(Player* player)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    player->m_Events.AddEvent(new ObjCallbackEvent(
        [player]()
        {
            if (!player || !player->IsInWorld())
                return;

            uint64 pGuid = player->GetGUID().GetRawValue();
            uint64 nowMs = GetSteadyNowMs();

            ObjectGuid bGuid;
            uint32 bMapId = 0;
            uint64 expireMs = 0;
            bool bActive = false;
            uint64 nextAutoMs = 0;
            std::vector<ObjectGuid> partnerGuids;
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto const& st = ObjConfig::PlayerStates[pGuid];
                bActive      = st.Bounty.Active;
                bGuid        = st.Bounty.TargetGuid;
                bMapId       = st.Bounty.MapId;
                expireMs     = st.Bounty.ExpireMs;
                nextAutoMs   = st.NextAutoSpawnMs;
                partnerGuids = st.Bounty.PartnerGuids;
            }

            if (bActive && bGuid)
            {
                Map* map = player->FindMap();
                if (!map || map->GetId() != bMapId)
                {
                    ClearPlayerBounty(player, false);
                    SendAddonObjectivesSync(player);
                }
                else
                {
                    Creature* target = map->GetCreature(bGuid);
                    bool targetAlive = target && target->IsInWorld() && target->IsAlive() && !target->isDead();
                    bool anyInCombat = targetAlive && target->IsInCombat();
                    uint8 aliveCouncilCount = 0;

                    // Smart Council Tracking: always follow the CLOSEST living council member!
                    Creature* closestBoss = targetAlive ? target : nullptr;
                    float closestDist = closestBoss ? player->GetExactDist2d(closestBoss) : 999999.0f;

                    for (ObjectGuid const& pg : partnerGuids)
                    {
                        if (Creature* pc = map->GetCreature(pg))
                        {
                            if (pc->IsInWorld() && pc->IsAlive() && !pc->isDead())
                            {
                                ++aliveCouncilCount;
                                if (pc->IsInCombat())
                                    anyInCombat = true;
                                float d = player->GetExactDist2d(pc);
                                if (!closestBoss || d < closestDist)
                                {
                                    closestBoss = pc;
                                    closestDist = d;
                                }
                            }
                        }
                    }

                    if (closestBoss)
                    {
                        target = closestBoss;
                        targetAlive = true;
                    }

                    if (!targetAlive)
                    {
                        ClearPlayerBounty(player, false);
                        SendAddonObjectivesSync(player);
                    }
                    else
                    {
                        bool expired = (expireMs > 0 && nowMs >= expireMs);
                        bool inCombatGrace = expired && anyInCombat;

                        if (expired && !inCombatGrace)
                        {
                            if (IsChatAnnounceEnabled() && player->GetSession())
                                ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r Your Wanted Bounty timed out and escaped.");
                            ClearPlayerBounty(player, true);
                            SendAddonObjectivesSync(player);
                        }
                        else
                        {
                            uint32 dist = static_cast<uint32>(player->GetExactDist2d(target));
                            char const* dir = ComputeCompassDir(player->GetPositionX(), player->GetPositionY(), target->GetPositionX(), target->GetPositionY());
                            uint32 bearingDeg = ComputeBearingDeg(player->GetPositionX(), player->GetPositionY(), target->GetPositionX(), target->GetPositionY());
                            uint32 hpPct = static_cast<uint32>(target->GetHealthPct());
                            uint32 remSec = (expireMs > nowMs) ? static_cast<uint32>((expireMs - nowMs) / 1000ULL) : 0u;

                            {
                                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                                auto& stRef = ObjConfig::PlayerStates[pGuid];
                                stRef.LastFreeBountyActive = false;
                                auto& b = stRef.Bounty;
                                b.TargetGuid     = target->GetGUID();
                                b.TargetName     = target->GetName();
                                b.LastDist       = dist;
                                b.LastDir        = dir;
                                b.LastBearingDeg = bearingDeg;
                                b.LastInCombat   = anyInCombat;
                                b.LastHpPct      = hpPct;
                                b.LastRemSec     = remSec;
                                b.InCombatGrace  = inCombatGrace;
                                if (aliveCouncilCount > 0)
                                    b.CouncilAlive = aliveCouncilCount;
                            }

                            if (IsAddonSubscriber(player))
                            {
                                std::ostringstream oss;
                                oss << "RADAR|" << dist << "|" << dir << "|" << hpPct << "|" << remSec
                                    << "|" << (inCombatGrace ? 1 : 0) << "|" << bearingDeg << "|" << (anyInCombat ? 1 : 0)
                                    << "|" << SanitizePipeText(target->GetName(), 48u);
                                SendAddonPacket(player, oss.str());
                            }
                        }
                    }
                }
            }
            else
            {
                // Smart Free-Bounty Radar: when player has no active personal bounty, detect nearest living world bounty on this map
                if (IsAddonSubscriber(player))
                {
                    Map* map = player->FindMap();
                    uint32 scanRad = 250u;
                    bool modAndBountyOn = false;
                    {
                        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                        modAndBountyOn = ObjConfig::Enable && ObjConfig::BountyEnable;
                        scanRad = ObjConfig::BountyScanRadius;
                    }

                    struct FreeCand { ObjectGuid Guid; uint8 Tier; uint8 AffixMask; };
                    std::vector<FreeCand> activeSnap;
                    bool prevFreeActive = false;
                    {
                        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                        prevFreeActive = ObjConfig::PlayerStates[pGuid].LastFreeBountyActive;
                        if (modAndBountyOn && map)
                        {
                            activeSnap.reserve(ObjConfig::ActiveBounties.size());
                            for (auto const& kv : ObjConfig::ActiveBounties)
                                activeSnap.push_back({ ObjectGuid(kv.first), kv.second.Tier, kv.second.AffixMask });
                        }
                    }

                    Creature* nearestFree = nullptr;
                    float nearestDist = static_cast<float>(std::max<uint32>(200u, scanRad));
                    uint8 nearestTier = 1u;
                    uint8 nearestAfx  = 0u;

                    if (map)
                    {
                        for (auto const& fc : activeSnap)
                        {
                            if (Creature* c = map->GetCreature(fc.Guid))
                            {
                                if (c->IsInWorld() && c->IsAlive() && !c->isDead())
                                {
                                    float d = player->GetExactDist2d(c);
                                    if (d <= nearestDist)
                                    {
                                        nearestDist = d;
                                        nearestFree = c;
                                        nearestTier = fc.Tier;
                                        nearestAfx  = fc.AffixMask;
                                    }
                                }
                            }
                        }
                    }

                    if (nearestFree)
                    {
                        uint32 dist = static_cast<uint32>(nearestDist);
                        char const* dir = ComputeCompassDir(player->GetPositionX(), player->GetPositionY(), nearestFree->GetPositionX(), nearestFree->GetPositionY());
                        uint32 bearingDeg = ComputeBearingDeg(player->GetPositionX(), player->GetPositionY(), nearestFree->GetPositionX(), nearestFree->GetPositionY());
                        uint32 hpPct = static_cast<uint32>(nearestFree->GetHealthPct());
                        bool inCbt = nearestFree->IsInCombat();
                        {
                            std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                            ObjConfig::PlayerStates[pGuid].LastFreeBountyActive = true;
                        }
                        std::ostringstream oss;
                        oss << "FREEBOUNTY|1|" << static_cast<uint32>(nearestTier) << "|" << dist << "|" << dir
                            << "|" << hpPct << "|" << static_cast<uint32>(nearestAfx) << "|" << bearingDeg
                            << "|" << (inCbt ? 1 : 0) << "|" << SanitizePipeText(nearestFree->GetName(), 48u);
                        SendAddonPacket(player, oss.str());
                    }
                    else if (prevFreeActive)
                    {
                        {
                            std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                            ObjConfig::PlayerStates[pGuid].LastFreeBountyActive = false;
                        }
                        SendAddonPacket(player, "FREEBOUNTY|0");
                    }
                }

                if (player->IsAlive() && !player->IsInCombat())
            {
                // Optional Periodic World Event Auto-Spawn
                uint32 autoInt = 0, autoChance = 35;
                bool exclZone = false, allowCities = false, allowDunAuto = false, allowRaidAuto = false;
                {
                    std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                    if (ObjConfig::Enable && ObjConfig::BountyEnable)
                    {
                        autoInt       = ObjConfig::BountyAutoSpawnIntervalSec;
                        autoChance    = ObjConfig::BountyAutoSpawnChancePct;
                        allowCities   = ObjConfig::BountyAllowInCities;
                        allowDunAuto  = ObjConfig::BountyAllowInDungeons;
                        allowRaidAuto = ObjConfig::BountyAllowInRaids;
                        exclZone      = (ObjConfig::ExcludedZones.count(player->GetZoneId()) > 0) ||
                                        (ObjConfig::ExcludedZones.count(player->GetAreaId()) > 0);
                    }
                }

                bool autoDun = false, autoRaid = false, autoBG = false;
                GetMapEnv(player->FindMap(), autoDun, autoRaid, autoBG);
                bool envAllowedAuto = !autoBG && (!autoDun || allowDunAuto) && (!autoRaid || allowRaidAuto);

                if (autoInt > 0 && envAllowedAuto && !exclZone && (autoDun || autoRaid || allowCities || !IsPlayerInProtectedCityOrSanctuary(player)))
                {
                    if (nextAutoMs == 0)
                    {
                        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                        ObjConfig::PlayerStates[pGuid].NextAutoSpawnMs = nowMs + static_cast<uint64>(autoInt) * 1000ULL;
                    }
                    else if (nowMs >= nextAutoMs)
                    {
                        {
                            std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                            ObjConfig::PlayerStates[pGuid].NextAutoSpawnMs = nowMs + static_cast<uint64>(autoInt) * 1000ULL;
                        }
                        if (urand(1, 100) <= autoChance)
                        {
                            // Only auto-spawn in hostile areas (never inside peaceful capital cities)
                            std::list<Creature*> nearHostiles;
                            Acore::AnyUnitInObjectRangeCheck chk(player, 160.0f);
                            Acore::CreatureListSearcher<Acore::AnyUnitInObjectRangeCheck> srch(player, nearHostiles, chk);
                            Cell::VisitObjects(player, srch, 160.0f);
                            bool hasHostiles = false;
                            for (Creature* c : nearHostiles)
                                if (c && c->IsAlive() && IsEligibleHostileTarget(c, c->GetCreatureTemplate(), player) &&
                                    (allowCities || !IsProtectedCityOrSanctuaryArea(c->GetAreaId(), c->GetZoneId())))
                                    { hasHostiles = true; break; }

                            if (hasHostiles)
                                TryStartBountyForPlayer(player, false, 0, "");
                        }
                    }
                }
                }
            }

            SchedulePlayerRadarLoop(player);
        }
    ), player->m_Events.CalculateTime(1000));
}

//==================================================================================================
// WorldScript: Configuration Loader & Startup
//==================================================================================================

void Global_Scaling_Objectives_WorldScript::OnAfterConfigLoad(bool reload)
{
    {
        std::unique_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);

        ObjConfig::Enable                     = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Enable", true);
        ObjConfig::AddonSync                  = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.AddonSync", true);
        ObjConfig::AnnounceChat               = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.AnnounceChat", true);
        ObjConfig::AutoGenerateOnEnter        = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.AutoGenerateOnEnter", true);
        ObjConfig::BountiesDir                = sConfigMgr->GetOption<std::string>("GlobalScalingObjectives.BountiesDir", "configs/modules/objectives/bounties");

        ObjConfig::ZoneEnable                 = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Zone.Enable", true);
        ObjConfig::ZoneKillCount              = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Zone.KillCount", 12u), 1u, 100u);
        ObjConfig::ZoneEliteCount             = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Zone.EliteCount", 4u), 1u, 50u);
        ObjConfig::ZoneEliteChancePct         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Zone.EliteChancePct", 25u), 0u, 100u);

        ObjConfig::BountyEnable               = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.Enable", true);
        ObjConfig::BountySpawnMode            = std::min<uint32>(1u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.SpawnMode", 1u));
        ObjConfig::BountyNeutralUntilAttacked = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.NeutralUntilAttacked", true);
        ObjConfig::BountyEscortsEnable        = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.Escorts.Enable", true);
        bool legacyAllowInst                  = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.AllowInInstances", false);
        ObjConfig::BountyAllowInDungeons      = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.AllowInDungeons", legacyAllowInst);
        ObjConfig::BountyAllowInRaids         = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.AllowInRaids", legacyAllowInst);
        ObjConfig::BountyAllowInCities        = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.AllowInCities", false);
        ObjConfig::BountyWorldAnnounceT3      = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.Tier3.WorldAnnounce", true);
        ObjConfig::BountyScanRadius           = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.ScanRadius", 250u), 50u, 500u);
        ObjConfig::BountyAuraSpellId          = sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.AuraSpellId", 46231u);
        ObjConfig::BountyMaxHitPctHP          = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.MaxHitPctHP", 35u), 0u, 100u);
        ObjConfig::BountyAutoSpawnIntervalSec = std::min<uint32>(86400u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.AutoSpawn.IntervalSec", 0u));
        ObjConfig::BountyAutoSpawnChancePct   = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.AutoSpawn.ChancePct", 35u), 1u, 100u);
        ObjConfig::BountyLogPoolExhausted     = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.LogPoolExhausted", true);
        ObjConfig::BountyCouncilSpellPacingMs = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.CouncilSpellPacingMs", 2800u), 0u, 15000u);
        ObjConfig::BountyBossDispelImmune     = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.BossDispelImmune", false);

        ObjConfig::BountyWeatherEnable        = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.Weather.Enable", true);
        ObjConfig::BountyWeatherFadeInSec     = std::min<uint32>(30u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Weather.FadeInSec", 6u));
        ObjConfig::BountyWeatherFadeOutSec    = std::min<uint32>(30u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Weather.FadeOutSec", 8u));
        ObjConfig::BountyWeatherSteps         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Weather.Steps", 5u), 1u, 12u);
        ObjConfig::BountyWeatherIntensityPct  = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Weather.IntensityPct", 100u), 20u, 150u);
        ObjConfig::BountyWeatherRadius        = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Weather.Radius", 120u), 40u, 250u);

        ObjConfig::BountyShakeEnable          = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.CameraShake.Enable", true);
        ObjConfig::BountyShakeIntensityPct    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.CameraShake.IntensityPct", 100u), 10u, 300u);
        ObjConfig::BountyShakeDurationMs      = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.CameraShake.DurationMs", 1200u), 300u, 5000u);
        ObjConfig::BountyShakePulses          = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.CameraShake.Pulses", 2u), 1u, 5u);
        ObjConfig::BountyShakeEvents          = std::min<uint32>(15u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.CameraShake.Events", 7u));
        ObjConfig::BountyShakeAllT3           = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.CameraShake.AllT3", true);

        ObjConfig::TierWeight[1]              = std::min<uint32>(1000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier1.Weight", 55u));
        ObjConfig::TierWeight[2]              = std::min<uint32>(1000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier2.Weight", 30u));
        ObjConfig::TierWeight[3]              = std::min<uint32>(1000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier3.Weight", 15u));

        ObjConfig::TierDurationSec[1]         = std::min<uint32>(7200u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier1.DurationSec", 480u));
        ObjConfig::TierDurationSec[2]         = std::min<uint32>(7200u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier2.DurationSec", 600u));
        ObjConfig::TierDurationSec[3]         = std::min<uint32>(7200u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier3.DurationSec", 900u));

        ObjConfig::TierDmgPct[1]              = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier1.DmgPct", 10u), 0u, 200u);
        ObjConfig::TierRedPct[1]              = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier1.RedPct", 15u), 0u, 80u);
        ObjConfig::TierDmgPct[2]              = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier2.DmgPct", 20u), 0u, 200u);
        ObjConfig::TierRedPct[2]              = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier2.RedPct", 30u), 0u, 80u);
        ObjConfig::TierDmgPct[3]              = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier3.DmgPct", 35u), 0u, 200u);
        ObjConfig::TierRedPct[3]              = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier3.RedPct", 45u), 0u, 80u);

        ObjConfig::TierRank[1]                = std::min<uint32>(4u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier1.Rank", 1u));
        ObjConfig::TierRank[2]                = std::min<uint32>(4u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier2.Rank", 2u));
        ObjConfig::TierRank[3]                = std::min<uint32>(4u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier3.Rank", 3u));
        ObjConfig::TierEscortRank[1]          = std::min<uint32>(4u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier1.EscortRank", 0u));
        ObjConfig::TierEscortRank[2]          = std::min<uint32>(4u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier2.EscortRank", 1u));
        ObjConfig::TierEscortRank[3]          = std::min<uint32>(4u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Tier3.EscortRank", 1u));
        ObjConfig::TierHealthMod[1]           = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Tier1.HealthMod", 1.5f), 0.5f, 50.0f);
        ObjConfig::TierHealthMod[2]           = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Tier2.HealthMod", 2.5f), 0.5f, 50.0f);
        ObjConfig::TierHealthMod[3]           = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Tier3.HealthMod", 4.0f), 0.5f, 50.0f);
        ObjConfig::TierDamageMod[1]           = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Tier1.DamageMod", 1.15f), 0.25f, 10.0f);
        ObjConfig::TierDamageMod[2]           = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Tier2.DamageMod", 1.35f), 0.25f, 10.0f);
        ObjConfig::TierDamageMod[3]           = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Tier3.DamageMod", 1.65f), 0.25f, 10.0f);

        ObjConfig::TierGold[1]                = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier1.Gold", 35u));
        ObjConfig::TierEmblems[1]             = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier1.Emblems", 1u));
        ObjConfig::TierGold[2]                = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier2.Gold", 65u));
        ObjConfig::TierEmblems[2]             = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier2.Emblems", 3u));
        ObjConfig::TierGold[3]                = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier3.Gold", 120u));
        ObjConfig::TierEmblems[3]             = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier3.Emblems", 5u));

        ObjConfig::BountyAffixesEnable        = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.Affixes.Enable", true);
        ObjConfig::BountyAffixesCount         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Count", 1u), 0u, 2u);
        ObjConfig::BountyAffixesPoolMask      = ParseBountyAffixPool(sConfigMgr->GetOption<std::string>("GlobalScalingObjectives.Bounty.Affixes.Pool", "all"));
        ObjConfig::BountyAffixRewardBonusPct  = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.RewardBonusPct", 25u), 0u, 200u);
        ObjConfig::BountyAffixBonusEmblems    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.BonusEmblems", 1u), 0u, 20u);

        ObjConfig::AffixDispelReapplyDelayMs         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.DispelReapplyDelayMs", 20000u), 0u, 120000u);

        ObjConfig::AffixThornguardDamageRedPct       = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Thornguard.DamageRedPct", 10u), 0u, 50u);
        ObjConfig::AffixThornguardReflectPct         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Thornguard.ReflectPct", 5u), 0u, 100u);
        ObjConfig::AffixThornguardReflectCapPctHP    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Thornguard.ReflectCapPctHP", 5u), 0u, 50u);

        ObjConfig::AffixShadowveilDurationMs         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Shadowveil.DurationMs", 3500u), 500u, 30000u);
        ObjConfig::AffixShadowveilCooldownMs         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Shadowveil.CooldownMs", 7000u), 1500u, 60000u);
        ObjConfig::AffixShadowveilDamageRedPct       = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Shadowveil.DamageRedPct", 35u), 0u, 80u);
        ObjConfig::AffixShadowveilSpellReflectPct    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Shadowveil.SpellReflectPct", 5u), 0u, 100u);
        ObjConfig::AffixShadowveilReflectCapPctHP    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Shadowveil.ReflectCapPctHP", 5u), 0u, 50u);
        ObjConfig::AffixShadowveilLashPctHP          = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Shadowveil.LashPctHP", 5.0f), 0.0f, 30.0f);

        ObjConfig::AffixFrostbornPulsePctHP          = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Frostborn.PulsePctHP", 5.0f), 0.0f, 30.0f);
        ObjConfig::AffixFrostbornCastSlowPct         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Frostborn.CastSlowPct", 35u), 0u, 90u);
        ObjConfig::AffixFrostbornCastSlowDurationMs  = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Frostborn.CastSlowDurationMs", 5000u), 0u, 30000u);

        ObjConfig::AffixStormcallerCharges           = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Stormcaller.Charges", 9u), 1u, 20u);
        ObjConfig::AffixStormcallerDischargePctHP    = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Stormcaller.DischargePctHP", 8.0f), 0.0f, 40.0f);
        ObjConfig::AffixStormcallerDischargeRadius   = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Stormcaller.DischargeRadius", 20.0f), 5.0f, 50.0f);
        ObjConfig::AffixStormcallerKnockbackYards    = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Stormcaller.KnockbackYards", 20.0f), 0.0f, 50.0f);
        ObjConfig::AffixStormcallerReapplyDelayMs    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Stormcaller.ReapplyDelayMs", 8000u), 0u, 120000u);

        ObjConfig::AffixVenomousSplashPctHP          = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Venomous.SplashPctHP", 3.0f), 0.0f, 25.0f);
        ObjConfig::AffixVenomousPoisonPctPerStack    = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Venomous.PoisonPctPerStack", 1.5f), 0.0f, 15.0f);
        ObjConfig::AffixVenomousMaxStacks            = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Venomous.MaxStacks", 5u), 0u, 15u);
        ObjConfig::AffixVenomousPoisonDurationMs     = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Venomous.PoisonDurationMs", 10000u), 0u, 60000u);
        ObjConfig::AffixVenomousArmorRedPct          = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Venomous.ArmorRedPct", 20u), 0u, 80u);
        ObjConfig::AffixVenomousArmorRedDurationMs   = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Venomous.ArmorRedDurationMs", 8000u), 0u, 60000u);

        ObjConfig::AffixFlameboundNovaPctHP          = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Flamebound.NovaPctHP", 6.0f), 0.0f, 30.0f);
        ObjConfig::AffixFlameboundBurnPctPerTick     = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Flamebound.BurnPctPerTick", 3.0f), 0.0f, 20.0f);
        ObjConfig::AffixFlameboundBurnDurationMs     = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Flamebound.BurnDurationMs", 6000u), 0u, 30000u);

        ObjConfig::AffixArcaneboundExplosionPctHP    = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Arcanebound.ExplosionPctHP", 5.0f), 0.0f, 30.0f);
        ObjConfig::AffixArcaneboundExplosionRadius   = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Arcanebound.ExplosionRadius", 20.0f), 5.0f, 50.0f);
        ObjConfig::AffixArcaneboundManaCostPct       = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Arcanebound.ManaCostPct", 100u), 0u, 500u);
        ObjConfig::AffixArcaneboundManaCostDurationMs = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Arcanebound.ManaCostDurationMs", 5000u), 0u, 30000u);

        ObjConfig::AffixTidecallerTotemCooldownMs    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Tidecaller.TotemCooldownMs", 20000u), 5000u, 120000u);
        ObjConfig::AffixTidecallerTotemDurationMs    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Tidecaller.TotemDurationMs", 15000u), 3000u, 60000u);
        ObjConfig::AffixTidecallerTotemHpPct         = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Tidecaller.TotemHpPct", 10u), 1u, 100u);
        ObjConfig::AffixTidecallerPulseIntervalMs    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.Affixes.Tidecaller.PulseIntervalMs", 3000u), 1000u, 15000u);
        ObjConfig::AffixTidecallerHealPct            = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Tidecaller.HealPct", 3.0f), 0.1f, 25.0f);
        ObjConfig::AffixTidecallerHealRadius         = std::clamp(sConfigMgr->GetOption<float>("GlobalScalingObjectives.Bounty.Affixes.Tidecaller.HealRadius", 40.0f), 10.0f, 100.0f);

        ObjConfig::DungeonEnable              = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Dungeon.Enable", true);
        ObjConfig::DungeonTrashCount          = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Dungeon.TrashCount", 20u), 0u, 150u);
        ObjConfig::DungeonBossCount           = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Dungeon.BossCount", 2u), 1u, 20u);
        ObjConfig::RaidEnable                 = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Raid.Enable", true);
        ObjConfig::RaidTrashCount             = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Raid.TrashCount", 0u), 0u, 200u);
        ObjConfig::RaidBossCount              = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Raid.BossCount", 3u), 1u, 20u);
        ObjConfig::DailyEnable                = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Daily.Enable", true);
        ObjConfig::DailyCount                 = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Daily.Count", 3u), 1u, 3u);

        ObjConfig::EmblemItemId               = sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.EmblemItemId", 0u);
        ObjConfig::CustomRewardItemId         = std::min<uint32>(999999u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.CustomItem.Id", 0u));
        ObjConfig::CustomRewardItemCount      = std::min<uint32>(100u,    sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.CustomItem.Count", 1u));
        ObjConfig::CustomRewardItemChancePct  = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.CustomItem.ChancePct", 100u), 1u, 100u);
        ObjConfig::CustomRewardItemMode       = std::min<uint32>(1u,      sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.CustomItem.Mode", 0u));
        ObjConfig::CustomRewardItemScope      = std::min<uint32>(5u,      sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.CustomItem.Scope", 0u));
        ObjConfig::RewardXPEnable             = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Rewards.XP.Enable", true);
        ObjConfig::ZoneGold                   = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Zone.Gold", 25u));
        ObjConfig::ZoneEmblems                = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Zone.Emblems", 1u));
        ObjConfig::DungeonGold                = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Dungeon.Gold", 60u));
        ObjConfig::DungeonEmblems             = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Dungeon.Emblems", 3u));
        ObjConfig::RaidGold                   = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Raid.Gold", 120u));
        ObjConfig::RaidEmblems                = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Raid.Emblems", 5u));
        ObjConfig::DailyGold                  = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Daily.Gold", 50u));
        ObjConfig::DailyEmblems               = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Daily.Emblems", 2u));

        ObjConfig::ZoneXpPct                  = std::min<uint32>(1000u,  sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Zone.XPPct", 100u));
        ObjConfig::TierXpPct[1]               = std::min<uint32>(1000u,  sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier1.XPPct", 100u));
        ObjConfig::TierXpPct[2]               = std::min<uint32>(1000u,  sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier2.XPPct", 150u));
        ObjConfig::TierXpPct[3]               = std::min<uint32>(1000u,  sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Tier3.XPPct", 225u));
        ObjConfig::DungeonXpPct               = std::min<uint32>(1000u,  sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Dungeon.XPPct", 150u));
        ObjConfig::RaidXpPct                  = std::min<uint32>(1000u,  sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Raid.XPPct", 250u));
        ObjConfig::DailyXpPct                 = std::min<uint32>(1000u,  sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Daily.XPPct", 125u));
        ObjConfig::KillStreakXpPct            = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.XP.KillStreakPct", 5u));
        ObjConfig::BountyKillXpPct            = std::min<uint32>(500u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.XP.BountyKillPct", 50u));
        ObjConfig::XpBuffPct                  = std::min<uint32>(200u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.XP.BuffPct", 15u));
        ObjConfig::XpBuffDurationSec          = std::min<uint32>(3600u,  sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.XP.BuffDurSec", 600u));

        ObjConfig::StreakEnable               = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Streak.Enable", true);
        ObjConfig::StreakBonusPct             = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Streak.BonusPct", 10u), 0u, 100u);
        ObjConfig::StreakMax                  = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Streak.Max", 5u), 1u, 20u);

        ObjConfig::ExcludedMaps               = ParseUInt32Set(sConfigMgr->GetOption<std::string>("GlobalScalingObjectives.ExcludedMaps", ""));
        ObjConfig::ExcludedZones              = ParseUInt32Set(sConfigMgr->GetOption<std::string>("GlobalScalingObjectives.ExcludedZones", "12,14,1,85,141,215,3430,3524,1519,1537,1637,1638,1657,1497,3487,3557,3703,4395"));
    }

    if (reload)
    {
        LoadAllBountyPresetsFromDisk();
        BroadcastAddonConfigToAll();
    }

    LOG_INFO("module", "[GlobalScalingObjectives] Config loaded (reload={}).", reload);
}

void Global_Scaling_Objectives_WorldScript::OnStartup()
{
    ObjConfig::WorldStarted.store(true, std::memory_order_release);
    BuildCarrierPoolsInRAM();
    LoadAllBountyPresetsFromDisk();
}

//==================================================================================================
// CreatureScript & UnitScript
//==================================================================================================

namespace
{
    thread_local bool s_syncingSharedHp = false;
    thread_local bool s_inAffixReflect  = false;

    struct ScopedBoolGuard
    {
        explicit ScopedBoolGuard(bool& flag) : _flag(flag) { _flag = true; }
        ~ScopedBoolGuard() { _flag = false; }
        bool& _flag;
    };
    using SharedHpRecursionGuard = ScopedBoolGuard;
}

void Global_Scaling_Objectives_CreatureScript::OnCreatureRemoveWorld(Creature* creature)
{
    if (!creature)
        return;

    uint64 raw = creature->GetGUID().GetRawValue();
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::EscortToBossGuid.erase(raw);

        auto itC = ObjConfig::CreatureToCouncilId.find(raw);
        if (itC != ObjConfig::CreatureToCouncilId.end())
        {
            uint64 cId = itC->second;
            ObjConfig::CreatureToCouncilId.erase(itC);
            auto itGrp = ObjConfig::CouncilGroups.find(cId);
            if (itGrp != ObjConfig::CouncilGroups.end())
            {
                auto& vec = itGrp->second.BossGuids;
                vec.erase(std::remove(vec.begin(), vec.end(), creature->GetGUID()), vec.end());
                if (vec.empty())
                {
                    for (ObjectGuid const& eg : itGrp->second.EscortGuids)
                        ObjConfig::EscortToBossGuid.erase(eg.GetRawValue());
                    ObjConfig::CouncilGroups.erase(itGrp);
                }
            }
        }

        auto it = ObjConfig::ActiveBounties.find(raw);
        if (it != ObjConfig::ActiveBounties.end())
        {
            for (ObjectGuid const& eg : it->second.EscortGuids)
                ObjConfig::EscortToBossGuid.erase(eg.GetRawValue());
            ObjConfig::ActiveBounties.erase(it);
        }
    }

    // Releases leased RAM carrier template cleanly only when the last corpse/unit leaves the world
    ReleaseCarrierByGuid(raw);
}

void Global_Scaling_Objectives_UnitScript::OnUnitEnterCombat(Unit* unit, Unit* victim)
{
    if (!unit)
        return;

    Creature* creature = unit->ToCreature();
    if (!creature || !creature->IsInWorld())
        return;

    uint64 raw = creature->GetGUID().GetRawValue();
    Map* map = creature->FindMap();
    if (!map)
        return;

    // If an escort is pulled first by a player/bot/pet, rally its boss (and full council)!
    ObjectGuid linkedBoss;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto itEsc = ObjConfig::EscortToBossGuid.find(raw);
        if (itEsc != ObjConfig::EscortToBossGuid.end())
            linkedBoss = itEsc->second;
    }
    if (linkedBoss && victim && IsPlayerOwnedOrControlled(victim))
    {
        if (Creature* boss = map->GetCreature(linkedBoss))
            if (boss->IsAlive() && !boss->IsInCombat() && boss->AI())
                boss->AI()->AttackStart(victim);
        return;
    }

    // Check if this creature is an active Bounty / Council member
    bool isBounty = false;
    uint8 bossTier = 1;
    uint32 soundId = 0, shakeId = 0, weatherType = 0;
    float weatherGrade = 0.0f;
    std::string yellAggro;
    std::vector<ObjectGuid> escorts;
    std::vector<ObjectGuid> councilPartners;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto it = ObjConfig::ActiveBounties.find(raw);
        if (it != ObjConfig::ActiveBounties.end())
        {
            isBounty     = true;
            bossTier     = it->second.Tier;
            soundId      = it->second.AggroSound;
            shakeId      = it->second.CameraShake;
            weatherType  = it->second.WeatherType;
            weatherGrade = it->second.WeatherGrade;
            if (weatherType > 0)
                it->second.WeatherActive = true;
            yellAggro    = it->second.YellAggro;
            escorts      = it->second.EscortGuids;

            if (it->second.CouncilGroupId != 0)
            {
                auto itGrp = ObjConfig::CouncilGroups.find(it->second.CouncilGroupId);
                if (itGrp != ObjConfig::CouncilGroups.end())
                {
                    councilPartners = itGrp->second.BossGuids;
                    if (escorts.empty())
                        escorts = itGrp->second.EscortGuids;
                }
            }
        }
    }

    if (!isBounty)
        return;

    if (soundId > 0)
        creature->PlayDirectSound(soundId);
    if (!yellAggro.empty())
        creature->Yell(yellAggro, LANG_UNIVERSAL);

    if (victim && IsPlayerOwnedOrControlled(victim))
    {
        for (ObjectGuid const& pg : councilPartners)
        {
            if (pg == creature->GetGUID())
                continue;
            if (Creature* partner = map->GetCreature(pg))
                if (partner->IsAlive() && !partner->IsInCombat() && partner->AI())
                    partner->AI()->AttackStart(victim);
        }

        for (ObjectGuid const& eg : escorts)
            if (Creature* esc = map->GetCreature(eg))
                if (esc->IsAlive() && !esc->IsInCombat() && esc->AI())
                    esc->AI()->AttackStart(victim);
    }

    TriggerBossCameraShakeForNearby(creature, map, shakeId, bossTier, 2u, 1.0f);

    if (weatherType > 0)
    {
        float wRadius = 120.0f;
        {
            std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
            wRadius = static_cast<float>(ObjConfig::BountyWeatherRadius);
        }
        auto const& players = map->GetPlayers();
        for (auto itr = players.begin(); itr != players.end(); ++itr)
        {
            Player* p = itr->GetSource();
            if (!p || !p->GetSession() || IsLikelyBotPlayer(p) || !creature->IsWithinDistInMap(p, wRadius))
                continue;
            StartPlayerWeatherFadeIn(p, weatherType, weatherGrade, raw);
        }
    }
}

static void ApplyBountyMaxHitCapUInt(Unit const* attacker, Unit const* victim, uint32& damage)
{
    if (!attacker || !victim || attacker == victim || damage == 0u)
        return;

    if (!attacker->IsCreature() || !IsPlayerOwnedOrControlled(victim) ||
        !IsTrackedSummonedCarrier(attacker->GetGUID().GetRawValue()))
        return;

    uint32 maxHitPct = 0u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        maxHitPct = (ObjConfig::Enable && ObjConfig::BountyEnable) ? ObjConfig::BountyMaxHitPctHP : 0u;
    }

    if (maxHitPct == 0u)
        return;

    uint32 maxAllowed = std::max<uint32>(1u, static_cast<uint32>(
        static_cast<double>(victim->GetMaxHealth()) * (static_cast<double>(maxHitPct) / 100.0)));
    if (damage > maxAllowed)
        damage = maxAllowed;
}

void Global_Scaling_Objectives_UnitScript::OnDamage(Unit* attacker, Unit* victim, uint32& damage)
{
    if (!victim || damage == 0 || s_syncingSharedHp)
        return;

    // Final post-scaling safety ceiling on spawned bounties/escorts
    ApplyBountyMaxHitCapUInt(attacker, victim, damage);

    Creature* cVic = victim->ToCreature();

    if (!cVic || !cVic->IsInWorld() || !cVic->IsAlive())
        return;

    // Wild world mobs must never damage or kill spawned bounties/escorts
    if (attacker && attacker != victim && attacker->IsCreature() && !IsPlayerOwnedOrControlled(attacker) &&
        IsTrackedSummonedCarrier(cVic->GetGUID().GetRawValue()))
    {
        damage = 0;
        if (Creature* cAtt = attacker->ToCreature())
        {
            cAtt->CombatStop(true);
            cAtt->GetThreatMgr().ResetAllThreat();
        }
        if (!cVic->GetVictim() || !IsPlayerOwnedOrControlled(cVic->GetVictim()))
            cVic->CombatStop(true);
        return;
    }

    uint64 raw = cVic->GetGUID().GetRawValue();
    std::vector<ObjectGuid> partners;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto itC = ObjConfig::CreatureToCouncilId.find(raw);
        if (itC == ObjConfig::CreatureToCouncilId.end())
            return;
        auto itGrp = ObjConfig::CouncilGroups.find(itC->second);
        if (itGrp == ObjConfig::CouncilGroups.end() || !itGrp->second.SharedHealth)
            return;
        partners = itGrp->second.BossGuids;
    }

    if (partners.size() <= 1u)
        return;

    Map* map = cVic->FindMap();
    if (!map)
        return;

    uint32 curHp = cVic->GetHealth();
    uint32 maxHp = std::max<uint32>(1u, cVic->GetMaxHealth());
    bool lethal  = (damage >= curHp);
    double targetPct = lethal ? 0.0 : (static_cast<double>(curHp - damage) / static_cast<double>(maxHp));

    SharedHpRecursionGuard guard(s_syncingSharedHp);
    Unit* killerUnit = attacker ? attacker : victim;

    for (ObjectGuid const& pg : partners)
    {
        if (pg == cVic->GetGUID())
            continue;
        Creature* partner = map->GetCreature(pg);
        if (!partner || !partner->IsInWorld() || !partner->IsAlive() || partner->isDead())
            continue;

        if (lethal)
        {
            Unit::DealDamage(killerUnit, partner, partner->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr, false);
        }
        else
        {
            uint32 pMax = std::max<uint32>(1u, partner->GetMaxHealth());
            uint32 desiredHp = std::max<uint32>(1u, static_cast<uint32>(std::round(static_cast<double>(pMax) * targetPct)));
            if (desiredHp < partner->GetHealth())
                partner->SetHealth(desiredHp);
        }
    }
}

void Global_Scaling_Objectives_UnitScript::OnUnitDeath(Unit* unit, Unit* killer)
{
    if (!unit)
        return;

    Creature* killed = unit->ToCreature();
    if (!killed || !killed->IsInWorld())
        return;

    CreatureTemplate const* cInfo = killed->GetCreatureTemplate();
    if (!cInfo || killed->IsCritter() || killed->IsTrigger() || ((cInfo->flags_extra & 0x00000080) != 0))
        return;
    if (killed->IsPet() || killed->IsGuardian() || IsPlayerOwnedOrControlled(killed))
        return;
    if (IsFriendlyOrCityNPC(killed, cInfo))
        return;

    Map* map = killed->FindMap();
    if (!map)
        return;

    // Extract active bounty & council data
    uint64 killedGuidRaw = killed->GetGUID().GetRawValue();
    bool wasBounty = false;
    uint8 killedTier = 1;
    uint8 killedAffixMask = 0;
    uint32 killedShakeId = 0;
    bool killedHadWeather = false;
    uint64 councilId = 0;
    bool councilShared = false;
    std::string deathYell;
    std::string killedPresetId;
    std::string councilDisplayName;
    std::vector<ObjConfig::BountyDonorLootDef> donorLoot;
    std::vector<ObjConfig::BountyBonusItemDef> bonusItems;
    std::vector<ObjectGuid> councilPartnersSnapshot;
    ObjectGuid tideTotemToDespawn;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::EscortToBossGuid.erase(killedGuidRaw);
        auto it = ObjConfig::ActiveBounties.find(killedGuidRaw);
        if (it != ObjConfig::ActiveBounties.end())
        {
            wasBounty          = true;
            killedTier         = it->second.Tier;
            killedAffixMask    = it->second.AffixMask;
            killedPresetId     = it->second.PresetId;
            killedShakeId      = it->second.CameraShake;
            killedHadWeather   = it->second.WeatherActive || (it->second.WeatherType > 0);
            deathYell          = it->second.YellDeath;
            donorLoot          = std::move(it->second.DonorLoot);
            bonusItems         = std::move(it->second.BonusItems);
            councilId          = it->second.CouncilGroupId;
            tideTotemToDespawn = it->second.TideTotemGuid;
            for (ObjectGuid const& eg : it->second.EscortGuids)
                ObjConfig::EscortToBossGuid.erase(eg.GetRawValue());
            ObjConfig::ActiveBounties.erase(it);
        }

        if (councilId != 0)
        {
            ObjConfig::CreatureToCouncilId.erase(killedGuidRaw);
            auto itGrp = ObjConfig::CouncilGroups.find(councilId);
            if (itGrp != ObjConfig::CouncilGroups.end())
            {
                councilShared           = itGrp->second.SharedHealth;
                killedTier              = itGrp->second.Tier;
                killedAffixMask         = itGrp->second.AffixMask;
                if (!itGrp->second.PresetId.empty())
                    killedPresetId      = itGrp->second.PresetId;
                councilDisplayName      = itGrp->second.DisplayName;
                councilPartnersSnapshot = itGrp->second.BossGuids;
                if (!itGrp->second.DonorLoot.empty())
                    donorLoot = itGrp->second.DonorLoot;
                if (!itGrp->second.BonusItems.empty())
                    bonusItems = itGrp->second.BonusItems;
            }
        }
    }

    if (tideTotemToDespawn)
    {
        if (Creature* totem = map->GetCreature(tideTotemToDespawn))
        {
            if (totem->IsInWorld())
                totem->DespawnOrUnsummon();
        }
        else
        {
            ReleaseCarrierByGuid(tideTotemToDespawn.GetRawValue());
        }
    }

    if (wasBounty)
    {
        if (!deathYell.empty())
            killed->Yell(deathYell, LANG_UNIVERSAL);
        if (killedHadWeather)
            FadeOutBossWeatherForNearby(map, killedGuidRaw);
        TriggerBossCameraShakeForNearby(killed, map, killedShakeId, killedTier, 8u, 0.85f);
    }

    // If SharedHealth council died via GM .die (bypassing OnDamage), finish remaining partners cleanly
    if (councilId != 0 && councilShared && !s_syncingSharedHp)
    {
        SharedHpRecursionGuard guard(s_syncingSharedHp);
        Unit* killerUnit = killer ? killer : killed;
        for (ObjectGuid const& pg : councilPartnersSnapshot)
        {
            if (pg == killed->GetGUID())
                continue;
            if (Creature* partner = map->GetCreature(pg))
                if (partner->IsInWorld() && partner->IsAlive() && !partner->isDead())
                    Unit::DealDamage(killerUnit, partner, partner->GetHealth(), nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr, false);
        }
    }

    // Check remaining alive council bosses
    Creature* nextAliveCouncilBoss = nullptr;
    uint8 aliveCouncilRemaining = 0;
    if (councilId != 0)
    {
        for (ObjectGuid const& pg : councilPartnersSnapshot)
        {
            if (pg == killed->GetGUID())
                continue;
            if (Creature* partner = map->GetCreature(pg))
            {
                if (partner->IsInWorld() && partner->IsAlive() && !partner->isDead())
                {
                    ++aliveCouncilRemaining;
                    if (!nextAliveCouncilBoss)
                        nextAliveCouncilBoss = partner;
                }
            }
        }
    }

    bool shouldGrantBountyReward = wasBounty;
    if (councilId != 0)
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto itGrp = ObjConfig::CouncilGroups.find(councilId);
        if (itGrp == ObjConfig::CouncilGroups.end())
        {
            shouldGrantBountyReward = false;
        }
        else if (aliveCouncilRemaining > 0 && !councilShared)
        {
            shouldGrantBountyReward = false;
        }
        else if (itGrp->second.Rewarded)
        {
            shouldGrantBountyReward = false;
        }
        else
        {
            itGrp->second.Rewarded = true;
            shouldGrantBountyReward = true;
        }

        if (aliveCouncilRemaining == 0 && itGrp != ObjConfig::CouncilGroups.end())
        {
            for (ObjectGuid const& eg : itGrp->second.EscortGuids)
                ObjConfig::EscortToBossGuid.erase(eg.GetRawValue());
            ObjConfig::CouncilGroups.erase(itGrp);
        }
    }

    bool modOn = false, zoneOn = false, bountyOn = false, dunOn = false, raidOn = false, dailyOn = false, autoGen = true;
    uint32 zoneGold = 25, zoneEmb = 1, dunGold = 60, dunEmb = 3, raidGold = 120, raidEmb = 5;
    uint32 zoneXp = 100, dunXp = 150, raidXp = 250;
    uint32 tierGold[4] = { 0, 35, 65, 120 };
    uint32 tierEmb[4]  = { 0, 1, 3, 5 };
    uint32 tierXp[4]   = { 0, 100, 150, 225 };
    uint32 afxBonusPct = 25, afxBonusEmb = 1;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn       = ObjConfig::Enable && (ObjConfig::ExcludedMaps.count(map->GetId()) == 0);
        zoneOn      = ObjConfig::ZoneEnable;
        bountyOn    = ObjConfig::BountyEnable;
        dunOn       = ObjConfig::DungeonEnable;
        raidOn      = ObjConfig::RaidEnable;
        dailyOn     = ObjConfig::DailyEnable;
        autoGen     = ObjConfig::AutoGenerateOnEnter;
        zoneGold    = ObjConfig::ZoneGold;
        zoneEmb     = ObjConfig::ZoneEmblems;
        dunGold     = ObjConfig::DungeonGold;
        dunEmb      = ObjConfig::DungeonEmblems;
        raidGold    = ObjConfig::RaidGold;
        raidEmb     = ObjConfig::RaidEmblems;
        zoneXp      = ObjConfig::ZoneXpPct;
        dunXp       = ObjConfig::DungeonXpPct;
        raidXp      = ObjConfig::RaidXpPct;
        for (int i = 1; i <= 3; ++i) { tierGold[i] = ObjConfig::TierGold[i]; tierEmb[i] = ObjConfig::TierEmblems[i]; tierXp[i] = ObjConfig::TierXpPct[i]; }
        afxBonusPct = ObjConfig::BountyAffixRewardBonusPct;
        afxBonusEmb = ObjConfig::BountyAffixBonusEmblems;
    }

    if (!modOn)
        return;

    Player* killerPlayer = nullptr;
    if (killer)
    {
        killerPlayer = killer->ToPlayer();
        if (!killerPlayer)
            if (Unit* owner = killer->GetCharmerOrOwner())
                killerPlayer = owner->ToPlayer();
    }

    Group const* killerGroup = killerPlayer ? killerPlayer->GetGroup() : nullptr;

    bool isDun = false, isRaid = false, isBG = false;
    GetMapEnv(map, isDun, isRaid, isBG);
    if (isBG)
        return;

    bool isBoss = IsBossCreature(killed, cInfo);
    bool isEliteOrRare = IsEliteOrRareCreature(killed, cInfo);
    uint32 killedType = cInfo->type;
    uint32 mapId = map->GetId();
    uint32 instId = map->GetInstanceId();

    auto const& players = map->GetPlayers();
    for (auto itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* player = itr->GetSource();
        if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
            continue;

        bool credited = (player == killerPlayer) ||
                        (killerGroup && player->GetGroup() == killerGroup && killed->IsWithinDistInMap(player, 100.0f));
        if (!credited)
            continue;

        uint64 pGuid = player->GetGUID().GetRawValue();

        // 1. Overworld Zone Objective
        if (!isDun && !isRaid && zoneOn)
        {
            bool needsStart = false;
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto const& z = ObjConfig::PlayerStates[pGuid].Zone;
                if (!z.Active || z.Completed || z.MapId != mapId || z.ZoneId != player->GetZoneId())
                    needsStart = autoGen;
            }
            if (needsStart)
                TryStartZoneObjectiveForPlayer(player, false);

            bool zoneCompletedNow = false;
            std::string zoneTitle;
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto& z = ObjConfig::PlayerStates[pGuid].Zone;
                if (z.Active && !z.Completed && z.MapId == mapId && z.ZoneId == player->GetZoneId())
                {
                    if (!z.EliteOnly || isEliteOrRare)
                    {
                        ++z.Progress;
                        if (z.Progress >= z.Goal)
                        {
                            z.Progress = z.Goal;
                            z.Completed = true;
                            zoneCompletedNow = true;
                            zoneTitle = z.Title;
                        }
                    }
                }
            }

            if (zoneCompletedNow)
            {
                AwardObjectiveCompletion(player, "Zone Objective", zoneTitle, zoneGold, zoneEmb, 1, 1.0f, 0, zoneXp);
                AdvanceDailyContracts(player, ObjConfig::DAILY_COMPLETE_ZONE);
            }
        }

        // 2. Wanted Bounty Hunt & Multi-Boss Councils
        if (bountyOn && wasBounty)
        {
            if (councilId != 0 && aliveCouncilRemaining > 0 && !councilShared && nextAliveCouncilBoss)
            {
                bool updatedCouncil = false;
                {
                    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                    auto& b = ObjConfig::PlayerStates[pGuid].Bounty;
                    if (b.Active && b.CouncilGroupId == councilId)
                    {
                        b.TargetGuid   = nextAliveCouncilBoss->GetGUID();
                        b.TargetName   = nextAliveCouncilBoss->GetName();
                        b.CouncilAlive = aliveCouncilRemaining;
                        updatedCouncil = true;
                    }
                }
                if (updatedCouncil && IsChatAnnounceEnabled() && player->GetSession())
                {
                    ChatHandler(player->GetSession()).PSendSysMessage(
                        "|cff33ccff[Objectives]|r Council member |cffffaa33{}|r defeated ({} remaining)!",
                        killed->GetName(), static_cast<uint32>(aliveCouncilRemaining));
                }
            }
            else if (shouldGrantBountyReward)
            {
                bool matchedPlayerBounty = false;
                std::string bountyName = councilDisplayName.empty() ? killed->GetName() : councilDisplayName;
                {
                    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                    auto& b = ObjConfig::PlayerStates[pGuid].Bounty;
                    bool sameTarget = (b.TargetGuid == killed->GetGUID()) || (councilId != 0 && b.CouncilGroupId == councilId);
                    if (b.Active && sameTarget)
                    {
                        matchedPlayerBounty = true;
                        if (councilDisplayName.empty())
                            bountyName = b.TargetName;
                        b = ObjConfig::BountyState{};
                    }
                }

                if (matchedPlayerBounty || killedTier >= 2)
                {
                    uint8 tIdx = std::clamp<uint8>(killedTier, 1, 3);
                    uint32 afxCnt = CountBountyAffixBits(killedAffixMask);
                    float extraMult = 1.0f + (static_cast<float>(afxCnt * afxBonusPct) / 100.0f);
                    uint32 finalEmb = tierEmb[tIdx] + ((afxCnt >= 2u) ? afxBonusEmb : 0u);
                    std::string labelName = bountyName;
                    if (afxCnt > 0)
                        labelName += " [" + FormatBountyAffixNames(killedAffixMask) + "]";

                    std::string kindLbl = std::string("T") + std::to_string(static_cast<uint32>(tIdx)) + " " + GetTierLabel(tIdx);
                    AwardObjectiveCompletion(player, kindLbl.c_str(), labelName, tierGold[tIdx], finalEmb, 2, extraMult, tIdx, tierXp[tIdx]);
                    if (IsAddonSubscriber(player))
                    {
                        std::ostringstream bOss;
                        bOss << "BESTIARY|" << SanitizePipeText(killedPresetId, 48u) << "|" << static_cast<uint32>(tIdx)
                             << "|" << SanitizePipeText(bountyName, 56u);
                        SendAddonPacket(player, bOss.str());
                    }
                    GrantBountyDonorAndBonusLoot(player, donorLoot, bonusItems, tIdx);
                    AdvanceDailyContracts(player, ObjConfig::DAILY_COMPLETE_BOUNTY);
                }
            }
        }

        // 3. Dungeon / Raid Instance Objective
        if ((isDun && dunOn) || (isRaid && raidOn))
        {
            TryStartInstanceObjectiveForPlayer(player);

            bool instCompletedNow = false;
            bool wasRaid = isRaid;
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto& st = ObjConfig::PlayerStates[pGuid];
                auto& inst = st.Instance;
                if (inst.Active && !inst.Completed && inst.MapId == mapId && inst.InstanceId == instId)
                {
                    if (isBoss && !wasBounty)
                    {
                        if (inst.BossProgress < inst.BossGoal) ++inst.BossProgress;
                    }
                    else if (!wasBounty && inst.TrashProgress < inst.TrashGoal)
                    {
                        ++inst.TrashProgress;
                    }

                    if (inst.TrashProgress >= inst.TrashGoal && inst.BossProgress >= inst.BossGoal)
                    {
                        inst.Completed = true;
                        if (instId != 0) st.CompletedInstanceIds.insert(instId);
                        instCompletedNow = true;
                    }
                }
            }

            if (instCompletedNow)
                AwardObjectiveCompletion(player, wasRaid ? "Raid Objective" : "Dungeon Objective",
                    wasRaid ? "Raid Conquest" : "Dungeon Expedition",
                    wasRaid ? raidGold : dunGold, wasRaid ? raidEmb : dunEmb, wasRaid ? 5u : 3u, 1.0f, 0, wasRaid ? raidXp : dunXp);
        }

        // 4. Daily Contracts
        if (dailyOn)
        {
            AdvanceDailyContracts(player, ObjConfig::DAILY_SLAY_ANY);
            if (killedType >= 1u && killedType <= 13u) AdvanceDailyContracts(player, ObjConfig::DAILY_SLAY_TYPE, killedType);
            if (isEliteOrRare) AdvanceDailyContracts(player, ObjConfig::DAILY_SLAY_ELITES);
            if (isBoss && isDun && !wasBounty) AdvanceDailyContracts(player, ObjConfig::DAILY_DUNGEON_BOSSES);
            if (isBoss && isRaid && !wasBounty) AdvanceDailyContracts(player, ObjConfig::DAILY_RAID_BOSSES);
        }

        SendAddonObjectivesSync(player);
    }
}

static bool TryGetActiveBountyInfo(Creature const* creature, uint8& outTier, uint8& outAffixMask, bool& outShadowShroudActive, uint8* outCouncilSize = nullptr)
{
    outTier = 1;
    outAffixMask = 0;
    outShadowShroudActive = false;
    if (outCouncilSize)
        *outCouncilSize = 1;
    if (!creature)
        return false;

    uint64 nowMs = GetSteadyNowMs();
    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
    auto it = ObjConfig::ActiveBounties.find(creature->GetGUID().GetRawValue());
    if (it == ObjConfig::ActiveBounties.end())
        return false;

    outTier               = std::clamp<uint8>(it->second.Tier, 1, 3);
    outAffixMask          = it->second.AffixMask;
    outShadowShroudActive = (it->second.ShadowShroudUntilMs > nowMs);
    if (outCouncilSize)
        *outCouncilSize = std::max<uint8>(1u, it->second.CouncilSize);
    return true;
}

static bool IsUnitVenomWeakened(Unit const* unit)
{
    if (!unit)
        return false;
    uint64 nowMs = GetSteadyNowMs();
    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
    auto it = ObjConfig::UnitVenomUntilMs.find(unit->GetGUID().GetRawValue());
    if (it == ObjConfig::UnitVenomUntilMs.end())
        return false;
    if (it->second <= nowMs) { ObjConfig::UnitVenomUntilMs.erase(it); return false; }
    return true;
}

void Global_Scaling_Objectives_UnitScript::ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage)
{
    if (!target || !attacker || damage == 0 || s_inAffixReflect)
        return;

    if (Creature* cVic = target->ToCreature())
    {
        if (attacker != target && attacker->IsCreature() && !IsPlayerOwnedOrControlled(attacker) &&
            IsTrackedSummonedCarrier(cVic->GetGUID().GetRawValue()))
        {
            damage = 0;
            return;
        }
    }

    uint32 tDmg[4] = { 0, 10, 20, 35 };
    uint32 tRed[4] = { 0, 15, 30, 45 };
    bool afxOn = true;
    uint32 thornRedPct = 10u, thornReflPct = 5u, thornCapPct = 5u;
    uint32 shadowRedPct = 35u;
    uint32 venomArmorRedPct = 20u, venomArmorDurMs = 8000u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::Enable || !ObjConfig::BountyEnable)
            return;
        for (int i = 1; i <= 3; ++i) { tDmg[i] = ObjConfig::TierDmgPct[i]; tRed[i] = ObjConfig::TierRedPct[i]; }
        afxOn            = ObjConfig::BountyAffixesEnable;
        thornRedPct      = ObjConfig::AffixThornguardDamageRedPct;
        thornReflPct     = ObjConfig::AffixThornguardReflectPct;
        thornCapPct      = ObjConfig::AffixThornguardReflectCapPctHP;
        shadowRedPct     = ObjConfig::AffixShadowveilDamageRedPct;
        venomArmorRedPct = ObjConfig::AffixVenomousArmorRedPct;
        venomArmorDurMs  = ObjConfig::AffixVenomousArmorRedDurationMs;
    }

    if (afxOn && IsPlayerOwnedOrControlled(attacker) && IsUnitVenomWeakened(attacker))
        damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * 0.88));

    if (Creature* cAtt = attacker->ToCreature())
    {
        uint8 tier = 1, afxMask = 0;
        bool shroud = false;
        if (TryGetActiveBountyInfo(cAtt, tier, afxMask, shroud))
        {
            if (tDmg[tier] > 0)
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * (1.0 + static_cast<double>(tDmg[tier]) / 100.0)));

            if (afxOn && (afxMask & ObjConfig::BAFX_VENOMOUS) != 0 && IsPlayerOwnedOrControlled(target))
            {
                {
                    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                    ObjConfig::UnitVenomUntilMs[target->GetGUID().GetRawValue()] = GetSteadyNowMs() + 4000ULL;
                }
                if (venomArmorRedPct > 0u && venomArmorDurMs > 0u && target->IsAlive())
                {
                    int32 armorBp = -static_cast<int32>(std::clamp<uint32>(venomArmorRedPct, 1u, 80u));
                    cAtt->CastCustomSpell(target, 8647u, &armorBp, nullptr, nullptr, true); // Expose Armor (-X% armor)
                    if (Aura* aAur = target->GetAura(8647u, cAtt->GetGUID()))
                    {
                        aAur->SetMaxDuration(static_cast<int32>(venomArmorDurMs));
                        aAur->SetDuration(static_cast<int32>(venomArmorDurMs));
                    }
                }
            }
        }
    }

    if (Creature* cVic = target->ToCreature())
    {
        uint8 tier = 1, afxMask = 0;
        bool shroud = false;
        if (TryGetActiveBountyInfo(cVic, tier, afxMask, shroud))
        {
            uint32 thornsSpellId = GetThornsSpellForLevel(cVic->GetLevel());
            bool thornsActive = afxOn && ((afxMask & ObjConfig::BAFX_THORNGUARD) != 0) && cVic->HasAura(thornsSpellId);

            double mult = std::max(0.10, 1.0 - static_cast<double>(tRed[tier]) / 100.0);
            if (thornsActive && thornRedPct > 0u)
                mult *= std::max(0.10, 1.0 - static_cast<double>(thornRedPct) / 100.0);
            if (afxOn && shroud && shadowRedPct > 0u)
                mult *= std::max(0.10, 1.0 - static_cast<double>(shadowRedPct) / 100.0);

            if (std::abs(mult - 1.0) > 0.001)
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * mult));

            // Configurable physical melee reflect (no double-dipping via s_inAffixReflect, logged under scaled Thorns in Recount)
            if (thornsActive && thornReflPct > 0u && attacker != cVic && attacker->IsAlive() && IsPlayerOwnedOrControlled(attacker))
            {
                uint32 rawRefl = static_cast<uint32>(static_cast<double>(damage) * (static_cast<double>(thornReflPct) / 100.0));
                uint32 reflDmg = rawRefl;
                if (thornCapPct > 0u)
                {
                    uint32 capRefl = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(attacker->GetMaxHealth()) * (static_cast<double>(thornCapPct) / 100.0)));
                    reflDmg = std::min(rawRefl, capRefl);
                }
                if (reflDmg > 0u)
                {
                    ScopedBoolGuard reflGuard(s_inAffixReflect);
                    DealLoggedAffixDamage(cVic, attacker, reflDmg, SPELL_SCHOOL_MASK_NATURE, thornsSpellId);
                }
            }
        }
    }
    ApplyBountyMaxHitCapUInt(attacker, target, damage);
}

void Global_Scaling_Objectives_UnitScript::ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* spellInfo)
{
    if (!target || !attacker || damage <= 0 || s_inAffixReflect)
        return;

    uint32 tDmg[4] = { 0, 10, 20, 35 };
    uint32 tRed[4] = { 0, 15, 30, 45 };
    bool afxOn = true;
    uint32 thornRedPct = 10u;
    uint32 shadowRedPct = 35u, shadowReflPct = 5u, shadowCapPct = 5u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::Enable || !ObjConfig::BountyEnable)
            return;
        for (int i = 1; i <= 3; ++i) { tDmg[i] = ObjConfig::TierDmgPct[i]; tRed[i] = ObjConfig::TierRedPct[i]; }
        afxOn         = ObjConfig::BountyAffixesEnable;
        thornRedPct   = ObjConfig::AffixThornguardDamageRedPct;
        shadowRedPct  = ObjConfig::AffixShadowveilDamageRedPct;
        shadowReflPct = ObjConfig::AffixShadowveilSpellReflectPct;
        shadowCapPct  = ObjConfig::AffixShadowveilReflectCapPctHP;
    }

    if (afxOn && IsPlayerOwnedOrControlled(attacker) && IsUnitVenomWeakened(attacker))
        damage = std::max<int32>(1, static_cast<int32>(static_cast<double>(damage) * 0.88));

    if (Creature const* cAtt = attacker->ToCreature())
    {
        uint8 tier = 1, afxMask = 0, cSize = 1;
        bool shroud = false;
        if (TryGetActiveBountyInfo(cAtt, tier, afxMask, shroud, &cSize))
        {
            double mult = 1.0 + static_cast<double>(tDmg[tier]) / 100.0;
            if (cSize > 1u)
                mult *= std::max(0.40, 1.0 / std::pow(static_cast<double>(cSize), 0.35));
            if (std::abs(mult - 1.0) > 0.001)
                damage = static_cast<int32>(std::clamp(static_cast<double>(damage) * mult, 1.0, 2100000000.0));
        }
    }
    if (Creature* cVic = target->ToCreature())
    {
        uint8 tier = 1, afxMask = 0;
        bool shroud = false;
        if (TryGetActiveBountyInfo(cVic, tier, afxMask, shroud))
        {
            uint32 thornsSpellId = GetThornsSpellForLevel(cVic->GetLevel());
            bool thornsActive = afxOn && ((afxMask & ObjConfig::BAFX_THORNGUARD) != 0) && cVic->HasAura(thornsSpellId);

            double mult = std::max(0.10, 1.0 - static_cast<double>(tRed[tier]) / 100.0);
            if (thornsActive && thornRedPct > 0u)
                mult *= std::max(0.10, 1.0 - static_cast<double>(thornRedPct) / 100.0);
            if (afxOn && shroud && shadowRedPct > 0u)
                mult *= std::max(0.10, 1.0 - static_cast<double>(shadowRedPct) / 100.0);
            if (std::abs(mult - 1.0) > 0.001)
                damage = static_cast<int32>(std::clamp(static_cast<double>(damage) * mult, 1.0, 2100000000.0));

            // Shadowveil: configurable spell reflect during Shadow Shroud (skip pure physical melee spells to avoid overlap with Thornguard)
            bool isMagicSpell = !spellInfo || ((spellInfo->GetSchoolMask() & SPELL_SCHOOL_MASK_MAGIC) != 0);
            if (afxOn && shroud && isMagicSpell && shadowReflPct > 0u && attacker != cVic && attacker->IsAlive() && IsPlayerOwnedOrControlled(attacker))
            {
                uint32 rawRefl = static_cast<uint32>(static_cast<double>(damage) * (static_cast<double>(shadowReflPct) / 100.0));
                uint32 reflDmg = rawRefl;
                if (shadowCapPct > 0u)
                {
                    uint32 capRefl = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(attacker->GetMaxHealth()) * (static_cast<double>(shadowCapPct) / 100.0)));
                    reflDmg = std::min(rawRefl, capRefl);
                }
                if (reflDmg > 0u)
                {
                    ScopedBoolGuard reflGuard(s_inAffixReflect);
                    DealLoggedAffixDamage(cVic, attacker, reflDmg, SPELL_SCHOOL_MASK_SHADOW, 16567u);
                }
            }
        }
    }

    uint32 dmgU = static_cast<uint32>(damage);
    ApplyBountyMaxHitCapUInt(attacker, target, dmgU);
    damage = static_cast<int32>(dmgU);
}

void Global_Scaling_Objectives_UnitScript::ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* /*spellInfo*/)
{
    if (!target || !attacker || damage == 0 || s_inAffixReflect)
        return;

    uint32 tDmg[4] = { 0, 10, 20, 35 };
    uint32 tRed[4] = { 0, 15, 30, 45 };
    bool afxOn = true;
    uint32 thornRedPct = 10u, shadowRedPct = 35u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::Enable || !ObjConfig::BountyEnable)
            return;
        for (int i = 1; i <= 3; ++i) { tDmg[i] = ObjConfig::TierDmgPct[i]; tRed[i] = ObjConfig::TierRedPct[i]; }
        afxOn        = ObjConfig::BountyAffixesEnable;
        thornRedPct  = ObjConfig::AffixThornguardDamageRedPct;
        shadowRedPct = ObjConfig::AffixShadowveilDamageRedPct;
    }

    if (afxOn && IsPlayerOwnedOrControlled(attacker) && IsUnitVenomWeakened(attacker))
        damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * 0.88));

    if (Creature const* cAtt = attacker->ToCreature())
    {
        uint8 tier = 1, afxMask = 0, cSize = 1;
        bool shroud = false;
        if (TryGetActiveBountyInfo(cAtt, tier, afxMask, shroud, &cSize))
        {
            double mult = 1.0 + static_cast<double>(tDmg[tier]) / 100.0;
            if (cSize > 1u)
                mult *= std::max(0.40, 1.0 / std::pow(static_cast<double>(cSize), 0.35));
            if (std::abs(mult - 1.0) > 0.001)
                damage = static_cast<uint32>(std::clamp(static_cast<double>(damage) * mult, 1.0, 2100000000.0));
        }
    }

    if (Creature const* cVic = target->ToCreature())
    {
        uint8 tier = 1, afxMask = 0;
        bool shroud = false;
        if (TryGetActiveBountyInfo(cVic, tier, afxMask, shroud))
        {
            uint32 thornsSpellId = GetThornsSpellForLevel(cVic->GetLevel());
            bool thornsActive = afxOn && ((afxMask & ObjConfig::BAFX_THORNGUARD) != 0) && cVic->HasAura(thornsSpellId);

            double mult = std::max(0.10, 1.0 - static_cast<double>(tRed[tier]) / 100.0);
            if (thornsActive && thornRedPct > 0u)
                mult *= std::max(0.10, 1.0 - static_cast<double>(thornRedPct) / 100.0);
            if (afxOn && shroud && shadowRedPct > 0u)
                mult *= std::max(0.10, 1.0 - static_cast<double>(shadowRedPct) / 100.0);
            if (std::abs(mult - 1.0) > 0.001)
                damage = static_cast<uint32>(std::clamp(static_cast<double>(damage) * mult, 1.0, 2100000000.0));
        }
    }

    ApplyBountyMaxHitCapUInt(attacker, target, damage);
}

//==================================================================================================
// PlayerScript
//==================================================================================================

void Global_Scaling_Objectives_PlayerScript::OnPlayerLogin(Player* player)
{
    if (!player || IsLikelyBotPlayer(player))
        return;

    EnsureDailyContractsInitialized(player, false);
    SchedulePlayerRadarLoop(player);

    player->m_Events.AddEvent(new ObjCallbackEvent(
        [player]()
        {
            if (!player || !player->IsInWorld()) return;
            bool autoGen = true;
            {
                std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                autoGen = ObjConfig::Enable && ObjConfig::AutoGenerateOnEnter;
            }
            if (autoGen)
            {
                TryStartInstanceObjectiveForPlayer(player);
                TryStartZoneObjectiveForPlayer(player, false);
            }
            SendAddonAllSync(player);
        }
    ), player->m_Events.CalculateTime(1600));
}

void Global_Scaling_Objectives_PlayerScript::OnPlayerLogout(Player* player)
{
    if (!player)
        return;

    ClearPlayerBounty(player, false);

    uint64 guid = player->GetGUID().GetRawValue();
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerStates.erase(guid);
        ObjConfig::UnitVenomUntilMs.erase(guid);
        ObjConfig::UnitBurnDot.erase(guid);
        ObjConfig::UnitPoisonDot.erase(guid);
        ObjConfig::PlayerWeatherStates.erase(guid);
    }
    {
        std::lock_guard<std::mutex> lock(ObjConfig::AddonMutex);
        ObjConfig::AddonSubscribers.erase(guid);
    }
}

void Global_Scaling_Objectives_PlayerScript::OnPlayerMapChanged(Player* player)
{
    if (!player || IsLikelyBotPlayer(player))
        return;

    ClearPlayerBounty(player, false);
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerWeatherStates.erase(player->GetGUID().GetRawValue());
    }

    player->m_Events.AddEvent(new ObjCallbackEvent(
        [player]()
        {
            if (!player || !player->IsInWorld()) return;
            bool autoGen = true;
            {
                std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                autoGen = ObjConfig::Enable && ObjConfig::AutoGenerateOnEnter;
            }
            if (autoGen)
            {
                TryStartInstanceObjectiveForPlayer(player);
                TryStartZoneObjectiveForPlayer(player, false);
            }
            SendAddonObjectivesSync(player);
        }
    ), player->m_Events.CalculateTime(1400));
}

void Global_Scaling_Objectives_PlayerScript::OnPlayerUpdateZone(Player* player, uint32 /*newZone*/, uint32 /*newArea*/)
{
    if (!player || IsLikelyBotPlayer(player))
        return;

    bool autoGen = true;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        autoGen = ObjConfig::Enable && ObjConfig::AutoGenerateOnEnter;
    }

    if (autoGen)
        TryStartZoneObjectiveForPlayer(player, false);
}

void Global_Scaling_Objectives_PlayerScript::OnPlayerGiveXP(Player* player, uint32& amount, Unit* victim, uint8 /*xpSource*/)
{
    if (s_inObjectiveAwardXP || !player || amount == 0u || IsLikelyBotPlayer(player))
        return;

    bool modOn = false, xpOn = false, streakOn = false;
    uint32 killStreakPct = 0u, bountyKillPct = 0u;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn         = ObjConfig::Enable;
        xpOn          = ObjConfig::RewardXPEnable;
        streakOn      = ObjConfig::StreakEnable;
        killStreakPct = ObjConfig::KillStreakXpPct;
        bountyKillPct = ObjConfig::BountyKillXpPct;
    }

    if (!modOn || !xpOn)
        return;

    uint32 totalBonusPct = 0u;
    uint64 nowMs = GetSteadyNowMs();

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto itP = ObjConfig::PlayerStates.find(player->GetGUID().GetRawValue());
        if (itP != ObjConfig::PlayerStates.end())
        {
            auto const& st = itP->second;
            // 1. Temporary Objectives XP Buff (applies to kills, quests & exploration while active)
            if (st.XpBuffExpireMs > nowMs && st.XpBuffPct > 0u)
                totalBonusPct += st.XpBuffPct;

            // 2. Passive Streak Kill XP (+KillStreakXpPct% per active Streak stack on creature kills)
            if (victim && streakOn && st.Streak > 0u && killStreakPct > 0u)
                totalBonusPct += st.Streak * killStreakPct;
        }

        // 3. Bounty & Escort Kill XP Bonus (Escort 0.5x, T1 1x, T2 1.5x, T3 2x of BountyKillXpPct)
        if (victim && bountyKillPct > 0u && victim->IsCreature())
        {
            uint64 vGuid = victim->GetGUID().GetRawValue();
            auto itB = ObjConfig::ActiveBounties.find(vGuid);
            if (itB != ObjConfig::ActiveBounties.end())
            {
                uint8 t = std::clamp<uint8>(itB->second.Tier, 1u, 3u);
                if (t == 3u)      totalBonusPct += bountyKillPct * 2u;
                else if (t == 2u) totalBonusPct += (bountyKillPct * 3u) / 2u;
                else              totalBonusPct += bountyKillPct;
            }
            else if (ObjConfig::EscortToBossGuid.count(vGuid) > 0 || ObjConfig::GuidCarrierEntry.count(vGuid) > 0)
            {
                totalBonusPct += std::max<uint32>(1u, bountyKillPct / 2u);
            }
        }
    }

    if (totalBonusPct > 0u)
    {
        double boosted = static_cast<double>(amount) * (1.0 + static_cast<double>(totalBonusPct) / 100.0);
        amount = static_cast<uint32>(std::clamp(std::round(boosted), 1.0, 5000000.0));
    }
}

//==================================================================================================
// CommandScript: .gsobj
//==================================================================================================

Acore::ChatCommands::ChatCommandTable global_scaling_objectives_commandscript::GetCommands() const
{
    using namespace Acore::ChatCommands;

    static ChatCommandTable subTable =
    {
        { "info",        HandleInfoCommand,        SEC_PLAYER,        Console::No },
        { "status",      HandleStatusCommand,      SEC_PLAYER,        Console::No },
        { "sync",        HandleSyncCommand,        SEC_PLAYER,        Console::No },
        { "bounty",      HandleBountyCommand,      SEC_PLAYER,        Console::No },
        { "reroll",      HandleRerollCommand,      SEC_PLAYER,        Console::No },
        { "resetstreak", HandleResetStreakCommand, SEC_PLAYER,        Console::No },
        { "toggle",      HandleToggleCommand,      SEC_ADMINISTRATOR, Console::No },
        { "reload",      HandleReloadCommand,      SEC_ADMINISTRATOR, Console::Yes },
        { "export",      HandleExportCommand,      SEC_ADMINISTRATOR, Console::Yes },
        { "set",         HandleSetCommand,         SEC_ADMINISTRATOR, Console::No }
    };

    static ChatCommandTable root = { { "gsobj", subTable } };
    return root;
}

bool global_scaling_objectives_commandscript::HandleInfoCommand(ChatHandler* handler)
{
    bool en, zOn, bOn, bAfxOn, dOn, rOn, daOn, stOn, neut, esc, dunAllow, raidAllow, cityAllow, wOn, shOn, xpOn;
    uint32 embId, customId, stPct, stMax, bAfxCnt, mode, autoInt, wIn, wOut, shPct, shEv, ksXp, bkXp, bfXp, bfDur;
    size_t presetCount;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        en          = ObjConfig::Enable;
        zOn         = ObjConfig::ZoneEnable;
        bOn         = ObjConfig::BountyEnable;
        mode        = ObjConfig::BountySpawnMode;
        neut        = ObjConfig::BountyNeutralUntilAttacked;
        esc         = ObjConfig::BountyEscortsEnable;
        dunAllow    = ObjConfig::BountyAllowInDungeons;
        raidAllow   = ObjConfig::BountyAllowInRaids;
        cityAllow   = ObjConfig::BountyAllowInCities;
        wOn         = ObjConfig::BountyWeatherEnable;
        wIn         = ObjConfig::BountyWeatherFadeInSec;
        wOut        = ObjConfig::BountyWeatherFadeOutSec;
        shOn        = ObjConfig::BountyShakeEnable;
        shPct       = ObjConfig::BountyShakeIntensityPct;
        shEv        = ObjConfig::BountyShakeEvents;
        autoInt     = ObjConfig::BountyAutoSpawnIntervalSec;
        bAfxOn      = ObjConfig::BountyAffixesEnable;
        bAfxCnt     = ObjConfig::BountyAffixesCount;
        dOn         = ObjConfig::DungeonEnable;
        rOn         = ObjConfig::RaidEnable;
        daOn        = ObjConfig::DailyEnable;
        embId       = ObjConfig::EmblemItemId;
        customId    = ObjConfig::CustomRewardItemId;
        stOn        = ObjConfig::StreakEnable;
        stPct       = ObjConfig::StreakBonusPct;
        stMax       = ObjConfig::StreakMax;
        xpOn        = ObjConfig::RewardXPEnable;
        ksXp        = ObjConfig::KillStreakXpPct;
        bkXp        = ObjConfig::BountyKillXpPct;
        bfXp        = ObjConfig::XpBuffPct;
        bfDur       = ObjConfig::XpBuffDurationSec;
        presetCount = ObjConfig::Presets.size();
    }

    handler->PSendSysMessage("--- Global Scaling Objectives v2.3.1 Info ---");
    handler->PSendSysMessage("Status: {} | Zone: {} | Bounty: {} ({}) | Dun: {} | Raid: {} | Dailies: {}",
        en ? "ENABLED" : "DISABLED", zOn ? "ON" : "OFF", bOn ? "ON" : "OFF",
        mode == 1 ? "TempSummon Nemesis" : "Promote Existing",
        dOn ? "ON" : "OFF", rOn ? "ON" : "OFF", daOn ? "ON" : "OFF");
    handler->PSendSysMessage("Bounties -> Presets: {} | Neutral: {} | Escorts: {} | InCities: {} | InDun: {} | InRaid: {} | Affixes: {} (x{}) | AutoSpawn: {}s",
        presetCount, neut ? "YES" : "NO", esc ? "YES" : "NO", cityAllow ? "YES" : "NO", dunAllow ? "YES" : "NO", raidAllow ? "YES" : "NO",
        bAfxOn ? "ON" : "OFF", bAfxCnt, autoInt);
    handler->PSendSysMessage("Atmosphere -> Weather: {} (In {}s / Out {}s) | CamShake: {} ({}%, Events mask {})",
        wOn ? "ON" : "OFF", wIn, wOut, shOn ? "ON" : "OFF", shPct, shEv);
    handler->PSendSysMessage("Rewards -> Emblem ItemID: {} | Custom ItemID: {} | Streak Bonus: {} (+{}% per stack, max {})",
        embId, customId, stOn ? "ON" : "OFF", stPct, stMax);
    handler->PSendSysMessage("XP Bonus -> {} | KillStreak: +{}%/stack | BountyKill: +{}% (T1-T3 1x-2x) | ObjBuff: +{}% ({}s)",
        xpOn ? "ON" : "OFF", ksXp, bkXp, bfXp, bfDur);
    return true;
}

bool global_scaling_objectives_commandscript::HandleStatusCommand(ChatHandler* handler)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player)
        return false;

    EnsureDailyContractsInitialized(player, false);

    ObjConfig::PlayerObjectivesData st;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        st = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()];
    }

    handler->PSendSysMessage("--- Your Active Objectives (Streak x{} | Completed: {}) ---", st.Streak, st.TotalCompleted);
    if (st.Zone.Active)
        handler->PSendSysMessage("  [Zone] {} ({}/{}) {}", st.Zone.Title, st.Zone.Progress, st.Zone.Goal, st.Zone.Completed ? "[DONE]" : "");
    if (st.Bounty.Active)
    {
        std::string afxStr = FormatBountyAffixNames(st.Bounty.AffixMask);
        handler->PSendSysMessage("  [T{} {}] {}{} ({} yd {}, {}% HP, {}s left)",
            static_cast<uint32>(st.Bounty.Tier), GetTierLabel(st.Bounty.Tier),
            st.Bounty.TargetName, afxStr.empty() ? "" : (" [" + afxStr + "]"),
            st.Bounty.LastDist, st.Bounty.LastDir, st.Bounty.LastHpPct, st.Bounty.LastRemSec);
    }
    if (st.Instance.Active)
        handler->PSendSysMessage("  [{}] Trash {}/{} | Bosses {}/{} {}",
            st.Instance.IsRaid ? "Raid" : "Dungeon",
            st.Instance.TrashProgress, st.Instance.TrashGoal,
            st.Instance.BossProgress, st.Instance.BossGoal,
            st.Instance.Completed ? "[DONE]" : "");
    for (size_t i = 0; i < st.Dailies.size(); ++i)
        handler->PSendSysMessage("  [Daily #{}] {} ({}/{}) {}", i + 1, st.Dailies[i].Title, st.Dailies[i].Progress, st.Dailies[i].Goal, st.Dailies[i].Completed ? "[DONE]" : "");

    return true;
}

bool global_scaling_objectives_commandscript::HandleSyncCommand(ChatHandler* handler)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player || IsLikelyBotPlayer(player))
        return true;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::AddonMutex);
        ObjConfig::AddonSubscribers[player->GetGUID().GetRawValue()] = player->GetGUID();
    }

    EnsureDailyContractsInitialized(player, false);
    SendAddonAllSync(player);
    return true;
}

bool global_scaling_objectives_commandscript::HandleReloadCommand(ChatHandler* handler)
{
    size_t count = LoadAllBountyPresetsFromDisk();
    BroadcastAddonConfigToAll();
    handler->PSendSysMessage("|cff33ccff[Objectives]|r Reloaded {} bounty presets from .ini folders.", count);
    return true;
}

bool global_scaling_objectives_commandscript::HandleExportCommand(ChatHandler* handler, Optional<std::string> forceArg)
{
    bool force = forceArg && (ToLowerCopy(TrimCopy(*forceArg)) == "force");
    std::string dir;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        dir = ObjConfig::BountiesDir;
    }

    uint32 written = ExportDefaultBountyPresets(dir, force);
    size_t total = LoadAllBountyPresetsFromDisk();
    BroadcastAddonConfigToAll();
    handler->PSendSysMessage("|cff33ccff[Objectives]|r Exported {} preset file(s) into '{}' (loaded {} active presets).", written, dir, total);
    return true;
}

bool global_scaling_objectives_commandscript::HandleBountyCommand(ChatHandler* handler, Optional<std::string> actionArg, Optional<std::string> extraArg)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player)
        return false;

    std::string act = actionArg ? ToLowerCopy(TrimCopy(*actionArg)) : "scan";
    if (act == "presets" || act == "list")
    {
        if (IsAddonSubscriber(player))
        {
            SendAddonPresetCatalog(player);
        }
        else
        {
            size_t cnt = 0;
            {
                std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
                cnt = ObjConfig::Presets.size();
            }
            handler->PSendSysMessage("|cff33ccff[Objectives]|r {} active .ini bounty presets loaded (install GlobalScalingObjectivesUI to browse & spawn them via /gsobj).", cnt);
        }
        return true;
    }
    if (act == "clear" || act == "cancel" || act == "off")
    {
        ClearPlayerBounty(player, false);
        SendAddonObjectivesSync(player);
        handler->PSendSysMessage("|cff33ccff[Objectives]|r Active bounty cleared.");
        return true;
    }

    uint8 reqTier = 0;
    std::string reqName;
    if (act == "1" || act == "2" || act == "3")
    {
        reqTier = static_cast<uint8>(std::stoul(act));
    }
    else if (extraArg)
    {
        std::string ex = TrimCopy(*extraArg);
        if (ex == "1" || ex == "2" || ex == "3")
            reqTier = static_cast<uint8>(std::stoul(ex));
        else
            reqName = ex;
    }
    else if (act != "scan" && act != "spawn")
    {
        reqName = TrimCopy(*actionArg);
    }

    TryStartBountyForPlayer(player, true, reqTier, reqName);
    return true;
}

bool global_scaling_objectives_commandscript::HandleRerollCommand(ChatHandler* handler, Optional<std::string> scopeArg)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player)
        return false;

    std::string sc = scopeArg ? ToLowerCopy(TrimCopy(*scopeArg)) : "zone";
    if (sc == "daily" || sc == "dailies" || sc == "all")
        EnsureDailyContractsInitialized(player, true);
    if (sc == "zone" || sc == "all")
        TryStartZoneObjectiveForPlayer(player, true);
    if (sc == "bounty" || sc == "all")
        TryStartBountyForPlayer(player, false, 0, "");

    SendAddonObjectivesSync(player);
    handler->PSendSysMessage("|cff33ccff[Objectives]|r Rerolled '{}' objective(s).", sc);
    return true;
}

bool global_scaling_objectives_commandscript::HandleResetStreakCommand(ChatHandler* handler)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player)
        return false;

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerStates[player->GetGUID().GetRawValue()].Streak = 0;
    }

    SendAddonObjectivesSync(player);
    handler->PSendSysMessage("|cff33ccff[Objectives]|r Session streak reset to 0.");
    return true;
}

bool global_scaling_objectives_commandscript::HandleToggleCommand(ChatHandler* handler)
{
    bool newState = false;
    {
        std::unique_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        ObjConfig::Enable = !ObjConfig::Enable;
        newState = ObjConfig::Enable;
    }

    BroadcastAddonConfigToAll();
    handler->PSendSysMessage("Global Scaling Objectives is now: {}", newState ? "ENABLED" : "DISABLED");
    return true;
}

bool global_scaling_objectives_commandscript::HandleSetCommand(ChatHandler* handler, Optional<std::string> keyArg, Optional<std::string> valArg)
{
    if (!keyArg)
    {
        handler->PSendSysMessage("Usage: .gsobj set <key> [value]");
        handler->PSendSysMessage("Toggles: zone, bounty, bountyaffix, tempsummon, neutral, escorts, incities, indungeons, inraids, bossdispelimmune, weather, shake, shaket3, dungeon, raid, daily, autogen, chat, xp, streak");
        handler->PSendSysMessage("Atmosphere FX: weatherin, weatherout, weathersteps, weatherpct, weatherrad, shakepct, shakedur, shakepulses, shakeevents, testshake [pct], testweather [1|2|3|86|0]");
        handler->PSendSysMessage("Bounty/Tiers: bountyrad, maxhitpct, councilpacing, bountyaffixcount, affixpool, autospawnsec, autospawnchance, t1weight..t3weight, t1dur..t3dur, t1rank..t3rank, t1escrank..t3escrank");
        handler->PSendSysMessage("Affix Tuning: dispelreapply, thornred, thornrefl, thorncap, shadowdur, shadowcd, shadowred, shadowrefl, shadowcap, shadowlash, frostpulse, frostslow, frostslowdur");
        handler->PSendSysMessage("Affix Tuning 2: stormcharges, stormdmg, stormrad, stormkb, stormreapply, venomsplash, venomdot, venomstacks, venomdur, venomarmor, venomarmordur");
        handler->PSendSysMessage("Affix Tuning 3: flamenova, flameburn, flameburndur, arcanedmg, arcanerad, arcanemana, arcanemanadur, tidecd, tidedur, tidehp, tidepulse, tideheal, tiderad");
        handler->PSendSysMessage("Goals/Rewards: zonekills, zoneelites, duntrash, dunboss, raidtrash, raidboss, dailycount, emblemid, itemid, itemcount, itemchance, itemmode, itemscope, zonegold, zoneemb, t1gold, t1emb, t2gold, t2emb, t3gold, t3emb, dungold, dunemb, raidgold, raidemb, dailygold, dailyemb, bountyaffixpct, bountyaffixemb, streakpct, streakmax");
        handler->PSendSysMessage("XP Bonuses: zonexp, t1xp, t2xp, t3xp, dunxp, raidxp, dailyxp (0-1000%), killstreakxp (0-100%), bountykillxp (0-500%), xpbuffpct (0-200%), xpbuffdur (0-3600s)");
        return true;
    }

    std::string key = ToLowerCopy(TrimCopy(*keyArg));
    std::string valStr = valArg ? TrimCopy(*valArg) : "";
    std::string valLow = ToLowerCopy(valStr);

    // Instant live FX test commands (no boss spawn required)
    if (key == "testshake")
    {
        Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!p) return false;
        float mult = 1.0f;
        if (!valStr.empty()) { try { mult = std::clamp(std::stof(valStr) / 100.0f, 0.2f, 3.0f); } catch (...) {} }
        TriggerPlayerCameraShake(p, 65u, 2u, mult);
        handler->PSendSysMessage("|cff33ccff[Objectives]|r Triggered test Camera Shake (x{:.2f}).", mult);
        return true;
    }
    if (key == "testweather")
    {
        Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!p) return false;
        uint32 wType = 1u;
        if (!valStr.empty())
        {
            if (valLow == "clear" || valLow == "off" || valLow == "0") wType = 0u;
            else if (valLow == "rain") wType = 1u;
            else if (valLow == "snow") wType = 2u;
            else if (valLow == "sand" || valLow == "sandstorm") wType = 3u;
            else if (valLow == "thunder" || valLow == "thunders") wType = 86u;
            else { try { wType = static_cast<uint32>(std::stoul(valStr)); } catch (...) { wType = 1u; } }
        }
        if (wType == 0u)
        {
            StartPlayerWeatherFadeOut(p, 0);
            handler->PSendSysMessage("|cff33ccff[Objectives]|r Smoothly fading weather back to clear sky...");
        }
        else
        {
            StartPlayerWeatherFadeIn(p, wType, 0.85f, 0);
            handler->PSendSysMessage("|cff33ccff[Objectives]|r Smoothly fading in test weather type {} (use '.gsobj set testweather 0' to fade out).", wType);
        }
        return true;
    }

    auto parseBool = [&](bool cur, bool& out) -> bool
    {
        if (valLow.empty() || valLow == "toggle") { out = !cur; return true; }
        if (valLow == "1" || valLow == "on" || valLow == "true" || valLow == "yes") { out = true; return true; }
        if (valLow == "0" || valLow == "off" || valLow == "false" || valLow == "no") { out = false; return true; }
        return false;
    };

    auto parseUInt = [&](uint32 minV, uint32 maxV, uint32& out) -> bool
    {
        if (valStr.empty()) return false;
        try
        {
            unsigned long p = std::stoul(valStr);
            out = std::clamp<uint32>(static_cast<uint32>(p), minV, maxV);
            return true;
        }
        catch (...) { return false; }
    };

    auto parseFloat = [&](float minV, float maxV, float& out) -> bool
    {
        if (valStr.empty()) return false;
        try
        {
            float p = std::stof(valStr);
            out = std::clamp(p, minV, maxV);
            return true;
        }
        catch (...) { return false; }
    };

    std::string msg;
    {
        std::unique_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);

        auto tBool = [&](bool& field, char const* label) -> bool
        {
            bool b = false;
            if (!parseBool(field, b)) { handler->PSendSysMessage("Expected on/off/toggle."); return false; }
            field = b;
            msg = std::string(label) + " is now " + (b ? "ON" : "OFF");
            return true;
        };

        auto sUInt = [&](uint32& field, uint32 minV, uint32 maxV, char const* label) -> bool
        {
            uint32 v = field;
            if (!parseUInt(minV, maxV, v)) { handler->PSendSysMessage("Invalid value ({}-{}).", minV, maxV); return false; }
            field = v;
            msg = std::string(label) + " set to " + std::to_string(v);
            return true;
        };

        auto sFloat = [&](float& field, float minV, float maxV, char const* label) -> bool
        {
            float v = field;
            if (!parseFloat(minV, maxV, v)) { handler->PSendSysMessage("Invalid float value ({:.1f}-{:.1f}).", minV, maxV); return false; }
            field = v;
            std::ostringstream os;
            os << std::fixed << std::setprecision(1) << v;
            msg = std::string(label) + " set to " + os.str();
            return true;
        };

        struct BoolOpt  { char const* Key; bool* Field; char const* Label; };
        struct UIntOpt  { char const* Key; uint32* Field; uint32 MinV; uint32 MaxV; char const* Label; };
        struct FloatOpt { char const* Key; float* Field; float MinV; float MaxV; char const* Label; };

        static const BoolOpt boolOpts[] = {
            { "zone",             &ObjConfig::ZoneEnable,                 "Zone Objectives" },
            { "bounty",           &ObjConfig::BountyEnable,               "Bounty Hunts" },
            { "bountyaffix",      &ObjConfig::BountyAffixesEnable,        "Bounty Affixes" },
            { "neutral",          &ObjConfig::BountyNeutralUntilAttacked, "Bounty.NeutralUntilAttacked" },
            { "escorts",          &ObjConfig::BountyEscortsEnable,        "Bounty.Escorts" },
            { "incities",         &ObjConfig::BountyAllowInCities,        "Bounty.AllowInCities" },
            { "indungeons",       &ObjConfig::BountyAllowInDungeons,      "Bounty.AllowInDungeons" },
            { "indun",            &ObjConfig::BountyAllowInDungeons,      "Bounty.AllowInDungeons" },
            { "inraids",          &ObjConfig::BountyAllowInRaids,         "Bounty.AllowInRaids" },
            { "inraid",           &ObjConfig::BountyAllowInRaids,         "Bounty.AllowInRaids" },
            { "bossdispelimmune", &ObjConfig::BountyBossDispelImmune,     "Bounty.BossDispelImmune" },
            { "weather",          &ObjConfig::BountyWeatherEnable,        "Bounty.Weather.Enable" },
            { "shake",            &ObjConfig::BountyShakeEnable,          "Bounty.CameraShake.Enable" },
            { "shaket3",          &ObjConfig::BountyShakeAllT3,           "Bounty.CameraShake.AllT3" },
            { "dungeon",          &ObjConfig::DungeonEnable,              "Dungeon Objectives" },
            { "raid",             &ObjConfig::RaidEnable,                 "Raid Objectives" },
            { "daily",            &ObjConfig::DailyEnable,                "Daily Contracts" },
            { "autogen",          &ObjConfig::AutoGenerateOnEnter,        "AutoGenerateOnEnter" },
            { "chat",             &ObjConfig::AnnounceChat,               "AnnounceChat" },
            { "xp",               &ObjConfig::RewardXPEnable,             "RewardXP" },
            { "streak",           &ObjConfig::StreakEnable,               "Streak Bonus" },
        };

        static const UIntOpt uintOpts[] = {
            { "weatherin",        &ObjConfig::BountyWeatherFadeInSec,             0u,    30u,     "Bounty.Weather.FadeInSec" },
            { "weatherout",       &ObjConfig::BountyWeatherFadeOutSec,            0u,    30u,     "Bounty.Weather.FadeOutSec" },
            { "weathersteps",     &ObjConfig::BountyWeatherSteps,                 1u,    12u,     "Bounty.Weather.Steps" },
            { "weatherpct",       &ObjConfig::BountyWeatherIntensityPct,          20u,   150u,    "Bounty.Weather.IntensityPct" },
            { "weatherrad",       &ObjConfig::BountyWeatherRadius,                40u,   250u,    "Bounty.Weather.Radius" },
            { "shakepct",         &ObjConfig::BountyShakeIntensityPct,            10u,   300u,    "Bounty.CameraShake.IntensityPct" },
            { "shakedur",         &ObjConfig::BountyShakeDurationMs,              300u,  5000u,   "Bounty.CameraShake.DurationMs" },
            { "shakepulses",      &ObjConfig::BountyShakePulses,                  1u,    5u,      "Bounty.CameraShake.Pulses" },
            { "shakeevents",      &ObjConfig::BountyShakeEvents,                  0u,    15u,     "Bounty.CameraShake.Events" },
            { "zonekills",        &ObjConfig::ZoneKillCount,                      1u,    100u,    "Zone.KillCount" },
            { "zoneelites",       &ObjConfig::ZoneEliteCount,                     1u,    50u,     "Zone.EliteCount" },
            { "bountyrad",        &ObjConfig::BountyScanRadius,                   50u,   500u,    "Bounty.ScanRadius" },
            { "maxhitpct",        &ObjConfig::BountyMaxHitPctHP,                  0u,    100u,    "Bounty.MaxHitPctHP" },
            { "councilpacing",    &ObjConfig::BountyCouncilSpellPacingMs,         0u,    15000u,  "Bounty.CouncilSpellPacingMs" },
            { "bountyaffixcount", &ObjConfig::BountyAffixesCount,                 0u,    2u,      "Bounty.Affixes.Count" },
            { "dispelreapply",    &ObjConfig::AffixDispelReapplyDelayMs,          0u,    120000u, "Affixes.DispelReapplyDelayMs" },
            { "thornred",         &ObjConfig::AffixThornguardDamageRedPct,        0u,    50u,     "Thornguard.DamageRedPct" },
            { "thornrefl",        &ObjConfig::AffixThornguardReflectPct,          0u,    100u,    "Thornguard.ReflectPct" },
            { "thorncap",         &ObjConfig::AffixThornguardReflectCapPctHP,     0u,    50u,     "Thornguard.ReflectCapPctHP" },
            { "shadowdur",        &ObjConfig::AffixShadowveilDurationMs,          500u,  30000u,  "Shadowveil.DurationMs" },
            { "shadowcd",         &ObjConfig::AffixShadowveilCooldownMs,          1500u, 60000u,  "Shadowveil.CooldownMs" },
            { "shadowred",        &ObjConfig::AffixShadowveilDamageRedPct,        0u,    80u,     "Shadowveil.DamageRedPct" },
            { "shadowrefl",       &ObjConfig::AffixShadowveilSpellReflectPct,     0u,    100u,    "Shadowveil.SpellReflectPct" },
            { "shadowcap",        &ObjConfig::AffixShadowveilReflectCapPctHP,     0u,    50u,     "Shadowveil.ReflectCapPctHP" },
            { "frostslow",        &ObjConfig::AffixFrostbornCastSlowPct,          0u,    90u,     "Frostborn.CastSlowPct" },
            { "frostslowdur",     &ObjConfig::AffixFrostbornCastSlowDurationMs,   0u,    30000u,  "Frostborn.CastSlowDurationMs" },
            { "stormcharges",     &ObjConfig::AffixStormcallerCharges,            1u,    20u,     "Stormcaller.Charges" },
            { "stormreapply",     &ObjConfig::AffixStormcallerReapplyDelayMs,     0u,    120000u, "Stormcaller.ReapplyDelayMs" },
            { "venomstacks",      &ObjConfig::AffixVenomousMaxStacks,             0u,    15u,     "Venomous.MaxStacks" },
            { "venomdur",         &ObjConfig::AffixVenomousPoisonDurationMs,      0u,    60000u,  "Venomous.PoisonDurationMs" },
            { "venomarmor",       &ObjConfig::AffixVenomousArmorRedPct,           0u,    80u,     "Venomous.ArmorRedPct" },
            { "venomarmordur",    &ObjConfig::AffixVenomousArmorRedDurationMs,    0u,    60000u,  "Venomous.ArmorRedDurationMs" },
            { "flameburndur",     &ObjConfig::AffixFlameboundBurnDurationMs,      0u,    30000u,  "Flamebound.BurnDurationMs" },
            { "arcanemana",       &ObjConfig::AffixArcaneboundManaCostPct,        0u,    500u,    "Arcanebound.ManaCostPct" },
            { "arcanemanadur",    &ObjConfig::AffixArcaneboundManaCostDurationMs, 0u,    30000u,  "Arcanebound.ManaCostDurationMs" },
            { "tidecd",           &ObjConfig::AffixTidecallerTotemCooldownMs,     5000u, 120000u, "Tidecaller.TotemCooldownMs" },
            { "tidedur",          &ObjConfig::AffixTidecallerTotemDurationMs,     3000u, 60000u,  "Tidecaller.TotemDurationMs" },
            { "tidehp",           &ObjConfig::AffixTidecallerTotemHpPct,          1u,    100u,    "Tidecaller.TotemHpPct" },
            { "tidepulse",        &ObjConfig::AffixTidecallerPulseIntervalMs,     1000u, 15000u,  "Tidecaller.PulseIntervalMs" },
            { "autospawnsec",     &ObjConfig::BountyAutoSpawnIntervalSec,         0u,    86400u,  "Bounty.AutoSpawn.IntervalSec" },
            { "autospawnchance",  &ObjConfig::BountyAutoSpawnChancePct,           1u,    100u,    "Bounty.AutoSpawn.ChancePct" },
            { "t1weight",         &ObjConfig::TierWeight[1],                      0u,    1000u,   "Tier1.Weight" },
            { "t2weight",         &ObjConfig::TierWeight[2],                      0u,    1000u,   "Tier2.Weight" },
            { "t3weight",         &ObjConfig::TierWeight[3],                      0u,    1000u,   "Tier3.Weight" },
            { "t1dur",            &ObjConfig::TierDurationSec[1],                 0u,    7200u,   "Tier1.DurationSec" },
            { "t2dur",            &ObjConfig::TierDurationSec[2],                 0u,    7200u,   "Tier2.DurationSec" },
            { "t3dur",            &ObjConfig::TierDurationSec[3],                 0u,    7200u,   "Tier3.DurationSec" },
            { "t1rank",           &ObjConfig::TierRank[1],                        0u,    4u,      "Tier1.Rank" },
            { "t2rank",           &ObjConfig::TierRank[2],                        0u,    4u,      "Tier2.Rank" },
            { "t3rank",           &ObjConfig::TierRank[3],                        0u,    4u,      "Tier3.Rank" },
            { "t1escrank",        &ObjConfig::TierEscortRank[1],                  0u,    4u,      "Tier1.EscortRank" },
            { "t2escrank",        &ObjConfig::TierEscortRank[2],                  0u,    4u,      "Tier2.EscortRank" },
            { "t3escrank",        &ObjConfig::TierEscortRank[3],                  0u,    4u,      "Tier3.EscortRank" },
            { "duntrash",         &ObjConfig::DungeonTrashCount,                  0u,    150u,    "Dungeon.TrashCount" },
            { "dunboss",          &ObjConfig::DungeonBossCount,                   1u,    20u,     "Dungeon.BossCount" },
            { "raidtrash",        &ObjConfig::RaidTrashCount,                     0u,    200u,    "Raid.TrashCount" },
            { "raidboss",         &ObjConfig::RaidBossCount,                      1u,    20u,     "Raid.BossCount" },
            { "dailycount",       &ObjConfig::DailyCount,                         1u,    3u,      "Daily.Count" },
            { "emblemid",         &ObjConfig::EmblemItemId,                       0u,    999999u, "Rewards.EmblemItemId" },
            { "itemid",           &ObjConfig::CustomRewardItemId,                 0u,    999999u, "Rewards.CustomItem.Id" },
            { "itemcount",        &ObjConfig::CustomRewardItemCount,              0u,    100u,    "Rewards.CustomItem.Count" },
            { "itemchance",       &ObjConfig::CustomRewardItemChancePct,          1u,    100u,    "Rewards.CustomItem.ChancePct" },
            { "zonegold",         &ObjConfig::ZoneGold,                           0u,    10000u,  "Zone.Gold" },
            { "zoneemb",          &ObjConfig::ZoneEmblems,                        0u,    100u,    "Zone.Emblems" },
            { "t1gold",           &ObjConfig::TierGold[1],                        0u,    10000u,  "Bounty.Tier1.Gold" },
            { "t1emb",            &ObjConfig::TierEmblems[1],                     0u,    100u,    "Bounty.Tier1.Emblems" },
            { "t2gold",           &ObjConfig::TierGold[2],                        0u,    10000u,  "Bounty.Tier2.Gold" },
            { "t2emb",            &ObjConfig::TierEmblems[2],                     0u,    100u,    "Bounty.Tier2.Emblems" },
            { "t3gold",           &ObjConfig::TierGold[3],                        0u,    10000u,  "Bounty.Tier3.Gold" },
            { "t3emb",            &ObjConfig::TierEmblems[3],                     0u,    100u,    "Bounty.Tier3.Emblems" },
            { "dungold",          &ObjConfig::DungeonGold,                        0u,    10000u,  "Dungeon.Gold" },
            { "dunemb",           &ObjConfig::DungeonEmblems,                     0u,    100u,    "Dungeon.Emblems" },
            { "raidgold",         &ObjConfig::RaidGold,                           0u,    10000u,  "Raid.Gold" },
            { "raidemb",          &ObjConfig::RaidEmblems,                        0u,    100u,    "Raid.Emblems" },
            { "dailygold",        &ObjConfig::DailyGold,                          0u,    10000u,  "Daily.Gold" },
            { "dailyemb",         &ObjConfig::DailyEmblems,                       0u,    100u,    "Daily.Emblems" },
            { "bountyaffixpct",   &ObjConfig::BountyAffixRewardBonusPct,          0u,    200u,    "Bounty.Affixes.RewardBonusPct" },
            { "bountyaffixemb",   &ObjConfig::BountyAffixBonusEmblems,            0u,    20u,     "Bounty.Affixes.BonusEmblems" },
            { "streakpct",        &ObjConfig::StreakBonusPct,                     0u,    100u,    "Streak.BonusPct" },
            { "streakmax",        &ObjConfig::StreakMax,                          1u,    20u,     "Streak.Max" },
            { "zonexp",           &ObjConfig::ZoneXpPct,                          0u,    1000u,   "Rewards.Zone.XPPct" },
            { "t1xp",             &ObjConfig::TierXpPct[1],                       0u,    1000u,   "Rewards.Bounty.Tier1.XPPct" },
            { "t2xp",             &ObjConfig::TierXpPct[2],                       0u,    1000u,   "Rewards.Bounty.Tier2.XPPct" },
            { "t3xp",             &ObjConfig::TierXpPct[3],                       0u,    1000u,   "Rewards.Bounty.Tier3.XPPct" },
            { "dunxp",            &ObjConfig::DungeonXpPct,                       0u,    1000u,   "Rewards.Dungeon.XPPct" },
            { "raidxp",           &ObjConfig::RaidXpPct,                          0u,    1000u,   "Rewards.Raid.XPPct" },
            { "dailyxp",          &ObjConfig::DailyXpPct,                         0u,    1000u,   "Rewards.Daily.XPPct" },
            { "killstreakxp",     &ObjConfig::KillStreakXpPct,                    0u,    100u,    "Rewards.XP.KillStreakPct" },
            { "bountykillxp",     &ObjConfig::BountyKillXpPct,                    0u,    500u,    "Rewards.XP.BountyKillPct" },
            { "xpbuffpct",        &ObjConfig::XpBuffPct,                          0u,    200u,    "Rewards.XP.BuffPct" },
            { "xpbuffdur",        &ObjConfig::XpBuffDurationSec,                  0u,    3600u,   "Rewards.XP.BuffDurSec" },
        };

        static const FloatOpt floatOpts[] = {
            { "shadowlash",  &ObjConfig::AffixShadowveilLashPctHP,        0.0f, 30.0f,  "Shadowveil.LashPctHP" },
            { "frostpulse",  &ObjConfig::AffixFrostbornPulsePctHP,        0.0f, 30.0f,  "Frostborn.PulsePctHP" },
            { "stormdmg",    &ObjConfig::AffixStormcallerDischargePctHP,  0.0f, 40.0f,  "Stormcaller.DischargePctHP" },
            { "stormrad",    &ObjConfig::AffixStormcallerDischargeRadius, 5.0f, 50.0f,  "Stormcaller.DischargeRadius" },
            { "stormkb",     &ObjConfig::AffixStormcallerKnockbackYards,  0.0f, 50.0f,  "Stormcaller.KnockbackYards" },
            { "venomsplash", &ObjConfig::AffixVenomousSplashPctHP,        0.0f, 25.0f,  "Venomous.SplashPctHP" },
            { "venomdot",    &ObjConfig::AffixVenomousPoisonPctPerStack,  0.0f, 15.0f,  "Venomous.PoisonPctPerStack" },
            { "flamenova",   &ObjConfig::AffixFlameboundNovaPctHP,        0.0f, 30.0f,  "Flamebound.NovaPctHP" },
            { "flameburn",   &ObjConfig::AffixFlameboundBurnPctPerTick,   0.0f, 20.0f,  "Flamebound.BurnPctPerTick" },
            { "arcanedmg",   &ObjConfig::AffixArcaneboundExplosionPctHP,  0.0f, 30.0f,  "Arcanebound.ExplosionPctHP" },
            { "arcanerad",   &ObjConfig::AffixArcaneboundExplosionRadius, 5.0f, 50.0f,  "Arcanebound.ExplosionRadius" },
            { "tideheal",    &ObjConfig::AffixTidecallerHealPct,          0.1f, 25.0f,  "Tidecaller.HealPct" },
            { "tiderad",     &ObjConfig::AffixTidecallerHealRadius,       10.0f, 100.0f,"Tidecaller.HealRadius" },
        };

        bool handled = false;
        bool ok = false;

        for (auto const& o : boolOpts)
        {
            if (key == o.Key) { ok = tBool(*o.Field, o.Label); handled = true; break; }
        }
        if (!handled)
        {
            for (auto const& o : uintOpts)
            {
                if (key == o.Key) { ok = sUInt(*o.Field, o.MinV, o.MaxV, o.Label); handled = true; break; }
            }
        }
        if (!handled)
        {
            for (auto const& o : floatOpts)
            {
                if (key == o.Key) { ok = sFloat(*o.Field, o.MinV, o.MaxV, o.Label); handled = true; break; }
            }
        }
        if (!handled && key == "tempsummon")
        {
            bool cur = (ObjConfig::BountySpawnMode == 1);
            bool nxt = cur;
            if (!parseBool(cur, nxt)) { handler->PSendSysMessage("Expected on/off/toggle."); return false; }
            ObjConfig::BountySpawnMode = nxt ? 1u : 0u;
            msg = std::string("Bounty.SpawnMode is now ") + (nxt ? "TempSummon Nemesis" : "Promote Existing Mob");
            ok = true; handled = true;
        }
        if (!handled && key == "affixpool")
        {
            if (valStr.empty()) { handler->PSendSysMessage("Usage: .gsobj set affixpool <all|none|flamebound,frostborn,thornguard,stormcaller,shadowveil,venomous,arcanebound,tidecaller>"); return false; }
            ObjConfig::BountyAffixesPoolMask = ParseBountyAffixPool(valStr);
            std::string activeNames = FormatBountyAffixNames(ObjConfig::BountyAffixesPoolMask);
            msg = std::string("Bounty.Affixes.Pool set to ") + (activeNames.empty() ? "NONE" : activeNames);
            ok = true; handled = true;
        }
        if (!handled && key == "itemmode")
        {
            if (valLow.empty() || valLow == "toggle")
                ObjConfig::CustomRewardItemMode = (ObjConfig::CustomRewardItemMode == 0u) ? 1u : 0u;
            else if (valLow == "0" || valLow == "add" || valLow == "plus")
                ObjConfig::CustomRewardItemMode = 0u;
            else if (valLow == "1" || valLow == "replace")
                ObjConfig::CustomRewardItemMode = 1u;
            else
            {
                handler->PSendSysMessage("Usage: .gsobj set itemmode <0|1|add|replace|toggle>");
                return false;
            }
            msg = std::string("Rewards.CustomItem.Mode set to ") + (ObjConfig::CustomRewardItemMode == 0u ? "Add alongside Emblem/Badge" : "Replace Emblem/Badge");
            ok = true; handled = true;
        }
        if (!handled && key == "ininstances")
        {
            bool b = false;
            bool curBoth = ObjConfig::BountyAllowInDungeons && ObjConfig::BountyAllowInRaids;
            if (!parseBool(curBoth, b)) { handler->PSendSysMessage("Expected on/off/toggle."); return false; }
            ObjConfig::BountyAllowInDungeons = b;
            ObjConfig::BountyAllowInRaids = b;
            msg = std::string("Bounty.AllowInDungeons & AllowInRaids are now ") + (b ? "ON" : "OFF");
            ok = true; handled = true;
        }
        if (!handled && key == "itemscope")
        {
            if (valLow.empty() || valLow == "cycle")
                ObjConfig::CustomRewardItemScope = (ObjConfig::CustomRewardItemScope + 1u) % 6u;
            else if (valLow == "0" || valLow == "all")
                ObjConfig::CustomRewardItemScope = 0u;
            else if (valLow == "1" || valLow == "bounty" || valLow == "bounties")
                ObjConfig::CustomRewardItemScope = 1u;
            else if (valLow == "2" || valLow == "endgame" || valLow == "boss")
                ObjConfig::CustomRewardItemScope = 2u;
            else if (valLow == "3" || valLow == "nonbounty" || valLow == "other")
                ObjConfig::CustomRewardItemScope = 3u;
            else if (valLow == "4" || valLow == "dungeon" || valLow == "dungeons")
                ObjConfig::CustomRewardItemScope = 4u;
            else if (valLow == "5" || valLow == "raid" || valLow == "raids")
                ObjConfig::CustomRewardItemScope = 5u;
            else
            {
                handler->PSendSysMessage("Usage: .gsobj set itemscope <0|1|2|3|4|5|all|bounties|endgame|nonbounty|dungeons|raids|cycle>");
                return false;
            }
            static char const* scopeLabels[6] = {
                "All Objectives", "Bounties Only", "Dungeons / Raids / T3 Only",
                "Non-Bounty Only (Zone/Dun/Raid/Daily)", "Dungeons Only", "Raids Only"
            };
            msg = std::string("Rewards.CustomItem.Scope set to ") + scopeLabels[ObjConfig::CustomRewardItemScope];
            ok = true; handled = true;
        }
        if (!handled)
        {
            handler->PSendSysMessage("Unknown setting '{}'. Run '.gsobj set' to list all keys.", key);
            return false;
        }
        if (!ok)
            return false;
    }

    handler->PSendSysMessage("Global Scaling Objectives: {}", msg);
    BroadcastAddonConfigToAll();
    return true;
}

void AddSC_mod_global_scaling_objectives()
{
    new Global_Scaling_Objectives_WorldScript();
    new Global_Scaling_Objectives_CreatureScript();
    new Global_Scaling_Objectives_UnitScript();
    new Global_Scaling_Objectives_PlayerScript();
    new global_scaling_objectives_commandscript();
}
