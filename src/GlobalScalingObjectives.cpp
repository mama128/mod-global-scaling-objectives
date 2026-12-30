/*
 * Copyright (C) 2016-2026 AzerothCore <http://www.azerothcore.org/>
 * Licensed under the AGPL v3 license.
 */

#include "GlobalScalingObjectives.hpp"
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
#include "ObjectMgr.h"
#include "ObjectAccessor.h"
#include "Random.h"
#include "World.h"
#include "DBCStores.h"
#include "SharedDefines.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <ctime>
#include <functional>
#include <list>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <sstream>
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

    std::string TrimCopy(std::string const& str)
    {
        size_t first = str.find_first_not_of(" \t\r\n");
        if (first == std::string::npos)
            return "";
        size_t last = str.find_last_not_of(" \t\r\n");
        return str.substr(first, last - first + 1);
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

    std::string SanitizePipeText(std::string s, size_t maxLen = 48u)
    {
        for (char& ch : s)
            if (ch == '|' || ch == '\t' || ch == '\r' || ch == '\n')
                ch = ' ';
        if (s.size() > maxLen)
            s.resize(maxLen);
        return s;
    }

    bool IsLikelyBotPlayer(Player const* player)
    {
        if (!player)
            return true;
        WorldSession* session = const_cast<WorldSession*>(player->GetSession());
        if (!session)
            return true;
        std::string const& addr = session->GetRemoteAddress();
        if (addr.empty() || addr == "0.0.0.0" || addr == "<none>" || addr == "none")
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
}

namespace ObjConfig
{
    constexpr char const* ADDON_PREFIX = "GSO";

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
        uint32 MapId = 0;
        uint32 ZoneId = 0;
        ObjectGuid TargetGuid;
        uint32 TargetEntry = 0;
        std::string TargetName;
        uint32 LastDist = 0;
        std::string LastDir = "-";
        uint32 LastHpPct = 100;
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
        uint32 Param = 0; // CreatureType ID for DAILY_SLAY_TYPE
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
    };

    std::shared_mutex ConfigMutex;
    std::mutex StateMutex;
    std::mutex AddonMutex;

    // Master & Addon
    bool Enable = true;
    bool AddonSync = true;
    bool AnnounceChat = true;
    bool AutoGenerateOnEnter = true;

    // 5 Objective Systems
    bool ZoneEnable = true;
    bool BountyEnable = true;
    bool DungeonEnable = true;
    bool RaidEnable = true;
    bool DailyEnable = true;

    // Goals & Tuning
    uint32 ZoneKillCount = 12;
    uint32 ZoneEliteCount = 4;
    uint32 ZoneEliteChancePct = 25;

    uint32 BountyScanRadius = 250;
    uint32 BountyDmgPct = 15;
    uint32 BountyRedPct = 15;
    uint32 BountyAuraSpellId = 46231;

    uint32 DungeonTrashCount = 20;
    uint32 DungeonBossCount = 2;
    uint32 RaidBossCount = 3;
    uint32 DailyCount = 3;

    // Rewards
    uint32 EmblemItemId = 49426; // Emblem of Frost (0 = disable emblem rewards)
    bool RewardXPEnable = true;
    uint32 ZoneGold = 25;
    uint32 ZoneEmblems = 1;
    uint32 BountyGold = 40;
    uint32 BountyEmblems = 2;
    uint32 DungeonGold = 60;
    uint32 DungeonEmblems = 3;
    uint32 RaidGold = 120;
    uint32 RaidEmblems = 5;
    uint32 DailyGold = 50;
    uint32 DailyEmblems = 2;

    // Streak
    bool StreakEnable = true;
    uint32 StreakBonusPct = 10;
    uint32 StreakMax = 5;

    std::set<uint32> ExcludedMaps;

    // Runtime state (protected strictly by StateMutex)
    std::unordered_map<uint64, PlayerObjectivesData> PlayerStates;
    std::unordered_map<uint64, uint32> ActiveBountyRefCount;

    // Subscribed human addon clients (protected strictly by AddonMutex)
    std::unordered_map<uint64, ObjectGuid> AddonSubscribers;
}

// Forward declarations
static void SendAddonAllSync(Player* player);
static void SendAddonObjectivesSync(Player* player);
static void BroadcastAddonConfigToAll();
static bool TryStartBountyForPlayer(Player* player, bool notifyIfNone);
static void TryStartZoneObjectiveForPlayer(Player* player, bool forceNew);
static void TryStartInstanceObjectiveForPlayer(Player* player);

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
    std::ostringstream oss1, oss2;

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
             << ObjConfig::BountyDmgPct << "|"
             << ObjConfig::BountyRedPct << "|"
             << ObjConfig::DungeonTrashCount << "|"
             << ObjConfig::DungeonBossCount << "|"
             << ObjConfig::RaidBossCount << "|"
             << ObjConfig::DailyCount << "|"
             << (isAdmin ? 1 : 0);

        oss2 << "CFG2|"
             << ObjConfig::EmblemItemId << "|"
             << ObjConfig::ZoneGold << "|" << ObjConfig::ZoneEmblems << "|"
             << ObjConfig::BountyGold << "|" << ObjConfig::BountyEmblems << "|"
             << ObjConfig::DungeonGold << "|" << ObjConfig::DungeonEmblems << "|"
             << ObjConfig::RaidGold << "|" << ObjConfig::RaidEmblems << "|"
             << ObjConfig::DailyGold << "|" << ObjConfig::DailyEmblems << "|"
             << ObjConfig::StreakBonusPct << "|" << ObjConfig::StreakMax << "|"
             << ObjConfig::BountyAuraSpellId;
    }

    SendAddonPacket(player, oss1.str());
    SendAddonPacket(player, oss2.str());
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
        std::ostringstream oss;
        oss << "BOUNTY|" << (snap.Bounty.Active ? 1 : 0) << "|" << snap.Bounty.TargetEntry
            << "|" << snap.Bounty.LastDist << "|" << snap.Bounty.LastDir
            << "|" << snap.Bounty.LastHpPct << "|" << SanitizePipeText(snap.Bounty.TargetName);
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
        std::ostringstream oss;
        oss << "STATS|" << snap.Streak << "|" << snap.TotalCompleted
            << "|" << snap.TotalZoneDone << "|" << snap.TotalBountiesDone
            << "|" << snap.TotalInstancesDone << "|" << snap.TotalDailiesDone
            << "|" << snap.TotalGoldEarned << "|" << snap.TotalEmblemsEarned;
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
    {
        if (Player* p = ObjectAccessor::FindPlayer(g))
        {
            if (p->IsInWorld())
                SendAddonAllSync(p);
        }
    }
}

static void ReleaseBountyRef(ObjectGuid const& creatureGuid, Map* map)
{
    if (!creatureGuid)
        return;

    uint64 raw = creatureGuid.GetRawValue();
    bool removedLastRef = false;
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        auto it = ObjConfig::ActiveBountyRefCount.find(raw);
        if (it != ObjConfig::ActiveBountyRefCount.end())
        {
            if (it->second <= 1u)
            {
                ObjConfig::ActiveBountyRefCount.erase(it);
                removedLastRef = true;
            }
            else
            {
                --it->second;
            }
        }
    }

    if (removedLastRef && map)
    {
        uint32 auraId = 0;
        {
            std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
            auraId = ObjConfig::BountyAuraSpellId;
        }
        if (auraId > 0)
        {
            if (Creature* c = map->GetCreature(creatureGuid))
                if (c->IsInWorld() && c->HasAura(auraId))
                    c->RemoveAurasDueToSpell(auraId);
        }
    }
}

static void ClearPlayerBounty(Player* player)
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
        ReleaseBountyRef(oldGuid, player->FindMap());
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
        if (forceReroll)
            ++st.DailyRerollNonce;
        else
            st.DailyRerollNonce = 0;

        st.DailyDaySeed = today;
        st.Dailies = BuildDailyContracts(today, st.DailyRerollNonce, dailyCount);
    }
}

static void AwardObjectiveCompletion(Player* player, char const* kindLabel, std::string const& title, uint32 baseGold, uint32 baseEmblems, uint8 statBucket)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return;

    bool announce = true, xpOn = true, streakOn = true;
    uint32 emblemItemId = 49426, streakBonusPct = 10, streakMax = 5;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        announce       = ObjConfig::AnnounceChat;
        xpOn           = ObjConfig::RewardXPEnable;
        streakOn       = ObjConfig::StreakEnable;
        emblemItemId   = ObjConfig::EmblemItemId;
        streakBonusPct = ObjConfig::StreakBonusPct;
        streakMax      = ObjConfig::StreakMax;
    }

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
        else if (statBucket == 3) ++st.TotalInstancesDone;
        else if (statBucket == 4) ++st.TotalDailiesDone;
    }

    float streakMult = (streakOn && newStreak > 0)
        ? (1.0f + static_cast<float>(newStreak * streakBonusPct) / 100.0f)
        : 1.0f;

    uint32 finalGold = static_cast<uint32>(std::round(static_cast<float>(baseGold) * streakMult));
    if (finalGold > 0)
        player->ModifyMoney(static_cast<int32>(finalGold * 10000u));

    uint32 awardedXP = 0;
    uint32 maxLevel = sWorld->getIntConfig(CONFIG_MAX_PLAYER_LEVEL);
    if (xpOn && player->GetLevel() < maxLevel)
    {
        if (QuestXPEntry const* xpEntry = sQuestXPStore.LookupEntry(player->GetLevel()))
        {
            uint32 diffIdx = (statBucket == 3) ? 6u : ((statBucket == 2) ? 5u : 4u);
            uint32 baseXp = xpEntry->Exp[diffIdx];
            if (baseXp > 0)
            {
                awardedXP = static_cast<uint32>(std::round(static_cast<float>(baseXp) * sWorld->getRate(RATE_XP_QUEST) * streakMult));
                if (awardedXP > 0)
                    player->GiveXP(awardedXP, nullptr);
            }
        }
    }

    uint32 awardedEmblems = 0;
    if (emblemItemId > 0 && baseEmblems > 0 && sObjectMgr->GetItemTemplate(emblemItemId))
    {
        if (player->AddItem(emblemItemId, baseEmblems))
            awardedEmblems = baseEmblems;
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
        if (finalGold > 0)
            msg << "+" << finalGold << "g ";
        if (awardedXP > 0)
            msg << "+" << awardedXP << " XP ";
        if (awardedEmblems > 0)
            msg << "+" << awardedEmblems << " Emblem(s) ";
        if (streakOn && newStreak > 0)
            msg << "(Streak x" << newStreak << ")";
        ChatHandler(player->GetSession()).PSendSysMessage("{}", msg.str());
    }

    if (IsAddonSubscriber(player))
    {
        std::ostringstream oss;
        oss << "COMPLETE|" << kindLabel << "|" << SanitizePipeText(title)
            << "|" << finalGold << "|" << awardedEmblems << "|" << awardedXP << "|" << newStreak;
        SendAddonPacket(player, oss.str());
    }
}

static void AdvanceDailyContracts(Player* player, uint8 eventKind, uint32 creatureType = 0)
{
    if (!player || IsLikelyBotPlayer(player))
        return;

    bool modOn = false, dailyOn = false;
    uint32 dailyGold = 50, dailyEmb = 2;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn     = ObjConfig::Enable;
        dailyOn   = ObjConfig::DailyEnable;
        dailyGold = ObjConfig::DailyGold;
        dailyEmb  = ObjConfig::DailyEmblems;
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
            if (d.Completed)
                continue;
            bool match = (d.Kind == eventKind) && (eventKind != ObjConfig::DAILY_SLAY_TYPE || d.Param == creatureType);
            if (!match)
                continue;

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
        AwardObjectiveCompletion(player, "Daily Contract", t, dailyGold, dailyEmb, 4);
}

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

    // Scan nearby hostile creatures so peaceful cities/sanctuaries never spawn empty zone objectives
    std::list<Creature*> nearby;
    Acore::AnyUnitInObjectRangeCheck check(player, 180.0f);
    Acore::CreatureListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(player, nearby, check);
    Cell::VisitObjects(player, searcher, 180.0f);

    uint32 hostileCount = 0;
    uint32 eliteCount = 0;
    for (Creature* c : nearby)
    {
        if (!c || !c->IsAlive() || c->isDead())
            continue;
        CreatureTemplate const* cInfo = c->GetCreatureTemplate();
        if (!IsEligibleHostileTarget(c, cInfo, player))
            continue;
        ++hostileCount;
        if (IsEliteOrRareCreature(c, cInfo))
            ++eliteCount;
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

static bool TryStartBountyForPlayer(Player* player, bool notifyIfNone)
{
    if (!player || !player->IsInWorld() || IsLikelyBotPlayer(player))
        return false;

    Map* map = player->FindMap();
    if (!map)
        return false;

    bool isDun = false, isRaid = false, isBG = false;
    GetMapEnv(map, isDun, isRaid, isBG);
    if (isDun || isRaid || isBG)
    {
        if (notifyIfNone && player->GetSession())
            ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r Bounty Hunts are only available in Overworld zones.");
        return false;
    }

    uint32 mapId = map->GetId();
    bool modOn = false, bountyOn = false;
    uint32 scanRadius = 250, auraId = 46231;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn      = ObjConfig::Enable;
        bountyOn   = ObjConfig::BountyEnable && (ObjConfig::ExcludedMaps.count(mapId) == 0);
        scanRadius = ObjConfig::BountyScanRadius;
        auraId     = ObjConfig::BountyAuraSpellId;
    }

    if (!modOn || !bountyOn)
        return false;

    ClearPlayerBounty(player);

    std::list<Creature*> candidates;
    Acore::AnyUnitInObjectRangeCheck check(player, static_cast<float>(scanRadius));
    Acore::CreatureListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(player, candidates, check);
    Cell::VisitObjects(player, searcher, static_cast<float>(scanRadius));

    std::vector<Creature*> tierRare;
    std::vector<Creature*> tierElite;
    std::vector<Creature*> tierNormal;

    for (Creature* c : candidates)
    {
        if (!c || !c->IsAlive() || c->isDead())
            continue;
        CreatureTemplate const* cInfo = c->GetCreatureTemplate();
        if (!IsEligibleHostileTarget(c, cInfo, player))
            continue;

        if (cInfo->rank == 2 || cInfo->rank == 4 || cInfo->rank == 3)
            tierRare.push_back(c);
        else if (cInfo->rank == 1)
            tierElite.push_back(c);
        else
            tierNormal.push_back(c);
    }

    Creature* chosen = nullptr;
    if (!tierRare.empty())
        chosen = tierRare[urand(0, static_cast<uint32>(tierRare.size() - 1))];
    else if (!tierElite.empty())
        chosen = tierElite[urand(0, static_cast<uint32>(tierElite.size() - 1))];
    else if (!tierNormal.empty())
        chosen = tierNormal[urand(0, static_cast<uint32>(tierNormal.size() - 1))];

    if (!chosen)
    {
        if (notifyIfNone && player->GetSession())
            ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r No hostile bounty targets found within {} yd.", scanRadius);
        SendAddonObjectivesSync(player);
        return false;
    }

    ObjConfig::BountyState b;
    b.Active      = true;
    b.MapId       = mapId;
    b.ZoneId      = player->GetZoneId();
    b.TargetGuid  = chosen->GetGUID();
    b.TargetEntry = chosen->GetEntry();
    b.TargetName  = chosen->GetName();
    b.LastDist    = static_cast<uint32>(player->GetExactDist2d(chosen));
    b.LastDir     = ComputeCompassDir(player->GetPositionX(), player->GetPositionY(), chosen->GetPositionX(), chosen->GetPositionY());
    b.LastHpPct   = static_cast<uint32>(chosen->GetHealthPct());

    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerStates[player->GetGUID().GetRawValue()].Bounty = b;
        ++ObjConfig::ActiveBountyRefCount[chosen->GetGUID().GetRawValue()];
    }

    if (auraId > 0 && !chosen->HasAura(auraId))
        chosen->CastSpell(chosen, auraId, true);

    if (player->GetSession())
        ChatHandler(player->GetSession()).PSendSysMessage("|cff33ccff[Objectives]|r New Wanted Bounty: |cffffaa33{}|r ({} yd {})",
            b.TargetName, b.LastDist, b.LastDir);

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
        trashGoal   = isRaid ? 0u : ObjConfig::DungeonTrashCount;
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
            st.Instance.Active = true;
            st.Instance.Completed = true;
            st.Instance.IsRaid = isRaid;
            st.Instance.MapId = mapId;
            st.Instance.InstanceId = instId;
            st.Instance.TrashGoal = trashGoal;
            st.Instance.TrashProgress = trashGoal;
            st.Instance.BossGoal = bossGoal;
            st.Instance.BossProgress = bossGoal;
            return;
        }

        ObjConfig::InstanceObjectiveState inst;
        inst.Active        = true;
        inst.Completed     = false;
        inst.IsRaid        = isRaid;
        inst.MapId         = mapId;
        inst.InstanceId    = instId;
        inst.TrashProgress = 0;
        inst.TrashGoal     = trashGoal;
        inst.BossProgress  = 0;
        inst.BossGoal      = bossGoal;
        st.Instance        = inst;
    }

    SendAddonObjectivesSync(player);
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

            ObjectGuid bGuid;
            uint32 bMapId = 0;
            bool bActive = false;
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto const& b = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()].Bounty;
                bActive = b.Active;
                bGuid   = b.TargetGuid;
                bMapId  = b.MapId;
            }

            if (bActive && bGuid)
            {
                Map* map = player->FindMap();
                if (!map || map->GetId() != bMapId)
                {
                    ClearPlayerBounty(player);
                    SendAddonObjectivesSync(player);
                }
                else
                {
                    Creature* target = map->GetCreature(bGuid);
                    if (!target || !target->IsInWorld() || !target->IsAlive() || target->isDead())
                    {
                        ClearPlayerBounty(player);
                        SendAddonObjectivesSync(player);
                    }
                    else
                    {
                        uint32 dist = static_cast<uint32>(player->GetExactDist2d(target));
                        char const* dir = ComputeCompassDir(player->GetPositionX(), player->GetPositionY(), target->GetPositionX(), target->GetPositionY());
                        uint32 hpPct = static_cast<uint32>(target->GetHealthPct());

                        {
                            std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                            auto& b = ObjConfig::PlayerStates[player->GetGUID().GetRawValue()].Bounty;
                            b.LastDist  = dist;
                            b.LastDir   = dir;
                            b.LastHpPct = hpPct;
                        }

                        if (IsAddonSubscriber(player))
                        {
                            std::ostringstream oss;
                            oss << "RADAR|" << dist << "|" << dir << "|" << hpPct;
                            SendAddonPacket(player, oss.str());
                        }
                    }
                }
            }

            SchedulePlayerRadarLoop(player);
        }
    ), player->m_Events.CalculateTime(2000));
}

//--------------------------------------------------------------------------------------------------
// WorldScript: Configuration Loader
//--------------------------------------------------------------------------------------------------
void Global_Scaling_Objectives_WorldScript::OnAfterConfigLoad(bool reload)
{
    {
        std::unique_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);

        ObjConfig::Enable              = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Enable", true);
        ObjConfig::AddonSync           = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.AddonSync", true);
        ObjConfig::AnnounceChat        = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.AnnounceChat", true);
        ObjConfig::AutoGenerateOnEnter = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.AutoGenerateOnEnter", true);

        ObjConfig::ZoneEnable          = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Zone.Enable", true);
        ObjConfig::ZoneKillCount       = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Zone.KillCount", 12u), 1u, 100u);
        ObjConfig::ZoneEliteCount      = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Zone.EliteCount", 4u), 1u, 50u);
        ObjConfig::ZoneEliteChancePct  = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Zone.EliteChancePct", 25u), 0u, 100u);

        ObjConfig::BountyEnable        = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Bounty.Enable", true);
        ObjConfig::BountyScanRadius    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.ScanRadius", 250u), 50u, 500u);
        ObjConfig::BountyDmgPct        = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.DmgPct", 15u), 0u, 200u);
        ObjConfig::BountyRedPct        = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.RedPct", 15u), 0u, 80u);
        ObjConfig::BountyAuraSpellId   = sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Bounty.AuraSpellId", 46231u);

        ObjConfig::DungeonEnable       = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Dungeon.Enable", true);
        ObjConfig::DungeonTrashCount   = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Dungeon.TrashCount", 20u), 0u, 150u);
        ObjConfig::DungeonBossCount    = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Dungeon.BossCount", 2u), 1u, 20u);

        ObjConfig::RaidEnable          = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Raid.Enable", true);
        ObjConfig::RaidBossCount       = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Raid.BossCount", 3u), 1u, 20u);

        ObjConfig::DailyEnable         = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Daily.Enable", true);
        ObjConfig::DailyCount          = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Daily.Count", 3u), 1u, 3u);

        ObjConfig::EmblemItemId        = sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.EmblemItemId", 49426u);
        ObjConfig::RewardXPEnable      = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Rewards.XP.Enable", true);
        ObjConfig::ZoneGold            = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Zone.Gold", 25u));
        ObjConfig::ZoneEmblems         = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Zone.Emblems", 1u));
        ObjConfig::BountyGold          = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Gold", 40u));
        ObjConfig::BountyEmblems       = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Bounty.Emblems", 2u));
        ObjConfig::DungeonGold         = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Dungeon.Gold", 60u));
        ObjConfig::DungeonEmblems      = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Dungeon.Emblems", 3u));
        ObjConfig::RaidGold            = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Raid.Gold", 120u));
        ObjConfig::RaidEmblems         = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Raid.Emblems", 5u));
        ObjConfig::DailyGold           = std::min<uint32>(10000u, sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Daily.Gold", 50u));
        ObjConfig::DailyEmblems        = std::min<uint32>(100u,   sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Rewards.Daily.Emblems", 2u));

        ObjConfig::StreakEnable        = sConfigMgr->GetOption<bool>("GlobalScalingObjectives.Streak.Enable", true);
        ObjConfig::StreakBonusPct      = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Streak.BonusPct", 10u), 0u, 100u);
        ObjConfig::StreakMax           = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("GlobalScalingObjectives.Streak.Max", 5u), 1u, 20u);

        ObjConfig::ExcludedMaps        = ParseUInt32Set(sConfigMgr->GetOption<std::string>("GlobalScalingObjectives.ExcludedMaps", ""));
    }

    if (reload)
        BroadcastAddonConfigToAll();

    LOG_INFO("module", "[GlobalScalingObjectives] Config loaded (reload={}).", reload);
}

//--------------------------------------------------------------------------------------------------
// CreatureScript: Despawn cleanup
//--------------------------------------------------------------------------------------------------
void Global_Scaling_Objectives_CreatureScript::OnCreatureRemoveWorld(Creature* creature)
{
    if (!creature)
        return;

    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
    ObjConfig::ActiveBountyRefCount.erase(creature->GetGUID().GetRawValue());
}

//--------------------------------------------------------------------------------------------------
// UnitScript: Kill Credit (Playerbot-safe) & Wanted Bounty Combat Buffs
//--------------------------------------------------------------------------------------------------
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

    bool modOn = false, zoneOn = false, bountyOn = false, dunOn = false, raidOn = false, dailyOn = false, autoGen = true;
    uint32 zoneGold = 25, zoneEmb = 1, bountyGold = 40, bountyEmb = 2, dunGold = 60, dunEmb = 3, raidGold = 120, raidEmb = 5;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        modOn      = ObjConfig::Enable && (ObjConfig::ExcludedMaps.count(map->GetId()) == 0);
        zoneOn     = ObjConfig::ZoneEnable;
        bountyOn   = ObjConfig::BountyEnable;
        dunOn      = ObjConfig::DungeonEnable;
        raidOn     = ObjConfig::RaidEnable;
        dailyOn    = ObjConfig::DailyEnable;
        autoGen    = ObjConfig::AutoGenerateOnEnter;
        zoneGold   = ObjConfig::ZoneGold;
        zoneEmb    = ObjConfig::ZoneEmblems;
        bountyGold = ObjConfig::BountyGold;
        bountyEmb  = ObjConfig::BountyEmblems;
        dunGold    = ObjConfig::DungeonGold;
        dunEmb     = ObjConfig::DungeonEmblems;
        raidGold   = ObjConfig::RaidGold;
        raidEmb    = ObjConfig::RaidEmblems;
    }

    uint64 killedGuidRaw = killed->GetGUID().GetRawValue();
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::ActiveBountyRefCount.erase(killedGuidRaw);
    }

    if (!modOn)
        return;

    // Resolve killer player (works even if a pet or Playerbot landed the killing blow)
    Player* killerPlayer = nullptr;
    if (killer)
    {
        killerPlayer = killer->ToPlayer();
        if (!killerPlayer)
        {
            if (Unit* owner = killer->GetCharmerOrOwner())
                killerPlayer = owner->ToPlayer();
        }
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
                AwardObjectiveCompletion(player, "Zone Objective", zoneTitle, zoneGold, zoneEmb, 1);
                AdvanceDailyContracts(player, ObjConfig::DAILY_COMPLETE_ZONE);
            }
        }

        // 2. Wanted Bounty Hunt
        if (bountyOn)
        {
            bool bountyCompletedNow = false;
            std::string bountyName;
            {
                std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
                auto& b = ObjConfig::PlayerStates[pGuid].Bounty;
                if (b.Active && b.TargetGuid == killed->GetGUID())
                {
                    bountyCompletedNow = true;
                    bountyName = b.TargetName;
                    b = ObjConfig::BountyState{};
                }
            }

            if (bountyCompletedNow)
            {
                AwardObjectiveCompletion(player, "Bounty Hunt", bountyName, bountyGold, bountyEmb, 2);
                AdvanceDailyContracts(player, ObjConfig::DAILY_COMPLETE_BOUNTY);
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
                    if (isBoss)
                    {
                        if (inst.BossProgress < inst.BossGoal)
                            ++inst.BossProgress;
                    }
                    else if (!inst.IsRaid && inst.TrashProgress < inst.TrashGoal)
                    {
                        ++inst.TrashProgress;
                    }

                    if (inst.TrashProgress >= inst.TrashGoal && inst.BossProgress >= inst.BossGoal)
                    {
                        inst.Completed = true;
                        if (instId != 0)
                            st.CompletedInstanceIds.insert(instId);
                        instCompletedNow = true;
                    }
                }
            }

            if (instCompletedNow)
            {
                if (wasRaid)
                    AwardObjectiveCompletion(player, "Raid Objective", "Raid Conquest", raidGold, raidEmb, 3);
                else
                    AwardObjectiveCompletion(player, "Dungeon Objective", "Dungeon Expedition", dunGold, dunEmb, 3);
            }
        }

        // 4. Daily Contracts
        if (dailyOn)
        {
            AdvanceDailyContracts(player, ObjConfig::DAILY_SLAY_ANY);
            if (killedType >= 1u && killedType <= 13u)
                AdvanceDailyContracts(player, ObjConfig::DAILY_SLAY_TYPE, killedType);
            if (isEliteOrRare)
                AdvanceDailyContracts(player, ObjConfig::DAILY_SLAY_ELITES);
            if (isBoss && isDun)
                AdvanceDailyContracts(player, ObjConfig::DAILY_DUNGEON_BOSSES);
            if (isBoss && isRaid)
                AdvanceDailyContracts(player, ObjConfig::DAILY_RAID_BOSSES);
        }

        SendAddonObjectivesSync(player);
    }
}

static bool IsActiveBountyCreature(Creature const* creature)
{
    if (!creature)
        return false;
    std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
    return ObjConfig::ActiveBountyRefCount.count(creature->GetGUID().GetRawValue()) > 0;
}

void Global_Scaling_Objectives_UnitScript::ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage)
{
    if (!target || !attacker || damage == 0)
        return;

    uint32 dmgPct = 0, redPct = 0;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::Enable || !ObjConfig::BountyEnable)
            return;
        dmgPct = ObjConfig::BountyDmgPct;
        redPct = ObjConfig::BountyRedPct;
    }

    if (dmgPct > 0)
        if (Creature const* cAtt = attacker->ToCreature())
            if (IsActiveBountyCreature(cAtt))
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * (1.0 + static_cast<double>(dmgPct) / 100.0)));

    if (redPct > 0)
        if (Creature const* cVic = target->ToCreature())
            if (IsActiveBountyCreature(cVic))
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * std::max(0.10, 1.0 - static_cast<double>(redPct) / 100.0)));
}

void Global_Scaling_Objectives_UnitScript::ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* /*spellInfo*/)
{
    if (!target || !attacker || damage <= 0)
        return;

    uint32 dmgPct = 0, redPct = 0;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::Enable || !ObjConfig::BountyEnable)
            return;
        dmgPct = ObjConfig::BountyDmgPct;
        redPct = ObjConfig::BountyRedPct;
    }

    if (dmgPct > 0)
        if (Creature const* cAtt = attacker->ToCreature())
            if (IsActiveBountyCreature(cAtt))
                damage = std::max<int32>(1, static_cast<int32>(static_cast<double>(damage) * (1.0 + static_cast<double>(dmgPct) / 100.0)));

    if (redPct > 0)
        if (Creature const* cVic = target->ToCreature())
            if (IsActiveBountyCreature(cVic))
                damage = std::max<int32>(1, static_cast<int32>(static_cast<double>(damage) * std::max(0.10, 1.0 - static_cast<double>(redPct) / 100.0)));
}

void Global_Scaling_Objectives_UnitScript::ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* /*spellInfo*/)
{
    if (!target || !attacker || damage == 0)
        return;

    uint32 dmgPct = 0, redPct = 0;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        if (!ObjConfig::Enable || !ObjConfig::BountyEnable)
            return;
        dmgPct = ObjConfig::BountyDmgPct;
        redPct = ObjConfig::BountyRedPct;
    }

    if (dmgPct > 0)
        if (Creature const* cAtt = attacker->ToCreature())
            if (IsActiveBountyCreature(cAtt))
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * (1.0 + static_cast<double>(dmgPct) / 100.0)));

    if (redPct > 0)
        if (Creature const* cVic = target->ToCreature())
            if (IsActiveBountyCreature(cVic))
                damage = std::max<uint32>(1u, static_cast<uint32>(static_cast<double>(damage) * std::max(0.10, 1.0 - static_cast<double>(redPct) / 100.0)));
}

//--------------------------------------------------------------------------------------------------
// PlayerScript: Login, Logout, Map/Zone Transitions
//--------------------------------------------------------------------------------------------------
void Global_Scaling_Objectives_PlayerScript::OnPlayerLogin(Player* player)
{
    if (!player || IsLikelyBotPlayer(player))
        return;

    EnsureDailyContractsInitialized(player, false);
    SchedulePlayerRadarLoop(player);

    player->m_Events.AddEvent(new ObjCallbackEvent(
        [player]()
        {
            if (!player || !player->IsInWorld())
                return;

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

    ClearPlayerBounty(player);

    uint64 guid = player->GetGUID().GetRawValue();
    {
        std::lock_guard<std::mutex> lock(ObjConfig::StateMutex);
        ObjConfig::PlayerStates.erase(guid);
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

    ClearPlayerBounty(player);

    player->m_Events.AddEvent(new ObjCallbackEvent(
        [player]()
        {
            if (!player || !player->IsInWorld())
                return;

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

//--------------------------------------------------------------------------------------------------
// CommandScript: .gsobj
//--------------------------------------------------------------------------------------------------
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
        { "set",         HandleSetCommand,         SEC_ADMINISTRATOR, Console::No }
    };

    static ChatCommandTable root = { { "gsobj", subTable } };
    return root;
}

bool global_scaling_objectives_commandscript::HandleInfoCommand(ChatHandler* handler)
{
    bool en, zOn, bOn, dOn, rOn, daOn, stOn;
    uint32 embId, stPct, stMax;
    {
        std::shared_lock<std::shared_mutex> cfgLock(ObjConfig::ConfigMutex);
        en    = ObjConfig::Enable;
        zOn   = ObjConfig::ZoneEnable;
        bOn   = ObjConfig::BountyEnable;
        dOn   = ObjConfig::DungeonEnable;
        rOn   = ObjConfig::RaidEnable;
        daOn  = ObjConfig::DailyEnable;
        embId = ObjConfig::EmblemItemId;
        stOn  = ObjConfig::StreakEnable;
        stPct = ObjConfig::StreakBonusPct;
        stMax = ObjConfig::StreakMax;
    }

    handler->PSendSysMessage("--- Global Scaling Objectives Info ---");
    handler->PSendSysMessage("Status: {} | Zone: {} | Bounty: {} | Dungeon: {} | Raid: {} | Dailies: {}",
        en ? "ENABLED" : "DISABLED", zOn ? "ON" : "OFF", bOn ? "ON" : "OFF",
        dOn ? "ON" : "OFF", rOn ? "ON" : "OFF", daOn ? "ON" : "OFF");
    handler->PSendSysMessage("Rewards -> Emblem ItemID: {} | Streak Bonus: {} (+{}% per stack, max {})",
        embId, stOn ? "ON" : "OFF", stPct, stMax);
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
        handler->PSendSysMessage("  [Bounty] {} ({} yd {}, {}% HP)", st.Bounty.TargetName, st.Bounty.LastDist, st.Bounty.LastDir, st.Bounty.LastHpPct);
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

bool global_scaling_objectives_commandscript::HandleBountyCommand(ChatHandler* handler, Optional<std::string> actionArg)
{
    Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!player)
        return false;

    std::string act = actionArg ? ToLowerCopy(TrimCopy(*actionArg)) : "scan";
    if (act == "clear" || act == "cancel" || act == "off")
    {
        ClearPlayerBounty(player);
        SendAddonObjectivesSync(player);
        handler->PSendSysMessage("|cff33ccff[Objectives]|r Active bounty cleared.");
        return true;
    }

    TryStartBountyForPlayer(player, true);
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
        TryStartBountyForPlayer(player, false);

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
        handler->PSendSysMessage("Toggles: zone, bounty, dungeon, raid, daily, autogen, chat, xp, streak");
        handler->PSendSysMessage("Goals: zonekills, zoneelites, bountyrad, bountydmg, bountyred, bountyaura, duntrash, dunboss, raidboss, dailycount");
        handler->PSendSysMessage("Rewards: emblemid, zonegold, zoneemb, bountygold, bountyemb, dungold, dunemb, raidgold, raidemb, dailygold, dailyemb, streakpct, streakmax");
        return true;
    }

    std::string key = ToLowerCopy(TrimCopy(*keyArg));
    std::string valStr = valArg ? TrimCopy(*valArg) : "";
    std::string valLow = ToLowerCopy(valStr);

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

        bool ok = false;
        if (key == "zone")            ok = tBool(ObjConfig::ZoneEnable, "Zone Objectives");
        else if (key == "bounty")     ok = tBool(ObjConfig::BountyEnable, "Bounty Hunts");
        else if (key == "dungeon")    ok = tBool(ObjConfig::DungeonEnable, "Dungeon Objectives");
        else if (key == "raid")       ok = tBool(ObjConfig::RaidEnable, "Raid Objectives");
        else if (key == "daily")      ok = tBool(ObjConfig::DailyEnable, "Daily Contracts");
        else if (key == "autogen")    ok = tBool(ObjConfig::AutoGenerateOnEnter, "AutoGenerateOnEnter");
        else if (key == "chat")       ok = tBool(ObjConfig::AnnounceChat, "AnnounceChat");
        else if (key == "xp")         ok = tBool(ObjConfig::RewardXPEnable, "RewardXP");
        else if (key == "streak")     ok = tBool(ObjConfig::StreakEnable, "Streak Bonus");
        else if (key == "zonekills")  ok = sUInt(ObjConfig::ZoneKillCount, 1u, 100u, "Zone.KillCount");
        else if (key == "zoneelites") ok = sUInt(ObjConfig::ZoneEliteCount, 1u, 50u, "Zone.EliteCount");
        else if (key == "bountyrad")  ok = sUInt(ObjConfig::BountyScanRadius, 50u, 500u, "Bounty.ScanRadius");
        else if (key == "bountydmg")  ok = sUInt(ObjConfig::BountyDmgPct, 0u, 200u, "Bounty.DmgPct");
        else if (key == "bountyred")  ok = sUInt(ObjConfig::BountyRedPct, 0u, 80u, "Bounty.RedPct");
        else if (key == "bountyaura") ok = sUInt(ObjConfig::BountyAuraSpellId, 0u, 999999u, "Bounty.AuraSpellId");
        else if (key == "duntrash")   ok = sUInt(ObjConfig::DungeonTrashCount, 0u, 150u, "Dungeon.TrashCount");
        else if (key == "dunboss")    ok = sUInt(ObjConfig::DungeonBossCount, 1u, 20u, "Dungeon.BossCount");
        else if (key == "raidboss")   ok = sUInt(ObjConfig::RaidBossCount, 1u, 20u, "Raid.BossCount");
        else if (key == "dailycount") ok = sUInt(ObjConfig::DailyCount, 1u, 3u, "Daily.Count");
        else if (key == "emblemid")   ok = sUInt(ObjConfig::EmblemItemId, 0u, 999999u, "Rewards.EmblemItemId");
        else if (key == "zonegold")   ok = sUInt(ObjConfig::ZoneGold, 0u, 10000u, "Zone.Gold");
        else if (key == "zoneemb")    ok = sUInt(ObjConfig::ZoneEmblems, 0u, 100u, "Zone.Emblems");
        else if (key == "bountygold") ok = sUInt(ObjConfig::BountyGold, 0u, 10000u, "Bounty.Gold");
        else if (key == "bountyemb")  ok = sUInt(ObjConfig::BountyEmblems, 0u, 100u, "Bounty.Emblems");
        else if (key == "dungold")    ok = sUInt(ObjConfig::DungeonGold, 0u, 10000u, "Dungeon.Gold");
        else if (key == "dunemb")     ok = sUInt(ObjConfig::DungeonEmblems, 0u, 100u, "Dungeon.Emblems");
        else if (key == "raidgold")   ok = sUInt(ObjConfig::RaidGold, 0u, 10000u, "Raid.Gold");
        else if (key == "raidemb")    ok = sUInt(ObjConfig::RaidEmblems, 0u, 100u, "Raid.Emblems");
        else if (key == "dailygold")  ok = sUInt(ObjConfig::DailyGold, 0u, 10000u, "Daily.Gold");
        else if (key == "dailyemb")   ok = sUInt(ObjConfig::DailyEmblems, 0u, 100u, "Daily.Emblems");
        else if (key == "streakpct")  ok = sUInt(ObjConfig::StreakBonusPct, 0u, 100u, "Streak.BonusPct");
        else if (key == "streakmax")  ok = sUInt(ObjConfig::StreakMax, 1u, 20u, "Streak.Max");
        else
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
