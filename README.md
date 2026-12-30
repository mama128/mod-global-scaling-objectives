# mod-global-scaling-objectives (AzerothCore 3.3.5a)

![mod-global-scaling-objectives](https://raw.githubusercontent.com/mama128/mod-global-scaling/main/banner.png)

**Standalone dynamic objectives companion module for [`mod-global-scaling`](https://github.com/mama128/mod-global-scaling) (AzerothCore 3.3.5a).**

`mod-global-scaling-objectives` brings a dynamic, World-Quest-inspired progression loop to Azeroth, Outland, Northrend, Dungeons, and Raids. It automatically generates **Overworld Zone Objectives** (Skirmishes & Elite Purges), **Wanted Bounty Hunts** (with live compass direction/distance radar and combat empowerment), **Dungeon & Raid Instance Objectives**, **Daily Contracts**, and **Session Streak Rewards** (Gold, `QuestXP.dbc` leveling XP, and configurable Emblems/Tokens) — **100% in server RAM, with zero SQL modifications and zero client MPQ patches**.

It also ships with an **optional (but strongly recommended) lightweight Lua client addon (`addons/GlobalScalingObjectivesUI/`)** that syncs in real time via `CHAT_MSG_ADDON` (prefix `GSO`, **zero packets sent to Playerbots**) to provide a movable **Floating Objectives Tracker HUD** with live Bounty compass radar, a **5-tab Control Panel (`/gsobj`)** with **live RAM-only Config & Rewards tuning** (no `.conf` editing required), completion celebration toasts, Wanted Bounty creature tooltip highlights, session statistics, and a native **Interface → AddOns** options panel.

> **Zero Hard Dependency:** While designed to pair seamlessly with `mod-global-scaling`, `mod-global-scaling-loot`, and `mod-epic-bosses`, this module compiles and runs completely independently. Wanted Bounty combat buffs use damage/reduction hooks instead of modifying `MaxHealth`, guaranteeing 100% compatibility with `mod-global-scaling`'s health cache.

> **Want to scale enemy levels, stats, quest XP, and loot money across Vanilla, TBC, and WotLK (with Overworld promotion & an optional live-tuning UI addon)?** Check out **[mod-global-scaling](https://github.com/mama128/mod-global-scaling)**.
>
> **Want scaled creatures, dungeons, raids, quests, and chests to also drop level-appropriate equipment (with optional Personal Loot, boss emblems & UI addon)?** Check out **[mod-global-scaling-loot](https://github.com/mama128/mod-global-scaling-loot)**.
>
> **Want to add Mythic+-style Dungeon/Raid Affixes, Vanilla/TBC immunity fixes, custom boss spells, or RAM-only RP overhauls (with an optional live-tuning UI addon)?** Check out **[mod-epic-bosses](https://github.com/mama128/mod-epic-bosses)**.
>
> **Want to rebalance classes, spells, talents, glyphs, procs, SP/AP coefficients, and pets live via `.ini` files (with an optional live tooltip addon)?** Check out **[mod-class-balancing](https://github.com/mama128/mod-class-balancing)**.

> 📋 **Recent Changes:** See [CHANGELOG.md](CHANGELOG.md) for the full version history.

---

## 🛡️ Non-Intrusive & Safe In-Memory Architecture

- **Zero Database, DBC, or MPQ Modifications:** Nothing is written to or altered in your `acore_world` or `acore_characters` databases, and no client `.dbc` / MPQ patch is required. Active objectives, bounty empowerment, daily contract progress, and session streaks live cleanly in server RAM, while earned Gold, XP, and Emblems are awarded via AzerothCore's native APIs and saved normally.
- **100% Compatible with `mod-global-scaling` & `mod-epic-bosses`:** Wanted Bounty targets receive configurable damage dealt (`+DmgPct%`) and damage taken reduction (`-RedPct%`) via combat hooks rather than altering `MaxHealth`, preventing any conflict with `mod-global-scaling`'s cached health pools or `mod-epic-bosses`'s affixes.
- **Playerbot-Safe (`mod-playerbots`):** Kill credit automatically resolves through pets and grouped Playerbots (within 100 yd) so human players never lose progress when a bot lands the killing blow. Meanwhile, objective generation, radar loops, and `CHAT_MSG_ADDON` sync strictly target human players (**zero packets sent to Playerbots**).
- **Live Hot-Reloading & Instant Reversibility:** Tune every toggle, goal count, reward amount, Emblem ItemID, and Streak bonus live in RAM via `/gsobj` or `.gsobj set` without touching `mod_global_scaling_objectives.conf`, or run `.reload config` (or click **Restore `.conf`**) to revert immediately.

---

## ✨ Key Features

The module provides **5 independent dynamic objective systems** plus a **Session Streak Reward Engine**, all toggleable and tunable in `mod_global_scaling_objectives.conf` or live in-game via `/gsobj`:

<details>
<summary><strong>1. Overworld Zone Objectives (<code>GlobalScalingObjectives.Zone.*</code>)</strong></summary>

Automatically generates a local combat objective whenever you enter (or score a kill in) a hostile Overworld zone across Vanilla, TBC, or WotLK:
- **Smart Peaceful City Guard:** Scans for living hostile creatures within 180 yd before starting, ensuring peaceful capital cities and sanctuaries never clutter your tracker with impossible objectives.
- **Two Dynamic Objective Types:**
  - **Zone Skirmish:** Defeat `Zone.KillCount` (default `12`) hostile enemies in the current zone.
  - **Elite Purge:** Rolls automatically (`Zone.EliteChancePct = 25%`) when at least 2 Elites/Rares are present nearby, tasking you with defeating `Zone.EliteCount` (default `4`) Elites or Rares.
- **Rerollable Anytime:** Finished a zone objective or want a fresh one? Click **Reroll** on the Tracker HUD or run `.gsobj reroll zone`.

</details>

<details>
<summary><strong>2. Overworld Wanted Bounty Hunts & Live Compass Radar (<code>GlobalScalingObjectives.Bounty.*</code>)</strong></summary>

Track down a live, empowered **Wanted Target** in your current Overworld zone (`Scan Bounty` button or `.gsobj bounty scan`):
- **Priority Target Selection:** Scans living hostile creatures within `Bounty.ScanRadius` (default `250 yd`, configurable `50–500 yd`), prioritizing **Rares / Rare Elites / World Bosses**, then **Elites**, then **Normal** hostile mobs.
- **Safe Combat Empowerment & Visual Aura:** Marks the chosen target with a configurable cosmetic aura (`Bounty.AuraSpellId = 46231` Intense Fire by default; `0` to disable) and empowers it via damage/reduction hooks (`+15%` damage dealt, `-15%` damage taken) without altering `MaxHealth`. Automatically cleans up the aura if the bounty is cancelled or despawns.
- **Real-Time Compass Radar (2-Second Updates):** Continuously tracks the target's exact distance in yards, 8-way compass direction (`N`, `NE`, `E`, `SE`, `S`, `SW`, `W`, `NW`), and live HP percentage directly inside `GlobalScalingObjectivesUI`.

</details>

<details>
<summary><strong>3. Dungeon & Raid Instance Objectives (<code>GlobalScalingObjectives.Dungeon.*</code> & <code>Raid.*</code>)</strong></summary>

Automatically assigns an instance clear objective when entering any 5-man Dungeon (including UBRS, Map `229`) or Raid across Vanilla, TBC, and WotLK:
- **Dungeon Expedition:** Defeat `Dungeon.TrashCount` (default `20`, set `0` for bosses-only) trash mobs and `Dungeon.BossCount` (default `2`) dungeon bosses.
- **Raid Conquest:** Defeat `Raid.BossCount` (default `3`) raid bosses.
- **Anti-Duplicate Instance Guard:** Tracks completed `InstanceId`s per session so re-entering an already-cleared lockout will not re-award the same instance objective. Battlegrounds and Arenas are strictly excluded.

</details>

<details>
<summary><strong>4. Daily Contracts (<code>GlobalScalingObjectives.Daily.*</code>)</strong></summary>

Provides a deterministic daily rotation of **`Daily.Count` (1–3, default `3`)** server-wide contracts drawn from **12 varied templates**:
- *Skirmisher* (Slay 25 enemies)
- *Creature Type Hunts* (Beasts, Demons, Undead, Humanoids, Elementals, Dragonkin)
- *Elite Hunter* (Slay 8 Elites or Rares)
- *Dungeon Explorer* (Defeat 3 Dungeon Bosses) & *Raid Conqueror* (Defeat 2 Raid Bosses)
- *Bounty Tracker* (Complete 2 Bounty Hunts) & *Zone Liberator* (Complete 2 Zone Objectives)
- **Live Reroll:** Run `.gsobj reroll daily` or click **Reroll Dailies** in `/gsobj` to draw a fresh set of contracts immediately.

</details>

<details>
<summary><strong>5. Rewards & Session Streak Engine (<code>GlobalScalingObjectives.Rewards.*</code> & <code>Streak.*</code>)</strong></summary>

Every completed objective grants customizable rewards directly to your character:
- **Gold:** Independently configurable per objective type (`Zone = 25g`, `Bounty = 40g`, `Dungeon = 60g`, `Raid = 120g`, `Daily = 50g`).
- **Emblems / Currency Tokens (`Rewards.EmblemItemId`):** Awards any valid AzerothCore Item ID (default `49426` = **Emblem of Frost**; 1-click presets in `/gsobj rewards` for **Emblem of Triumph `47241`** or **`0` to disable**), with configurable counts per objective type (`1` / `2` / `3` / `5` / `2`).
- **Leveling XP (`Rewards.XP.Enable = 1`):** Characters below max level also receive scaled `QuestXP.dbc` experience multiplied by the server's `Rate.XP.Quest`.
- **Session Streak Bonus (`Streak.Enable = 1`):** Chaining completed objectives builds a session streak (`+10%` Gold & XP per stack, up to `5` stacks = **`+50%`**, all configurable live in RAM). Resets on logout or manually via `.gsobj resetstreak`.

</details>

---

## 🧩 Companion Client Addon (`GlobalScalingObjectivesUI`) — Optional & Recommended

While `mod-global-scaling-objectives` is **100% plug-and-play server-side** and works even if players install nothing, **installing the included `GlobalScalingObjectivesUI` Lua addon (`addons/GlobalScalingObjectivesUI/`) is strongly recommended** to track objectives, follow your Bounty radar, and tune rewards live in-game with zero MPQ patches (`GlobalScalingObjectives.AddonSync = 1`, prefix `GSO`, zero packets sent to Playerbots):

- **Movable Floating Objectives Tracker HUD (`/gsobj hud`):** Compact World-Quest-style overlay displaying active Zone/Dungeon/Raid progress, live **Wanted Bounty compass radar** (`distance yd + direction + HP%`), Daily Contracts, active **Streak multiplier**, and quick `Panel` / `Bounty` / `Reroll` buttons.
- **5-Tab Control Panel (`/gsobj` or `/gso`):**
  - **Active:** Full breakdown of your active Zone Objective, Wanted Bounty radar, Instance Objective, Daily Contracts, Streak status, and 1-click actions (`Scan Bounty`, `Clear Bounty`, `New Zone Obj`, `Reroll Dailies`, `Toggle Tracker`, `Resync Now`, `Module ON/OFF`, `.reload config`).
  - **Config (`/gsobj config` — Admin Live RAM Tuning):** 1-click toggles for all 9 module/system flags (`Zone Obj`, `Bounties`, `Dungeons`, `Raids`, `Dailies`, `AutoGen`, `ChatMsg`, `QuestXP`, `Streak`) plus live numeric editors for kill goals, bounty scan radius, bounty combat buff `%`, bounty aura Spell ID, instance quotas, and daily count — with a 1-click **Restore `.conf`** button.
  - **Rewards (`/gsobj rewards` — Admin Live RAM Tuning):** Change `Emblem ItemID` (with 1-click **Frost `49426`**, **Triumph `47241`**, and **None `0`** presets), tune Gold and Emblem amounts for all 5 objective types, and adjust Streak `+%` & Max stacks live in RAM.
  - **Stats (`/gsobj stats`):** Session summary tracking active streak, total objectives completed (broken down by Zone, Bounty, Instance, and Daily), total Gold earned, and total Emblems earned.
  - **Options:** Independently toggle the Floating Tracker HUD, HUD lock, Wanted Bounty tooltip highlight, celebration toasts, sounds, Minimap button, window position reset, and `/gsobj demo` preview mode.
- **Draggable Minimap Button (`135°` default), Celebration Toasts, Bounty Tooltips & Blizzard `Interface → AddOns` Panel:** Sits cleanly on the minimap arc alongside `GlobalScalingLootUI` (`225°`), `GlobalScalingUI` (`195°`), and `EpicBossesUI` (`165°`), pops a clickable toast upon completing any objective, stamps `[OBJ] WANTED BOUNTY TARGET!` onto your active bounty's tooltip, and integrates natively under **Interface → AddOns → Global Scaling Objectives**.

---

## 🛠️ In-Game Commands (`.gsobj` & `/gsobj`)

<details>
<summary><strong>Click to view all server <code>.gsobj</code> and client addon <code>/gsobj</code> commands</strong></summary>

### Server Commands (`.gsobj`)

| Command | Security Level | Description |
| :--- | :--- | :--- |
| `.gsobj info` | Player | Displays module status, active objective systems, configured Emblem ItemID, and Streak bonus settings. |
| `.gsobj status` | Player | Prints all of your active objectives (Zone, Bounty + compass/HP%, Dungeon/Raid, Daily Contracts) and your session Streak. |
| `.gsobj bounty [scan\|clear]` | Player | Scans for a new Wanted Bounty target in your current Overworld zone (`scan`, default) or cancels your active bounty (`clear`). |
| `.gsobj reroll [zone\|bounty\|daily\|all]` | Player | Rerolls your Overworld Zone Objective (`zone`, default), Wanted Bounty (`bounty`), Daily Contracts (`daily`), or all of them (`all`). |
| `.gsobj resetstreak` | Player | Resets your current session Streak back to `0`. |
| `.gsobj sync` | Player | Called automatically by `GlobalScalingObjectivesUI` on login and zone change to subscribe to live `CHAT_MSG_ADDON` (`GSO`) updates. |
| `.gsobj toggle` | Administrator | Toggles `mod-global-scaling-objectives` ON or OFF live in RAM. |
| `.gsobj set <key> [value]` | Administrator | Live RAM-only tuning of all 32 configuration keys (never writes to `.conf`). Run `.gsobj set` with no arguments to list all keys: **Toggles** (`zone`, `bounty`, `dungeon`, `raid`, `daily`, `autogen`, `chat`, `xp`, `streak`), **Goals** (`zonekills`, `zoneelites`, `bountyrad`, `bountydmg`, `bountyred`, `bountyaura`, `duntrash`, `dunboss`, `raidboss`, `dailycount`), and **Rewards** (`emblemid`, `zonegold`, `zoneemb`, `bountygold`, `bountyemb`, `dungold`, `dunemb`, `raidgold`, `raidemb`, `dailygold`, `dailyemb`, `streakpct`, `streakmax`). |

### Client Addon Commands (`/gsobj` or `/gso`)

| Command | Description |
| :--- | :--- |
| `/gsobj` | Opens or closes the **Global Scaling Objectives UI** control panel (also via Minimap note button or **Interface → AddOns → Global Scaling Objectives**). |
| `/gsobj config` | Opens the **Config** (Live RAM Tuning) tab directly. |
| `/gsobj rewards` | Opens the **Rewards & Streak** tuning tab directly. |
| `/gsobj stats` | Opens the **Session Stats** tab directly. |
| `/gsobj hud` | Toggles the movable **Floating Objectives Tracker HUD** ON or OFF. |
| `/gsobj bounty` | Shortcut for `.gsobj bounty scan`. |
| `/gsobj reroll` | Shortcut for `.gsobj reroll zone`. |
| `/gsobj sync` | Requests a fresh full sync from the server. |
| `/gsobj demo` | Displays a preview Floating Tracker HUD and sample completion toast to position your UI. |
| `/gsobj minimap` | Toggles the Minimap button ON or OFF. |

</details>

---

## ⚙️ Configuration Overview (`mod_global_scaling_objectives.conf.dist`)

<details>
<summary><strong>Click to view key configuration options & defaults</strong></summary>

```ini
[worldserver]
[GlobalScalingObjectives]

GlobalScalingObjectives.Enable              = 1
GlobalScalingObjectives.AddonSync           = 1
GlobalScalingObjectives.AnnounceChat        = 1
GlobalScalingObjectives.AutoGenerateOnEnter = 1
GlobalScalingObjectives.ExcludedMaps        = ""

# 1. Overworld Zone Objectives
GlobalScalingObjectives.Zone.Enable         = 1
GlobalScalingObjectives.Zone.KillCount      = 12
GlobalScalingObjectives.Zone.EliteCount     = 4
GlobalScalingObjectives.Zone.EliteChancePct = 25

# 2. Overworld Wanted Bounty Hunts
GlobalScalingObjectives.Bounty.Enable       = 1
GlobalScalingObjectives.Bounty.ScanRadius   = 250
GlobalScalingObjectives.Bounty.DmgPct       = 15
GlobalScalingObjectives.Bounty.RedPct       = 15
GlobalScalingObjectives.Bounty.AuraSpellId  = 46231

# 3. Dungeon & Raid Objectives
GlobalScalingObjectives.Dungeon.Enable      = 1
GlobalScalingObjectives.Dungeon.TrashCount  = 20
GlobalScalingObjectives.Dungeon.BossCount   = 2
GlobalScalingObjectives.Raid.Enable         = 1
GlobalScalingObjectives.Raid.BossCount      = 3

# 4. Daily Contracts
GlobalScalingObjectives.Daily.Enable        = 1
GlobalScalingObjectives.Daily.Count         = 3

# 5. Rewards & Session Streak
GlobalScalingObjectives.Rewards.EmblemItemId = 49426  # 49426=Frost, 47241=Triumph, 0=Disabled
GlobalScalingObjectives.Rewards.XP.Enable    = 1
GlobalScalingObjectives.Rewards.Zone.Gold    = 25
GlobalScalingObjectives.Rewards.Zone.Emblems = 1
GlobalScalingObjectives.Rewards.Bounty.Gold  = 40
GlobalScalingObjectives.Rewards.Bounty.Emblems = 2
GlobalScalingObjectives.Rewards.Dungeon.Gold = 60
GlobalScalingObjectives.Rewards.Dungeon.Emblems = 3
GlobalScalingObjectives.Rewards.Raid.Gold    = 120
GlobalScalingObjectives.Rewards.Raid.Emblems = 5
GlobalScalingObjectives.Rewards.Daily.Gold   = 50
GlobalScalingObjectives.Rewards.Daily.Emblems = 2

GlobalScalingObjectives.Streak.Enable       = 1
GlobalScalingObjectives.Streak.BonusPct     = 10
GlobalScalingObjectives.Streak.Max          = 5
```

</details>

---

## ⚙️ Installation & Usage

### 1. Server Module Installation
1. Clone or copy the `mod-global-scaling-objectives` folder into your AzerothCore `modules/` directory:
   ```bash
   cd /path/to/azerothcore-wotlk/modules
   git clone https://github.com/mama128/mod-global-scaling-objectives.git mod-global-scaling-objectives
   ```
2. Re-run **CMake** (Configure & Generate) and compile `worldserver`.
3. Copy `conf/mod_global_scaling_objectives.conf.dist` into your server's `configs/modules/` directory and rename it to `mod_global_scaling_objectives.conf`.
4. Start `worldserver` and customize `mod_global_scaling_objectives.conf` (or tune live in-game via `/gsobj`).

### 2. Client Companion Addon Installation (Optional & Recommended)
1. Copy the folder `addons/GlobalScalingObjectivesUI/` from this repository into your WoW 3.3.5a client:
   ```text
   <WoW_3.3.5a>/Interface/AddOns/GlobalScalingObjectivesUI/
   ```
2. Launch WoW, click **AddOns** on the character selection screen, and enable **Global Scaling Objectives UI**.
3. Log in, click the Minimap note button (or type `/gsobj` / open **Interface → AddOns → Global Scaling Objectives**), and verify the status reads **Synced**.

---

## Compatibility & License

- **Core:** AzerothCore WotLK 3.3.5a
- **Companion:** [`mod-global-scaling`](https://github.com/mama128/mod-global-scaling) (optional, zero hard C++ dependency)
- **Compatible with:** `mod-playerbots`, `mod-global-scaling-loot`, `mod-epic-bosses`, `mod-class-balancing`, solo play, and group/raid play
- **License:** GNU AGPL v3
