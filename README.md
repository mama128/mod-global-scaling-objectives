# mod-global-scaling-objectives (AzerothCore 3.3.5a)

![mod-global-scaling-objectives](https://raw.githubusercontent.com/mama128/mod-global-scaling/main/banner.png)

**Standalone dynamic objectives companion module for [`mod-global-scaling`](https://github.com/mama128/mod-global-scaling) (AzerothCore 3.3.5a).**

`mod-global-scaling-objectives` brings a dynamic, World-Quest-inspired progression loop to Azeroth, Outland, Northrend, Dungeons, and Raids. It automatically generates **Overworld Zone Objectives** (Skirmishes & Elite Purges), **3-Tier Wanted Bounty Hunts** (TempSummon Nemesis carriers with `BountyBlankAI`, **2–10 Boss Grand Councils** with optional `SharedHealth`, **Boss CC Immunity (`Rank >= 3`)**, **Council Spell Pacing**, **Massive Army Battles** with concentric infantry rings, countdown timers with in-combat grace, **8 live-tunable champion affixes**, **VMAP anti-clipping & city/sanctuary-protected spawning**, and **700+ hot-reloadable `.ini` presets**), **Dungeon & Raid Instance Objectives**, **Daily Contracts**, and **Level-Aware Session Streak & XP Bonus Rewards** (level-scaled Gold, per-objective `QuestXP.dbc` multipliers + passive `OnPlayerGiveXP` kill/bounty/buff XP bonuses, level-gated Emblems/Tokens, and optional Custom Item Rewards), plus **Smooth Stepped Weather & Dual-Layer Camera Shake Atmosphere FX** — **100% in server RAM, with zero SQL modifications and zero client MPQ patches**.

It also ships with an **optional (but strongly recommended) lightweight Lua client addon (`addons/GlobalScalingObjectivesUI/`)** that syncs in real time via `CHAT_MSG_ADDON` (prefix `GSO`, **zero packets sent to Playerbots**) to provide a movable **Floating Objectives Tracker HUD** with live Bounty compass radar and 1-click `Target` / `Arrow` buttons, a **Smart Cold-to-Hot Bounty Direction Arrow** (tracks closest Council boss + nearby free world bounties, auto-hides in combat), a **7-tab Control Panel (`/gsobj`)** featuring an interactive **Preset Browser & Bestiary** tab, an **Affixes Quick Pool & Live Tester** tab, **live RAM-only Config & Rewards tuning** (no `.conf` editing required), `.ini` pack export/reload actions, completion celebration toasts, multi-GUID Wanted Bounty & Council creature tooltip highlights, session statistics, and a native **Interface → AddOns** options panel.

> **Zero Hard Dependency — Strongly Recommended with `mod-global-scaling`:** This module compiles and runs completely independently with no hard C++ dependency on `mod-global-scaling`, `mod-global-scaling-loot`, or `mod-epic-bosses`. However, **pairing it with [`mod-global-scaling`](https://github.com/mama128/mod-global-scaling) is strongly recommended** to properly tune encounter difficulty and make Wanted Bounties, Multi-Boss Councils, and Army Battles feel like genuine mini-dungeons or raids — without `mod-global-scaling`, encounters on stock stats may feel far too easy. Wanted Bounty combat buffs use damage/reduction hooks instead of modifying `MaxHealth`, and `Bounty.MaxHitPctHP` caps single-hit damage after all scaling hooks, guaranteeing 100% compatibility with `mod-global-scaling`.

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

- **Zero Database, DBC, or MPQ Modifications:** Nothing is written to or altered in your `acore_world` or `acore_characters` databases, and no client `.dbc` / MPQ patch is required. Active objectives, leased RAM carrier shells, bounty empowerment, daily contract progress, and session streaks live cleanly in server RAM, while earned Gold, XP, Emblems, and per-GUID bonus loot are awarded via AzerothCore's native APIs and saved normally.
- **100% Compatible with `mod-global-scaling` & `mod-epic-bosses`:** Wanted Bounty targets receive configurable damage dealt (`+DmgPct%`) and damage taken reduction (`-RedPct%`) via combat hooks rather than altering `MaxHealth`, and an anti-one-shot ceiling (`Bounty.MaxHitPctHP = 35`) paired with `Bounty.CouncilSpellPacingMs = 2800` protects players from scaling spikes and simultaneous multi-boss AoE overlaps without dulling encounter tension.
- **Playerbot-Safe (`mod-playerbots`):** Uses a portable SFINAE session guard (`IsHeadless()` / `IsBot()` + address filtering) so hundreds of background Playerbots never trigger `AutoSpawn` or exhaust the RAM carrier pool, while human players still receive full kill credit when pets or grouped Playerbots land the killing blow within 100 yd (**zero `CHAT_MSG_ADDON` packets sent to Playerbots**).
- **Live Hot-Reloading & Instant Reversibility:** Tune every toggle, goal count, reward amount, Emblem ItemID, council pacing window, and Streak bonus live in RAM via `/gsobj` or `.gsobj set`, reload/export `.ini` bounty packs with `.gsobj reload` / `.gsobj export`, or run `.reload config` (or click **Restore `.conf`**) to revert immediately.

---

## ✨ Key Features

The module provides **5 independent dynamic objective systems** plus a **Session Streak Reward Engine**, all toggleable and tunable in `mod_global_scaling_objectives.conf` or live in-game via `/gsobj`:

<details>
<summary><strong>1. Overworld Zone Objectives (<code>GlobalScalingObjectives.Zone.*</code>)</strong></summary>

Automatically generates a local combat objective whenever you enter (or score a kill in) a hostile Overworld zone across Vanilla, TBC, or WotLK:
- **Smart Peaceful City & Sanctuary Guard:** Automatically skips all 10 major capitals, sanctuaries, towns, and rested hubs via `AreaTable.dbc` + sanctuary flags, and scans for living hostile creatures within 180 yd before starting so peaceful hubs never clutter your tracker.
- **Two Dynamic Objective Types:**
  - **Zone Skirmish:** Defeat `Zone.KillCount` (default `12`) hostile enemies in the current zone.
  - **Elite Purge:** Rolls automatically (`Zone.EliteChancePct = 25%`) when at least 2 Elites/Rares are present nearby, tasking you with defeating `Zone.EliteCount` (default `4`) Elites or Rares.
- **Rerollable Anytime:** Finished a zone objective or want a fresh one? Click **Reroll** on the Tracker HUD or run `.gsobj reroll zone`.

</details>

<details>
<summary><strong>2. 3-Tier Wanted Bounty Hunts, 10-Boss Councils, Army Battles & Community <code>.ini</code> Packs (<code>GlobalScalingObjectives.Bounty.*</code>)</strong></summary>

Track down or summon **3-Tier Wanted Bounties** (**T1 Lieutenant**, **T2 Champion**, **T3 Nemesis**) with live compass tracking and hot-reloadable `.ini` presets:
- **TempSummon Nemesis Carriers (`SpawnMode = 1`, Default):** Leases clean unused `rank = 0` `CreatureTemplate` shells at startup (pool of 200 shells), applies RAM-only name/title/type/rank/stats/model/weapon overrides with `BountyBlankAI`, and restores native templates cleanly on despawn, logout, or grid unload (no silent fallback to `Mode 0`; optional pool exhaustion debug logging via `Bounty.LogPoolExhausted`).
- **Boss CC Immunity (`Rank >= 3`) & Tactical Targets:** Skull Bosses (`Rank = 3`) are automatically immune to all crowd-control mechanics and knockbacks on their spawned instance, while Escorts (`Rank 0–1`) and Champion/Lieutenant partners (`Rank 1–2`) remain CC- and interrupt-eligible for tactical control.
- **Neutral-Until-Attacked, Full Squad Rally & Atmosphere FX (`Bounty.Weather.*` & `Bounty.CameraShake.*`):** Spawns start neutral (`NeutralUntilAttacked = 1`, forced neutral inside instances) so leveling players are safe until engaging. Pulling any boss, lieutenant, or escort rallies the entire force alongside aggro sounds, 50% HP morphs, **WeatherVibe-inspired smooth stepped Weather** (ramps IN across Light → Medium → Heavy on aggro and fades OUT cleanly on death/evade/despawn — works seamlessly even with `ActivateWeather = 1` in `worldserver.conf`), and **Dual-Layer Camera Shake** (native `SMSG_CAMERA_SHAKE` pulses + smooth inward-clamped `WorldFrame` shake in `GlobalScalingObjectivesUI` across Spawn / Aggro / 50% HP / Death events).
- **Multi-Boss Grand Councils, Shared Health & Spell Pacing (2–10 Bosses):** Link twin bosses, trios, or full **10-boss Grand Councils** (surpassing ToC 25 Faction Champions) in `.ini` packs using `Partner` and `SharedHealth = 1` (synchronized HP% pool + simultaneous death) or `SharedHealth = 0` (auto-softened independent HP/damage with live radar handoff). `Bounty.CouncilSpellPacingMs` (default `2800` ms) staggers initial casts and paces offensive AoEs across council members so hard-hitting spells stay lethal without stacking 3+ instant-wipe AoEs in the same millisecond.
- **Massive Army Battles & Concentric Formations:** Deploy up to **25 infantry per escort pack** in clean **concentric battalion rings** (`6 -> 12 -> 18 -> 24...`) around a General and Lieutenants, with per-preset `EscortRank`, `EscortHealthMult`, and `EscortDamageMult` so 30–40+ cannon-fodder soldiers fall cleanly to AoE.
- **VMAP Anti-Clipping Spawning, City/Sanctuary Protection, Wild-Mob Immunity & Anti-OS Cap:** Evaluates candidate spawn clearings via 360° 8-ray VMAP line-of-sight checks, terrain slope filtering, underwater rejection, **capital/city/town/sanctuary protection (`Bounty.AllowInCities = 0`, toggleable live via `.gsobj set incities` or `/gsobj config`)**, and overhead bridge/archway detection (`HasOverheadObstruction`), and snaps Council partners & Escorts cleanly inward if pillars, walls, or towns block their formation slot. Flying mounts snap spawns cleanly to terrain (`300 yd` downward lookup), Tier 3 Nemesis bosses prioritize same-zone Level 80 camps, wild NPCs ignore spawned bounties/escorts (`UNIT_FLAG_IMMUNE_TO_NPC`), and `Bounty.MaxHitPctHP` (default `35%` MaxHP/hit) prevents scaling spikes from one-shotting players.
- **8 Revamped & Live-Tunable Champion Affixes (`Bounty.Affixes.*`):** Rolls *Flamebound* (Fire Nova + Ignite DoT), *Frostborn* (Frost Armor + cast-speed slow), *Thornguard* (level-scaled Thorns + melee reflect), *Stormcaller* (9-charge Lightning Shield -> Thunderstorm AoE + knockback), *Shadowveil* (Shadow Shroud + magic reflect + tank lash), *Venomous* (stackable cleansable Poison DoT + Expose Armor), *Arcanebound* (Arcane Explosion + Mind Warp `+100%` mana cost), and *Tidecaller* (Water Shield + killable Healing Tide Totem healing the boss group). Dispellable/charge buffs automatically re-apply after configurable counterplay delays (`DispelReapplyDelayMs` / `Stormcaller.ReapplyDelayMs`, set `0` to disable), every affix parameter is live-tunable in `.conf` or `.gsobj set`, and `.ini` presets support optional thematic `Affixes =` pools.
- **700+ Ready-to-Play `.ini` Presets (`BountiesDir`):** Auto-exports built-in starter packs and `README_CUSTOM_BOUNTIES.ini` under `vanilla/`, `tbc/`, `wotlk/`, and `community/`. Merge the repository's `objectives/bounties/community/` folder to unlock **703 playable presets** across **158 `.ini` files** (including iconic Vanilla/TBC/WotLK raid recreations, outdoor dungeon breakouts, Battleground skirmishes, World Invasions, *What-If...?* timelines, Corrupted Heroes, Redeemed Villains, Genderbended Azeroth Legends, Seasonal & Darkmoon events, Wild West, Ghost Ship Pirates, Samurai & Yokai, Steampunk Clockwork, Egyptian Pharaohs, Norse Ragnarok, Celtic Fae, Gladiators, Mad Alchemists, Arctic Terrors, Desert Nomads, Gothic Vampires, Void Astronomy, Tavern Brawlers, Ancient Jungle Temples, 50+ massive armies, 25+ Grand Councils, Shared-Health Twins, Affix Showcase Trials, and Non-WoW gaming/JRPG/anime/mythic/sci-fi/folklore tributes) and run `.gsobj reload` without restarting.

</details>

<details>
<summary><strong>3. Dungeon & Raid Instance Objectives (<code>GlobalScalingObjectives.Dungeon.*</code> & <code>Raid.*</code>)</strong></summary>

Automatically assigns an instance clear objective when entering any 5-man Dungeon (including UBRS, Map `229`) or Raid across Vanilla, TBC, and WotLK:
- **Dungeon Expedition:** Independently configurable trash (`Dungeon.TrashCount = 20`, set `0` for bosses-only), bosses (`Dungeon.BossCount = 2`), and optional Dungeon Intruder Bounties (`Bounty.AllowInDungeons = 0`).
- **Raid Conquest:** Independently configurable trash (`Raid.TrashCount = 0`, bosses-only by default, up to `200`), bosses (`Raid.BossCount = 3`), and optional Raid Intruder Bounties (`Bounty.AllowInRaids = 0`).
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
<summary><strong>5. Level-Aware Rewards & Session Streak Engine (<code>GlobalScalingObjectives.Rewards.*</code> & <code>Streak.*</code>)</strong></summary>

Every completed objective grants customizable rewards tailored to your character's level:
- **Level-Scaled Gold:** Independently configurable at max level (`Zone = 25g`, `Tier 1 = 35g`, `Tier 2 = 65g`, `Tier 3 = 120g`, `Dungeon = 60g`, `Raid = 120g`, `Daily = 50g`). Characters below max level automatically receive quadratically scaled Gold (`(level / maxLevel)^2`, floor `1g`) to keep the leveling economy balanced.
- **Level-Gated Emblems / Badges & Optional Custom Item Rewards (`Rewards.EmblemItemId` & `Rewards.CustomItem.*`):** Defaults to **`0` (Disabled — Gold & XP only)** for a clean progression baseline. Enable a currency anytime in `.conf` or via 1-click presets in `/gsobj rewards` for **all 5 WotLK Emblems** (`40752`–`49426`) or **TBC Badge of Justice (`29434`)**, and optionally configure a **Custom Item Reward** granted *in addition to* or *replacing* Emblems (with configurable `Count`, `ChancePct`, and objective `Scope`), plus optional per-GUID `DonorLoot` and `BonusItems` from `.ini` presets (currency entries in `.ini` `BonusItems` automatically follow your active `EmblemItemId` and are skipped when set to `0`). **WotLK Emblems** (`40752`, `40753`, `45624`, `47241`, `49426`) automatically require **Level 80+** and **TBC Badge of Justice** (`29434`) requires **Level 70+**.
- **Configurable XP Bonus System (`Rewards.XP.Enable = 1`, Anti-Double-Dipping Guarded):** Characters below max level benefit from:
  - **Per-Objective Completion XP % (`Rewards.*.XPPct`, `0–1000%` on `QuestXP.dbc`):** Independent multipliers for **Zone (`100%`)**, **Bounty T1 (`100%`) / T2 (`150%`) / T3 (`225%`)**, **Dungeon (`150%`)**, **Raid (`250%`)**, and **Daily (`125%`)**, stacked with `Rate.XP.Quest`, Streak, and Affix multipliers.
  - **Passive Kill & Bounty XP (`OnPlayerGiveXP`):** **`XP.KillStreakPct = 5`** (`+5%` creature kill XP per active Streak stack), **`XP.BountyKillPct = 50`** (direct kill XP bonus on Bounties & Escorts: Escort `0.5x`, T1 `1x`, T2 `1.5x`, T3 `2x`), and **`XP.BuffPct = 15` / `BuffDurSec = 600`** (RAM-only temporary `+15%` XP buff for `10 min` granted/refreshed on completing any objective, shown as `[XP+15%]` in the HUD).
- **Session Streak Bonus (`Streak.Enable = 1`):** Chaining completed objectives builds a session streak (`+10%` Gold & XP per stack, up to `5` stacks = **`+50%`**, all configurable live in RAM). Resets on logout or manually via `.gsobj resetstreak`.

</details>

---

## 🤖 Creating Custom `.ini` Bounty Packs with AI (Zero Duplicates)

Because every bounty, council, and army is defined in plain `.ini` files under `configs/modules/objectives/bounties/community/` and hot-reloaded in RAM with `.gsobj reload`, you can easily create unlimited custom encounters using an AI assistant — **without ever generating duplicate section IDs or repeating existing bosses**.

> **⚠️ Strongly Recommended — Do Not Edit Uploader-Provided `.ini` Files:**
> Avoid adding custom presets or editing encounters inside `.ini` files shipped by the repository/uploader (such as the built-in `vanilla/`, `tbc/`, `wotlk/`, or included `community/` packs), because **future pack uploads and updates may overwrite those files and erase your changes**.
> Always create **brand-new `.ini` files** with **unique filenames** (e.g., `configs/modules/objectives/bounties/community/my_custom_pack.ini`), **unique `[Section_ID]` headers**, and **distinct boss names/titles**.

### 1. Export a Compact Index of Your Existing Packs (Windows PowerShell)
Run this 1-line command in PowerShell (adjust the path to your server's `bounties` folder) to generate a lightweight `bounties_index.txt` on your Desktop containing only filenames, `[Section_ID]` headers, `Name`, `Title`, `Tier`, `Model`, `SharedHealth`, and `Partner` lines:

```powershell
Get-ChildItem "C:\Build\bin\RelWithDebInfo\configs\modules\objectives\bounties" -Filter *.ini -Recurse | ForEach-Object { "=== $($_.Name) ==="; Select-String -Path $_.FullName -Pattern '^(\[|Name\s*=|Title\s*=|Tier\s*=|Model\s*=|SharedHealth\s*=|Partner\s*=)' | ForEach-Object { $_.Line } } | Out-File "$env:USERPROFILE\Desktop\bounties_index.txt" -Encoding UTF8
```

*(Linux / macOS equivalent using `grep`:)*
```bash
find configs/modules/objectives/bounties -name "*.ini" -print0 | xargs -0 grep -E '^(\[|Name[[:space:]]*=|Title[[:space:]]*=|Tier[[:space:]]*=|Model[[:space:]]*=|SharedHealth[[:space:]]*=|Partner[[:space:]]*=)' > bounties_index.txt
```

### 2. Generate & Hot-Reload Your New Packs
1. Attach `bounties_index.txt` and `community/README_CUSTOM_BOUNTIES.ini` to your AI prompt and ask for new `.ini` files with your preferred themes (e.g., tactical multi-section councils with `Rank = 3` leaders and `Rank = 2` CC-eligible champions, army battles, or solo T1/T2 patrols).
2. Drop the generated `.ini` files into `configs/modules/objectives/bounties/community/`.
3. Run `.gsobj reload` in-game (zero restart required), then test any encounter immediately with `.gsobj bounty <Section_ID>`.

*(Tip: if you ever want to audit or batch-edit all existing `.ini` files at once, export a full merged file instead:)*
```powershell
Get-ChildItem "C:\Build\bin\RelWithDebInfo\configs\modules\objectives\bounties" -Filter *.ini -Recurse | ForEach-Object { "### FILE: $($_.FullName) ###"; Get-Content $_.FullName; "" } | Out-File "$env:USERPROFILE\Desktop\bounties_full.txt" -Encoding UTF8
```

---

## 🧩 Companion Client Addon (`GlobalScalingObjectivesUI`) — Optional & Recommended

While `mod-global-scaling-objectives` is **100% plug-and-play server-side** and works even if players install nothing, **installing the included `GlobalScalingObjectivesUI` Lua addon (`addons/GlobalScalingObjectivesUI/`) is strongly recommended** to track objectives, follow your Bounty radar, manage `.ini` packs, and tune rewards live in-game with zero MPQ patches (`GlobalScalingObjectives.AddonSync = 1`, prefix `GSO`, zero packets sent to Playerbots):

- **Smart Movable Cold-to-Hot Bounty Direction Arrow (`/gsobj arrow`):** Smooth 60 FPS native 2D compass arrow tracking your active bounty's exact bearing (`0–359°`, 1s server radar) with a Cold-to-Hot distance gradient (Blue `>=180 yd` → Cyan → Green → Yellow → Orange → Pulsing Red `<=10 yd`) and automatic hide during combat. Dynamically follows the **closest living boss** inside multi-boss Councils and optionally tracks **nearby free world bounties** (`[Nearby T#]`) when you have no personal bounty active. Direct mouse shortcuts: `Shift + Left-Click` (Main Panel), `Shift + Right-Click` (Tracker HUD), `Ctrl + Right-Click` / `Middle-Click` (Quick Menu), `Right-Click` (Hide), and `Left-Drag` (Move).
- **Movable Floating Objectives Tracker HUD (`/gsobj hud`):** Compact World-Quest-style overlay displaying active Zone/Dungeon/Raid progress, live **Wanted Bounty compass radar** (`distance yd + direction + HP% + countdown + [X/Y Council/Shared]`), Daily Contracts, active **Streak multiplier**, and quick `Panel` / `Target` (secure `/target` macro) / `Bounty` / `Arrow` buttons.
- **7-Tab Control Panel (`/gsobj` or `/gso`):**
  - **Active:** Full breakdown of your active Zone Objective, Wanted Bounty radar, Instance Objective, Daily Contracts, Streak status, direct **Spawn Preset (ID/Name)** box, and 1-click actions (`Random`, `T1 Solo`, `T2 Champ`, `T3 Nemesis`, `Clear Bounty`, `New Zone Obj`, `Reroll Dailies`, `Toggle Tracker`, `Direction Arrow`, `Reload .ini Packs`, `Module ON/OFF`, `.reload config`).
  - **Presets (`/gsobj presets` / `/gsobj bestiary` — Tab 2):** Interactive on-demand `.ini` Preset Browser & persistent **Bestiary** (`SavedVariables`, zero SQL) with real-time search, **Tier** (`All`/`T1`/`T2`/`T3`), **Type** (`Solo`/`Council`/`Army`), and **Bestiary** (`Unkilled`/`Defeated`) filters, mouse-wheel scrolling, 1-click **`Spawn`**, **`Rnd Match`**, and detailed hover tooltips showing kill counts.
  - **Config (`/gsobj config` — Tab 3, Admin Live RAM Tuning):** 1-click toggles for systems, safety, and Nemesis flags (`Zone Obj`, `Bounties`, `B.Affixes`, `NemesisSpn`, `Neutral`, `Escorts`, `In Cities`, **`In Dungeons`**, **`In Raids`**, `Dun Obj`, `Raid Obj`, `Dailies`, `QuestXP`, `Streak`, `AutoGen`, `Chat Msg`) plus live numeric editors for tier weights, timers, auto-spawn, affix count, **Dungeon Trash/Bosses**, **Raid Trash/Bosses**, **Zone Kills/Elites**, and Daily count — with **Restore `.conf`**.
  - **Affixes (`/gsobj affixes` — Tab 4, Quick Pool Selector & Live Tester):** Live pool status banner, `All (8)` / `None` / `Count: 0-2` / `Clear Boss` controls, full `Spawn T1 / T2 / T3 / Rnd` test bar, 8 trait Toggle + `Solo` force-test buttons with mechanic hover tooltips, archetype pool presets (`Anti-Melee`, `Anti-Caster`, `Elements`, `New 4 Only`), and 8 live RAM tuning fields (`Thorn Refl%`, `Shadow Refl%`, `Storm KB yd`, `Frost Slow%`, `Arcane Mana%`, `Tide Heal%`, `Dispel Re(ms)`, `Storm Re(ms)`).
  - **Rewards (`/gsobj rewards` — Tab 5, Admin Live RAM Tuning):** 1-click presets for **all 5 WotLK Emblems** (*Heroism*, *Valor*, *Conquest*, *Triumph*, *Frost*), **TBC Badge of Justice (`29434`)**, and **None (`0`)**; a dedicated **Custom Item Reward** panel (`Item ID` with live preview, `Qty` where `0` matches token count, `Chance %`, `+ Add to Emblem` vs `Replace Emblem`, and `All` / `Bounties` / `Dun/Raid/T3` / `Non-Bounty` / **`Dungeons Only`** / **`Raids Only`** scope); a clean **4-column table** (`Objective Type | Gold (Lv80) | Tokens | XP % (0-1000)`); and live multipliers for **Affix Bonus**, **Streak Bonus**, **Kill Streak XP%**, **Bounty Kill XP%**, **Obj XP Buff (%)**, and **XP Buff Dur (s)**.
  - **Stats (`/gsobj stats` — Tab 6):** Session summary tracking active streak, total objectives completed, Gold/Emblems earned, loaded `.ini` preset counts (`T1 / T2 / T3`), **Bestiary Collection** progress (`X/Y %`), and 1-click **Reload .ini Packs** / **Export Default .ini Packs** / **Open Preset Browser** / **Reset Bestiary**.
  - **Options & Atmosphere FX (`/gsobj fx` — Tab 7):** Independently toggle the Floating Tracker HUD, HUD lock, Bounty Direction Arrow, auto-hide arrow in combat, nearby free world bounty tracking, arrow lock, per-GUID Wanted Bounty & Council tooltip highlight, celebration toasts, sounds, client Camera Shake toggle & strength `%`, Minimap button, full server RAM **Smooth Weather & Camera Shake** tuning (`In(s)`, `Out(s)`, `Steps`, `W%`, `Shk%`, `Dur(ms)`, `Pulses`, `All T3 Shk`, `Spawn / Aggro / 50% HP / Death` triggers), 1-click **`Test Shake`** & cycling **`Test Weather`** buttons, window position reset, and `/gsobj demo` preview mode.
- **Draggable Minimap Button (`135°` default), Right-Click Quick Menu, Celebration Toasts & Blizzard `Interface → AddOns` Panel:** Sits cleanly on the minimap arc alongside `GlobalScalingLootUI`, `GlobalScalingUI`, and `EpicBossesUI`, supports right-click T1/T2/T3/reload shortcuts, pops a clickable toast upon completing any objective, and integrates natively under **Interface → AddOns → Global Scaling Objectives**.

---

## 🛠️ In-Game Commands (`.gsobj` & `/gsobj`)

<details>
<summary><strong>Click to view all server <code>.gsobj</code> and client addon <code>/gsobj</code> commands</strong></summary>

### Server Commands (`.gsobj`)

| Command | Security Level | Description |
| :--- | :--- | :--- |
| `.gsobj info` | Player | Displays module status, spawn mode, preset count, safety/escort/affix flags, Emblem ItemID, and Streak settings. |
| `.gsobj status` | Player | Prints all of your active objectives (Zone, Tiered Bounty + compass/HP%/timer, Dungeon/Raid, Daily Contracts) and your session Streak. |
| `.gsobj bounty [1\|2\|3\|name\|presets\|clear]` | Player | Spawns a random/tiered/named Wanted Bounty in your current zone, streams the `.ini` catalog to the addon (`presets`), or clears your active bounty (`clear`). |
| `.gsobj reroll [zone\|bounty\|daily\|all]` | Player | Rerolls your Overworld Zone Objective (`zone`, default), Wanted Bounty (`bounty`), Daily Contracts (`daily`), or all of them (`all`). |
| `.gsobj resetstreak` | Player | Resets your current session Streak back to `0`. |
| `.gsobj sync` | Player | Called automatically by `GlobalScalingObjectivesUI` on login and zone change to subscribe to live `CHAT_MSG_ADDON` (`GSO`) updates. |
| `.gsobj toggle` | Administrator | Toggles `mod-global-scaling-objectives` ON or OFF live in RAM. |
| `.gsobj reload` | Administrator | Reloads all `.ini` bounty presets recursively from `BountiesDir` and syncs connected addons. |
| `.gsobj export [force]` | Administrator | Exports default `.ini` starter packs and `README_CUSTOM_BOUNTIES.ini` (`force` overwrites existing files). |
| `.gsobj set <key> [value]` | Administrator | Live RAM-only tuning of all 132 configuration keys/aliases (never writes to `.conf`). Run `.gsobj set` with no arguments to list all keys (including `incities`, `indungeons`, `inraids`, `raidtrash`, `weather*`, `shake*`, `testweather`, `testshake`, `affixpool`, `bossdispelimmune`, `dispelreapply`, all 37 affix keys, `itemid/itemcount/itemchance/itemmode/itemscope`, `zonexp/t1xp..t3xp/dunxp/raidxp/dailyxp/killstreakxp/bountykillxp/xpbuffpct/xpbuffdur`, `maxhitpct`, `councilpacing`). |

### Client Addon Commands (`/gsobj` or `/gso`)

| Command | Description |
| :--- | :--- |
| `/gsobj` | Opens or closes the **Global Scaling Objectives UI** control panel (also via Minimap note button or **Interface → AddOns → Global Scaling Objectives**). |
| `/gsobj presets` *(or `bestiary`)* | Opens the interactive **`.ini` Preset Browser & Bestiary** tab directly. |
| `/gsobj config` | Opens the **Config** (Live RAM Tuning) tab directly. |
| `/gsobj affixes [all\|none\|name]` | Opens the **Affixes** tab (or directly updates the active affix pool if an argument is given). |
| `/gsobj arrow` | Toggles the movable **Cold-to-Hot Bounty Direction Arrow** ON or OFF. |
| `/gsobj rewards` | Opens the **Rewards & Streak** tuning tab directly. |
| `/gsobj stats` | Opens the **Session Stats & Packs** tab directly. |
| `/gsobj fx` *(or `options`)* | Opens the **Options & Atmosphere FX** tab directly. |
| `/gsobj testshake [pct]` | Triggers an immediate Dual-Layer Camera Shake test. |
| `/gsobj testweather [1\|2\|3\|86\|0]` | Smoothly fades in Rain (`1`), Snow (`2`), Sandstorm (`3`), Thunders (`86`), or fades out to clear sky (`0`). |
| `/gsobj hud` | Toggles the movable **Floating Objectives Tracker HUD** ON or OFF. |
| `/gsobj bounty [1\|2\|3\|name]` | Shortcut for `.gsobj bounty`. |
| `/gsobj reroll` | Shortcut for `.gsobj reroll zone`. |
| `/gsobj reload` | Shortcut for `.gsobj reload`. |
| `/gsobj sync` | Requests a fresh full sync from the server. |
| `/gsobj demo` | Displays a preview Floating Tracker HUD and sample completion toast to position your UI. |
| `/gsobj minimap` | Toggles the Minimap button ON or OFF. |

</details>

---

## 🖼️ Showcase

<details>
<summary><strong>Click to view in-game screenshots (Bounties, Councils, Corrupted Heroes & Armies)</strong></summary>

<img width="2867" height="1406" alt="CATA" src="https://github.com/user-attachments/assets/111115c9-6f75-4d27-b31c-0213c1ca2b67" />
<img width="2867" height="1408" alt="MANN" src="https://github.com/user-attachments/assets/8d1c560c-0713-4e78-ae1a-fea49d102644" />
<img width="2866" height="1410" alt="ASPEC" src="https://github.com/user-attachments/assets/31c3a2c3-a939-4025-a3ce-c45f860fdffc" />
<img width="2867" height="1417" alt="XALDIM" src="https://github.com/user-attachments/assets/6613b9e8-f4e2-42b6-856b-6e4e370f0503" />
<img width="2867" height="1412" alt="FALLENALLI" src="https://github.com/user-attachments/assets/09232ff5-5597-4965-9b1b-43fd63bcac08" />
<img width="2867" height="1409" alt="ScourgeEnf" src="https://github.com/user-attachments/assets/afda69a4-21fe-4252-8c49-aa5c3d87f65c" />
<img width="2867" height="1412" alt="Rival Vanguard" src="https://github.com/user-attachments/assets/11462441-9ce7-4279-8cb0-aed253bdedce" />
<img width="2867" height="1411" alt="MurlocEmp" src="https://github.com/user-attachments/assets/71bc171a-7c8b-41c4-8c70-2d231c5dd9ed" />
<img width="2867" height="1409" alt="KhepRa" src="https://github.com/user-attachments/assets/de20d72d-4b8b-46e6-bdb7-9dc3c39a785a" />
<img width="2867" height="1409" alt="AnqEmp" src="https://github.com/user-attachments/assets/bc5fabb4-6070-4401-8560-7f3f56a0f876" />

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
GlobalScalingObjectives.BountiesDir         = "configs/modules/objectives/bounties"
GlobalScalingObjectives.ExcludedMaps        = ""

# 1. Overworld Zone Objectives
GlobalScalingObjectives.Zone.Enable         = 1
GlobalScalingObjectives.Zone.KillCount      = 12
GlobalScalingObjectives.Zone.EliteCount     = 4
GlobalScalingObjectives.Zone.EliteChancePct = 25

# 2. 3-Tier Wanted Bounty Hunts, Councils, Armies & .ini Packs
GlobalScalingObjectives.Bounty.Enable               = 1
GlobalScalingObjectives.Bounty.SpawnMode            = 1
GlobalScalingObjectives.Bounty.NeutralUntilAttacked = 1
GlobalScalingObjectives.Bounty.Escorts.Enable       = 1
GlobalScalingObjectives.Bounty.AllowInCities        = 0
GlobalScalingObjectives.Bounty.AllowInDungeons      = 0
GlobalScalingObjectives.Bounty.AllowInRaids         = 0
GlobalScalingObjectives.Bounty.Tier3.WorldAnnounce  = 1
GlobalScalingObjectives.Bounty.ScanRadius           = 250
GlobalScalingObjectives.Bounty.AuraSpellId          = 46231
GlobalScalingObjectives.Bounty.MaxHitPctHP          = 35
GlobalScalingObjectives.Bounty.LogPoolExhausted     = 1
GlobalScalingObjectives.Bounty.CouncilSpellPacingMs = 2800
GlobalScalingObjectives.Bounty.BossDispelImmune     = 0

# Smooth Weather & Dual-Layer Camera Shake Atmosphere FX
GlobalScalingObjectives.Bounty.Weather.Enable       = 1
GlobalScalingObjectives.Bounty.Weather.FadeInSec    = 6
GlobalScalingObjectives.Bounty.Weather.FadeOutSec   = 8
GlobalScalingObjectives.Bounty.Weather.Steps        = 5
GlobalScalingObjectives.Bounty.Weather.IntensityPct = 100
GlobalScalingObjectives.Bounty.Weather.Radius       = 120
GlobalScalingObjectives.Bounty.CameraShake.Enable       = 1
GlobalScalingObjectives.Bounty.CameraShake.IntensityPct = 100
GlobalScalingObjectives.Bounty.CameraShake.DurationMs   = 1200
GlobalScalingObjectives.Bounty.CameraShake.Pulses       = 2
GlobalScalingObjectives.Bounty.CameraShake.Events       = 7
GlobalScalingObjectives.Bounty.CameraShake.AllT3        = 1
GlobalScalingObjectives.Bounty.Affixes.Enable       = 1
GlobalScalingObjectives.Bounty.Affixes.Count        = 1
GlobalScalingObjectives.Bounty.Affixes.Pool         = "all"
GlobalScalingObjectives.Bounty.Affixes.DispelReapplyDelayMs = 20000
# Plus 36 fine-grained per-affix tuning keys (Thornguard/Shadowveil/Frostborn/Stormcaller/Venomous/Flamebound/Arcanebound/Tidecaller)
GlobalScalingObjectives.Bounty.Tier1.Rank           = 1
GlobalScalingObjectives.Bounty.Tier2.Rank           = 2
GlobalScalingObjectives.Bounty.Tier3.Rank           = 3
GlobalScalingObjectives.Bounty.Tier1.HealthMod      = 1.5
GlobalScalingObjectives.Bounty.Tier2.HealthMod      = 2.5
GlobalScalingObjectives.Bounty.Tier3.HealthMod      = 4.0

# 3. Dungeon & Raid Objectives
GlobalScalingObjectives.Dungeon.Enable     = 1
GlobalScalingObjectives.Dungeon.TrashCount = 20
GlobalScalingObjectives.Dungeon.BossCount  = 2
GlobalScalingObjectives.Raid.Enable        = 1
GlobalScalingObjectives.Raid.TrashCount    = 0
GlobalScalingObjectives.Raid.BossCount     = 3

# 4. Daily Contracts
GlobalScalingObjectives.Daily.Enable = 1
GlobalScalingObjectives.Daily.Count  = 3

# 5. Rewards & Session Streak
GlobalScalingObjectives.Rewards.EmblemItemId          = 0
GlobalScalingObjectives.Rewards.CustomItem.Id         = 0
GlobalScalingObjectives.Rewards.CustomItem.Count      = 1
GlobalScalingObjectives.Rewards.CustomItem.ChancePct  = 100
GlobalScalingObjectives.Rewards.CustomItem.Mode       = 0
GlobalScalingObjectives.Rewards.CustomItem.Scope      = 0
GlobalScalingObjectives.Rewards.XP.Enable        = 1
GlobalScalingObjectives.Rewards.XP.KillStreakPct = 5
GlobalScalingObjectives.Rewards.XP.BountyKillPct = 50
GlobalScalingObjectives.Rewards.XP.BuffPct       = 15
GlobalScalingObjectives.Rewards.XP.BuffDurSec    = 600
GlobalScalingObjectives.Rewards.Zone.XPPct       = 100
GlobalScalingObjectives.Rewards.Bounty.Tier1.XPPct = 100
GlobalScalingObjectives.Rewards.Bounty.Tier2.XPPct = 150
GlobalScalingObjectives.Rewards.Bounty.Tier3.XPPct = 225
GlobalScalingObjectives.Rewards.Dungeon.XPPct    = 150
GlobalScalingObjectives.Rewards.Raid.XPPct       = 250
GlobalScalingObjectives.Rewards.Daily.XPPct      = 125
GlobalScalingObjectives.Streak.Enable        = 1
GlobalScalingObjectives.Streak.BonusPct      = 10
GlobalScalingObjectives.Streak.Max           = 5
```

</details>

---

## ⚙️ Installation & Upgrading

### 1. Server Module Installation
1. Clone or copy the `mod-global-scaling-objectives` folder into your AzerothCore `modules/` directory:
   ```bash
   cd /path/to/azerothcore-wotlk/modules
   git clone https://github.com/mama128/mod-global-scaling-objectives.git mod-global-scaling-objectives
   ```
2. Re-run **CMake** (Configure & Generate) and compile `worldserver`.
3. Copy `conf/mod_global_scaling_objectives.conf.dist` into your server's `configs/modules/` directory and rename it to `mod_global_scaling_objectives.conf`.
4. Start `worldserver` once so the module auto-generates the default starter `.ini` packs inside your server's `configs/modules/objectives/bounties/` folder (`vanilla/`, `tbc/`, `wotlk/`, and `community/README_CUSTOM_BOUNTIES.ini`).
5. **Install the included Community Bounty Packs (Recommended — 703 presets):** Copy and **merge** the `objectives/bounties/community/` folder from this repository's root into your server's `configs/modules/objectives/bounties/community/` directory (so both the auto-generated `README_CUSTOM_BOUNTIES.ini` and all included packs sit together), then run `.gsobj reload` in-game or in the console (no restart needed). *(Never add your own custom presets inside uploader-provided `.ini` files — always create new `.ini` files with unique filenames and `[Section_ID]` headers/titles so updates never overwrite your work.)*
6. Customize `mod_global_scaling_objectives.conf` if desired (or tune settings live in RAM via `/gsobj` or `.gsobj set`).

### 2. Client Companion Addon Installation (Optional & Recommended)
1. Copy the folder `addons/GlobalScalingObjectivesUI/` from this repository into your WoW 3.3.5a client:
   ```text
   <WoW_3.3.5a>/Interface/AddOns/GlobalScalingObjectivesUI/
   ```
2. Launch WoW, click **AddOns** on the character selection screen, and enable **Global Scaling Objectives UI**.
3. Log in, click the Minimap note button (or type `/gsobj` / open **Interface → AddOns → Global Scaling Objectives**), and verify the status reads **Synced**.

### Upgrading to v2.3.1
- Replace `src/GlobalScalingObjectives.cpp` (and ensure `src/GlobalScalingObjectives.hpp` is up to date from v2.3.0+), rebuild the **`modules`** target in Visual Studio (`RelWithDebInfo`), then build **`worldserver`** (includes `#if __has_include("WorldConfig.h")` compatibility for the latest AzerothCore cores).
- Merge `conf/mod_global_scaling_objectives.conf.dist` into your active `configs/modules/mod_global_scaling_objectives.conf` (splits `AllowInInstances` into **`Bounty.AllowInDungeons`** / **`Bounty.AllowInRaids`**, adds **`Raid.TrashCount`**, and syncs all v2.3.0+ keys — zero inline `#` comments).
- Update `addons/GlobalScalingObjectivesUI/` in your WoW 3.3.5a client (`Interface/AddOns/GlobalScalingObjectivesUI/`) to **v2.3.1** and run `/reload` to enable the separated **`In Dungeons`** / **`In Raids`** toggles, **`Raid Trash`**, **`Zone Elites`**, and `CustomItem.Scope` **Dungeons Only / Raids Only**.
- **Merge** the 15 new `.ini` files from `objectives/bounties/community/` into your server's `configs/modules/objectives/bounties/community/` directory (bringing the library to **703 playable presets** across **158 `.ini` files**) and run `.gsobj reload` in-game (then click **Sync List** in `/gsobj presets`).

---

## Compatibility & License

- **Core:** AzerothCore WotLK 3.3.5a (build `12340`)
- **Footprint:** 100% RAM-only — zero core patches, zero SQL writes, zero client DBC/MPQ edits (leased RAM carrier shells restore cleanly on despawn/unload)
- **Client Addon:** Optional `GlobalScalingObjectivesUI` (`CHAT_MSG_ADDON`, prefix `GSO`, zero packets sent to Playerbots); 100% functional server-side without the addon
- **Companion:** [`mod-global-scaling`](https://github.com/mama128/mod-global-scaling) (optional, zero hard C++ dependency — **strongly recommended** to properly tune encounter difficulty to mini-dungeon/raid standards; combat buffs avoid `MaxHealth` conflicts and `MaxHitPctHP` runs post-scaling)
- **Compatible Modules & Playstyles:**
  - Full ecosystem synergy: [`mod-global-scaling-loot`](https://github.com/mama128/mod-global-scaling-loot), [`mod-epic-bosses`](https://github.com/mama128/mod-epic-bosses), and [`mod-class-balancing`](https://github.com/mama128/mod-class-balancing)
  - `mod-playerbots` (portable SFINAE `IsHeadless()` / `IsBot()` filtering + shared group kill credit), solo play, and group/raid play
- **License:** [GNU AGPL v3](https://www.gnu.org/licenses/agpl-3.0.en.html)

