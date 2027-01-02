# Changelog — mod-global-scaling-objectives

All notable changes to **`mod-global-scaling-objectives`** are documented in this file.

---

## [v2.3.1] - 2027-01-02 — Dungeon/Raid Split, 700+ Bounty Presets, Full `.conf.dist` Sync & AzerothCore `WorldConfig.h` Compatibility

### Added
- **15 Brand-New Varied Community `.ini` Packs (+60 Playable Presets -> 703 Total Across 158 `.ini` Files):**
  - Covers Wild West Outlaws (`wild_west_outlaws_and_frontier.ini`), Ghost Ship Pirates (`pirates_of_the_high_seas_and_ghost_ships.ini`), Feudal Samurai & Yokai (`feudal_samurai_shogunate_and_yokai.ini`), Steampunk Clockwork (`steampunk_clockwork_expedition.ini`), Egyptian Pharaohs (`egyptian_sand_dynasty_and_pharaohs.ini`), Norse Ragnarok (`norse_ragnarok_and_valhalla_trials.ini`), Celtic Fae & Drust Witchcraft (`celtic_fae_and_drust_witchcraft.ini`), Gladiators (`gladiators_of_the_blood_sands.ini`), Mad Alchemists (`mad_alchemists_and_plague_apothecaries.ini`), Arctic Terrors (`frozen_expedition_and_arctic_terrors.ini`), Desert Nomads (`desert_caravan_and_nomad_raiders.ini`), Gothic Vampires & Gargoyles (`gothic_vampire_castle_and_gargoyles.ini`), Void Astronomy (`void_astronomy_and_star_eaters.ini`), Tavern Brawlers (`tavern_brawlers_and_kitchen_nightmares.ini`), and Ancient Jungle Temples (`ancient_jungle_temples_and_idols.ini`) — adding `15 T1`, `23 T2`, and `22 T3` playable encounters (`137` new sections total, zero duplicate IDs).
- **Independent Dungeon & Raid Settings:**
  - Split `Bounty.AllowInInstances` into **`Bounty.AllowInDungeons = 0`** and **`Bounty.AllowInRaids = 0`** (legacy `AllowInInstances` remains supported as a fallback default, and `.gsobj set ininstances` toggles both).
  - Added **`Raid.TrashCount = 0`** (`0`–`200`, `0` = bosses only, live RAM `.gsobj set raidtrash <N>`) to configure Raid trash independently from `Dungeon.TrashCount`.
  - Extended **`Rewards.CustomItem.Scope`** with **`4 = Dungeons Only`** and **`5 = Raids Only`** (`statBucket` `3` vs `5`, live `.gsobj set itemscope <dungeons|raids>`).
  - Updated `GlobalScalingObjectivesUI` Tab 3 (`Config`) with side-by-side **`In Dungeons`** and **`In Raids`** toggles, **`Raid Trash` / `Raid Bosses`**, and **`Zone Elites`**, and updated `SchedulePlayerRadarLoop` to skip auto-spawn creature scanning inside Dungeons or Raids when disabled for that environment.
- **Custom `.ini` Safety Recommendation in `README.md` & Embedded `README_CUSTOM_BOUNTIES.ini`:**
  - Prominently advises users not to add custom presets inside uploader-provided `.ini` files (which may be overwritten on future pack updates) and instead create brand-new `.ini` files with unique filenames, unique `[Section_ID]` headers, and distinct titles.

### Fixed & Changed
- **AzerothCore `WorldConfig.h` Compatibility:** Added guarded `#if __has_include("WorldConfig.h")` include after `World.h` in `src/GlobalScalingObjectives.cpp`.
- **Complete `.conf.dist` Parity:** Added all 24 missing v2.3.0/v2.3.1 config keys (`Bounty.AllowInCities`, `Bounty.Weather.*`, `Bounty.CameraShake.*`, `Rewards.*.XPPct`, `Rewards.XP.*`) and Silvermoon/Exodar in `ExcludedZones` to `conf/mod_global_scaling_objectives.conf.dist` with zero inline `#` comments.
- **Version Bump (`v2.3.1`):** Updated version labels in `GlobalScalingObjectives.cpp`, `GlobalScalingObjectivesUI.lua`, `GlobalScalingObjectivesUI.toc`, and `mod_global_scaling_objectives.conf.dist`.

---

## [v2.3.0] - 2027-01-02 — Preset Browser & Bestiary, Smooth Weather & Camera Shake FX, Configurable XP Bonuses, City Protection, VMAP Spawner, Custom Item Rewards & 640+ `.ini` Presets

### Added
- **Interactive `.ini` Preset Browser & Client-Side Bestiary (`/gsobj` Tab 2 — `Presets` / `/gsobj presets` / `/gsobj bestiary`):**
  - On-demand, gently paced server catalog streaming (`SendAddonPresetCatalog` via `.gsobj bounty presets`, `<= 215` bytes/packet in bursts of 12 every `80 ms` — zero login overhead or chat disconnect risk).
  - Real-time search bar (matches Display Name or `Section_ID`), **Tier** filters (`All` / `T1` / `T2` / `T3`), **Encounter Type** filters (`All Types` / `Solo` / `Council` / `Army`), and **Bestiary Status** filters (`All` / `Unkilled` / `Defeated`).
  - Mouse-wheel scrollable list with 1-click **`Spawn`** per row, **`Rnd Match`** (spawns a random encounter from your current filter), **`Clear Boss`**, and detailed hover tooltips (exact Preset ID, encounter composition, kill count & last kill date).
  - **Persistent Bestiary (`GlobalScalingObjectivesUIDB.bestiary` — Zero SQL):** Server emits `BESTIARY|<PresetId>|<Tier>|<Name>` on bounty defeat, tracking unique presets defeated (`X / Total %`) and total kills across the **Presets** tab, **Stats** tab (with `Shift-Click: Reset Bestiary`), and Minimap tooltip.
- **Capital City, Town & Sanctuary Spawn Protection (`Bounty.AllowInCities = 0`):**
  - Automatically detects all **10 major capitals** (Stormwind, Ironforge, Orgrimmar, Thunder Bluff, Darnassus, Undercity, Silvermoon City, The Exodar, Shattrath, Dalaran), **sanctuaries** (`UNIT_BYTE2_FLAG_SANCTUARY` & `AreaTable.dbc` `SANCTUARY`), and **towns / rested hubs** (`CAPITAL | CITY | SANCTUARY | TOWN | REST_ZONE_HORDE | REST_ZONE_ALLIANCE`) via `IsProtectedCityOrSanctuaryArea()` / `IsPlayerInProtectedCityOrSanctuary()`.
  - Blocks both automatic and manual bounty spawns inside protected cities/sanctuaries by default (`GlobalScalingObjectives.Bounty.AllowInCities = 0`), validates candidate spawn and partner/escort formation coordinates so nearby wilderness pulls never spill into towns, and skips **Overworld Zone Objectives** inside capitals and sanctuaries.
  - Added Silvermoon City (`3487`) and The Exodar (`3557`) to the default `ExcludedZones` list, live RAM toggle `.gsobj set incities <on|off|toggle>`, `.gsobj info` readout (`InCities: YES/NO`), and a 1-click **`In Cities`** button in the `/gsobj config` tab (synced live via `CFG1` field 25) for intentional city-siege fun whenever desired.
- **VMAP Anti-Clipping Ground & Formation Spawner (`EvaluateOpenSpawnSpot` & `ComputeSafeFormationPos`):**
  - Upgrades `ComputeSafeGroundSpawnPos()` to score up to 14 shuffled hostile anchors (plus 5 radial offsets) or 12 fan-angle fallbacks using **360° 8-ray VMAP line-of-sight clearance** (waist + head height), terrain slope validation (`ΔZ <= 2.2 yd`), underwater exclusion, city/sanctuary rejection, outdoor preference, and **overhead bridge/arch/tree-canopy obstruction detection** (`HasOverheadObstruction`) — preventing bosses from spawning embedded inside stone bridges, pillars, or steep walls.
  - Adds `ComputeSafeFormationPos()` for every **Council partner** and **Escort** slot, checking VMAP ray clearance from the formation center and automatically pulling blocked slots inward (`72% → 48% → 25%`) or nudging angles (`±20°`) so squads never clip into walls, decor, or protected towns.
- **Smart Direction Arrow for Multi-Boss Councils & Nearby Free World Bounties:**
  - **Closest Council Member Tracking:** On every 1-second radar tick, multi-boss councils dynamically track the **closest living** council boss (updating distance, exact bearing, and displayed boss name live).
  - **Nearby Free World Bounty Radar (`FREEBOUNTY`):** When you have no active personal bounty, the server detects the nearest living active bounty on your map (e.g. spawned by a party member or world event) and guides your Cold-to-Hot Direction Arrow to it with a cyan `[Nearby T#]` badge (toggleable in **Options** & **Interface → AddOns** via `Track nearby free world bounties with Arrow when idle`).
- **Configurable Dispel & Stormcaller Buff Re-Application Delays:**
  - Added `GlobalScalingObjectives.Bounty.Affixes.DispelReapplyDelayMs` (default `20000` ms, range `0–120000`, `.gsobj set dispelreapply <ms>`) controlling the counterplay window before dispelled *Thorns*, *Frost Armor*, or *Water Shield* re-apply (`0` = never re-apply for the rest of combat).
  - Widened `Bounty.Affixes.Stormcaller.ReapplyDelayMs` to `0–120000` ms (`0` = never re-apply *Lightning Shield* after discharge/dispel), added live **`Dispel Re(ms)`** and **`Storm Re(ms)`** inputs to the **Affixes** tab (`CFG4`), and reset all reapply timers cleanly when leaving combat.
- **Atmosphere FX — Smooth Weather (WeatherVibe-Inspired) & Dual-Layer Camera Shake (`Bounty.Weather.*` & `Bounty.CameraShake.*`):**
  - **Smooth Stepped Weather Transitions:** Boss weather smoothly ramps IN across stepped Light → Medium → Heavy intensity tiers on aggro (`FadeInSec = 6`, `Steps = 5`, `IntensityPct = 100`, `Radius = 120 yd`) and smoothly fades OUT to clear sky (`WEATHER_STATE_FINE`) on boss death, evade, timeout, or despawn (`FadeOutSec = 8`). Clamps non-fine grades strictly within `[0.0001, 0.9999]` with smooth client interpolation, and works seamlessly with `ActivateWeather = 1` in `worldserver.conf` (and alongside `mod-weather-vibe`).
  - **Dual-Layer Camera Shake:** Combines repeated native WoW 3.3.5a `SMSG_CAMERA_SHAKE` pulses (`Pulses = 2`, `350 ms` spacing) with damped `SHAKE` packets driving smooth inward-clamped `WorldFrame` screen shake in `GlobalScalingObjectivesUI` (`IntensityPct = 100` [10–300%], `DurationMs = 1200` [300–5000 ms], `Events` bitmask `1=Spawn / 2=Aggro / 4=Phase50% / 8=Death` [default `7`], `AllT3 = 1` for automatic epic shake on all Tier 3 Nemesis bosses).
  - **Live Controls & Instant Testing (`/gsobj fx`):** Synced live via `CFG5` with full server RAM controls in the **Options** tab, client-side enable checkbox & strength `%`, 1-click **`Test Shake`** & cycling **`Test Weather`** buttons, and `/gsobj testshake` / `/gsobj testweather` (`.gsobj set testshake` / `testweather`) commands.
- **Configurable XP Bonus System (Per-Objective Completion % + Passive `OnPlayerGiveXP` Bonuses):**
  - **Per-Objective Completion XP Multipliers (`Rewards.*.XPPct`, `0–1000%` on `QuestXP.dbc`):** Independent XP percentages for **Zone (`100%`)**, **Bounty T1 (`100%`)**, **T2 (`150%`)**, **T3 (`225%`)**, **Dungeon (`150%`)**, **Raid (`250%`)**, and **Daily (`125%`)**, stacked with Streak and Affix multipliers.
  - **Passive Live XP Bonuses (`OnPlayerGiveXP`, Anti-Double-Dipping Guarded, Zero Bots):** Added **`Rewards.XP.KillStreakPct = 5`** (`+5%` mob kill XP per active Streak stack), **`Rewards.XP.BountyKillPct = 50`** (direct kill XP bonus on Bounties & Escorts: Escort `0.5x`, T1 `1x`, T2 `1.5x`, T3 `2x`), and **`Rewards.XP.BuffPct = 15` / `BuffDurSec = 600`** (RAM-only temporary `+15%` XP buff for `10 min` granted/refreshed on completing any objective, shown as a violet `[XP+15%]` badge in the Tracker HUD and with countdown in the **Active** tab).
  - **Full Addon & Command Tuning (`CFG6`):** Live `.gsobj set` keys (`zonexp`, `t1xp..t3xp`, `dunxp`, `raidxp`, `dailyxp`, `killstreakxp`, `bountykillxp`, `xpbuffpct`, `xpbuffdur`) and `.gsobj info` XP bonus readout.
- **Overhauled `Rewards` Tab (4-Column Gold / Tokens / XP % Table, All WotLK + TBC Currency Presets & Custom Item Rewards) & Expanded `Config` Grid:**
  - Rebuilt the **Rewards** tab as a clean **4-column table** (`Objective Type` | `Gold (Lv80)` | `Tokens` | `XP % (0-1000)`) with full readable names and live multiplier rows for **Affix Bonus**, **Streak Bonus**, **Kill Streak XP%**, **Bounty Kill XP%**, **Obj XP Buff (%)**, and **XP Buff Dur (s)**.
  - Added 1-click currency preset buttons for **all 5 WotLK Emblems** (*Heroism `40752`*, *Valor `40753`*, *Conquest `45624`*, *Triumph `47241`*, *Frost `49426`*), **TBC Badge of Justice (`29434`)**, and **None (`0`, new clean Gold/XP default)**, highlighting the currently active currency. `.ini` currency `BonusItems` automatically follow your active Currency Preset — and drop **zero** Emblems when `EmblemItemId = 0` or when replaced by a Custom Item.
  - Replaced the standalone `Emblem ID` field with a **Custom Item Reward** panel (`Rewards.CustomItem.Id`, `Count` where `0` matches each objective's token count, `ChancePct`, `Mode`: **+ Add to Emblem** vs **Replace Emblem**, and `Scope`: **All Objectives** / **Bounties Only** / **Dun / Raid / T3** / **Non-Bounty Only**), live item link preview (`GetItemInfo`), `.gsobj set itemid/itemcount/itemchance/itemmode/itemscope` RAM commands, `.gsobj info` custom item readout, and completion toast integration.
  - Expanded the **Config** tab toggle bar to a clean **3×5 grid** adding **`In Cities`**, **`AutoGen`**, and **`Chat Msg`** with hover tooltips.
- **55 Brand-New Community `.ini` Packs (640+ Playable Presets Across 140+ `.ini` Files!):**
  - **5 Classic & Army Showcase Packs:** `scarlet_monastery_and_argent_crusade.ini`, `zulaman_and_zandalari_loa_empire.ini`, `blackwing_and_dragonflight_sanctums.ini`, `silithus_and_nerubian_underempire.ini`, and `mechagon_and_goblin_cartel_mayhem.ini`.
  - **50 Mega-Theme Community Packs (Waves 1–5):** Covering Iconic Vanilla/TBC/WotLK Raid Recreations (Naxx Four Horsemen, Molten Core Court, BWL Drakes, AQ40 Bug Family, Sunwell Eredar Twins, ICC Frostwing Halls, Ulduar Madness, ToC Jaraxxus), Outdoor Dungeon Breakouts & Battlegrounds (Wintergrasp Siege Army, Arathi Basin 5-Base Warband, Warsong Gulch, Gundrak, Violet Hold, Sunken Temple, Zul'Aman), World Invasions (AQ Ten-Hour War, Dark Portal, Four Emerald Dragons, Pre-WotLK Zombie Plague), Seasonal & Darkmoon Events (Brewfest, Midsummer, Love Is In The Air, Darkmoon Circus), *What-If...?* Alternate Timelines, Corrupted Heroes (*Gentils en Méchants* Vols. 1–4), Redeemed Villains (*Méchants en Gentils* Vols. 1–4), Genderbended Azeroth Legends (Vols. 1–4), 8–10 Boss Grand Councils (Vols. 3–7), T1/T2 Zone Patrols, and Non-WoW Gaming / JRPG / Anime / Mythic / Sci-Fi / Folklore tributes.

### Fixed & Polished
- **MSVC `C1061` Compiler Limit Fix (`HandleSetCommand`):** Refactored the 125-key `.gsobj set` dispatcher from deeply nested `else if` chains into flat lookup tables (`boolOpts`, `uintOpts`, `floatOpts`), preventing MSVC `C1061` (*blocks nested too deeply*) with 100% key parity.
- **DirectX 9 `WorldFrame` Camera Shake Clamping Fix:** Updated `GlobalScalingObjectivesUI.lua` to anchor all 4 viewport edges strictly inside `[0..W, 0..H]` at constant `(W-2a) × (H-2a)` dimensions with `WorldFrame:SetUserPlaced(false)`, preventing DirectX 9 from snapping negative coordinates back to zero motion.
- **Zero Inline `#` Comments in `.conf.dist`:** Moved all inline comments above their keys in `conf/mod_global_scaling_objectives.conf.dist` so AzerothCore's `ConfigMgr` loads every option cleanly without `Bad value defined` warnings.
- **Consistent `EmblemItemId = 0` Baseline & `.ini` BonusItems Filtering:** Aligned all C++ and Lua fallback defaults for `EmblemItemId` to `0` so disabling emblems cleanly suppresses `.ini` currency `BonusItems` (e.g. `49426`) across all bounties and councils.
- **Updated Embedded Docs & Metadata:** Refreshed the embedded `community/README_CUSTOM_BOUNTIES.ini` header (`v2.3.0`, 2–10 linked bosses, 1–25 escorts, `EscortHealthMult`/`EscortDamageMult`, `BonusItems` currency behavior) and `GlobalScalingObjectivesUI.toc` metadata.

---

## [v2.2.0] - 2027-01-01 — 8 Revamped Bounty Affixes, Thematic `.ini` Affixes, Direction Arrow & Affixes UI Tab

### Added
- **2 Brand-New Champion Affixes (8 Total) & Complete Mechanical Overhaul:**
  - **Arcanebound** (`Aura = 45512`): Periodic 20 yd *Arcane Explosion* applying *Mind Warp* (`+100%` spell mana cost for `5s`), punishing careless spam-casting.
  - **Tidecaller** (`Aura = 52127` *Water Shield*): Periodically summons a killable **Healing Tide Totem** (`10%` of boss MaxHP, rooted, `15s` duration, `20s` cooldown) that heals strictly the boss's spawn group (boss, council partners, and escorts — never itself or wild mobs) for `3%` MaxHP every `3s` until destroyed.
  - **Stormcaller** (Reworked): Uses level-scaled *Lightning Shield* (`324..49281`) with `9` charges; reaching `0` charges triggers a **Thunderstorm** discharge (`8%` MaxHP Nature AoE + `20 yd` knockback, tunable down to `0` to disable), then re-applies after `8s`.
  - **Thornguard** (Reworked): Uses level-scaled *Thorns* (`467..53307`), `-10%` damage taken, and `5%` physical melee reflect (capped at `5%` attacker MaxHP, recursion-guarded) — dispelling *Thorns* suspends its effect for a `20s` counterplay window before re-application.
  - **Shadowveil** (Reworked): Periodic `3.5s` *Shadow Shroud* (`-35%` damage taken + `5%` magic spell reflect, capped at `5%` attacker MaxHP) paired with a *Shadow Lash* tank strike.
  - **Venomous** (Reworked): Stackable cleansable *Deadly Poison* DoT (`2818`, up to `5` stacks, `1.5%` MaxHP/stack/tick), `-12%` melee attacker damage, and tank *Expose Armor* (`-20%` armor for `8s`).
  - **Flamebound & Frostborn** (Reworked): *Flamebound* adds a `6s` *Ignite* burn DoT (`3%` MaxHP/2s) after each Fire Nova; *Frostborn* applies a `-35%` cast-speed slow (`5s`) on each Frost Nova.
  - **Automatic Buff Re-Application & Clean Combat Logging:** Dispellable/charge affix auras (*Thorns*, *Frost Armor*, *Water Shield*, *Lightning Shield*) automatically re-apply after their counterplay delay (`20s`, or `8s` for *Stormcaller*), and all custom affix damage emits native 3.3.5a `SMSG_SPELLNONMELEEDAMAGELOG` packets so Recount, Skada, and Details display exact spell names and overkill.
- **36 Live-Tunable Affix Config Keys & Thematic `.ini` `Affixes =` Pools:**
  - Added 36 fine-grained `GlobalScalingObjectives.Bounty.Affixes.<Affix>.*` settings in `mod_global_scaling_objectives.conf.dist` and live RAM tuning via `.gsobj set <key> <val>` plus `.gsobj set affixpool <all|none|list>`.
  - Added optional `Bounty.BossDispelImmune` (`0` = dispellable default, `1` = immune to offensive dispels on `Rank >= 3`; Mage *Spellsteal* is always blocked on `Rank >= 3`).
  - Added per-preset `.ini` key `Affixes = <list>` (always intersected with the server's global `Bounty.Affixes.Pool`) and auto-level-scaling for `.ini` `Aura = 467` (*Thorns*) and `Aura = 324` (*Lightning Shield*).
- **Major Companion Addon Upgrade (`GlobalScalingObjectivesUI` v2.2.0):**
  - **Movable Cold-to-Hot Bounty Direction Arrow (`/gsobj arrow`):** Smooth 60 FPS native rotating 2D arrow (`GetPlayerFacing()` + exact 1-second server bearing `0–359°`) shifting from Cold Blue (`>=180 yd`) → Cyan → Green → Yellow → Orange → Pulsing Hot Red (`<=10 yd`), automatically hiding in combat (`hideArrowInCombat`). Supports direct mouse shortcuts: `Shift + Left-Click` (Main Panel), `Shift + Right-Click` (Tracker HUD), `Ctrl + Right-Click` / `Middle-Click` (Quick Menu), `Right-Click` (Hide), and `Left-Drag` (Move).
  - **Dedicated 6th Tab — `Affixes` Quick Pool & Live Tester (`/gsobj affixes`):** 1-click ON/OFF toggles and `Solo` force-test buttons for all 8 affixes with detailed mechanic hover tooltips, full `Spawn T1 / T2 / T3 / Rnd / Clear Boss` test bar, archetype presets (`Anti-Melee`, `Anti-Caster`, `Elements`, `New 4 Only`), and 6 live RAM tuning fields synced via `CFG1` & `CFG4`.
  - **HUD Secure `Target` & `Arrow` Buttons + Direct Preset Spawner:** Click `Target` on the Tracker HUD to target your active bounty (`/target <Name>`), or spawn any `.ini` preset by ID/name directly from the **Active** tab.
- **Upgraded All 75 Existing `.ini` Packs + 5 Brand-New Thematic Packs (380+ Playable Presets):**
  - Upgraded auras (`52127`, `45512`, `324`) across 62 bosses and 33 inline partners and added thematic `Affixes =` pools to 263 lead encounters (keeping 97 chaotic/multi-theme encounters full-random).
  - Added **5 new community `.ini` packs** (**24 new encounters**, **47 new sections**): `affix_showcase_trials.ini`, `abyssal_tides_and_sunken_citadels.ini`, `arcane_leyline_and_dalaran_anomalies.ini`, `thunder_peaks_and_tempest_lords.ini`, and `plagueworks_and_emerald_nightmare.ini`.

### Fixed
- **Aura Rank Consistency at Spawn:** Resolved `bossAuraLvl` using `boss->GetLevel()` rather than player level so *Thorns* and *Lightning Shield* ranks on spawned Skull/Champion bosses always match combat tick checks.
- **Portable Combat Log Packet (`DealLoggedAffixDamage`):** Replaced `Unit::SendSpellNonMeleeDamageLog` overload calls with direct `SMSG_SPELLNONMELEEDAMAGELOG` packet construction to avoid C2665 signature mismatches across AzerothCore commits.

---

## [v2.1.1] - 2027-01-01 — Boss CC Immunity, Council Spell Pacing, Playerbot Pool Fix & 300+ Bounty Packs

### Added
- **Full Boss CC Immunity (`Rank >= 3` Only):**
  - Added `ApplyBossCCImmunity()` to protect Skull Bosses (`Rank = 3`) from crowd control (`Stun`, `Fear`, `Horror`, `Polymorph`, `Freeze`, `Disoriented`, `Sleep`, `Root`, `Snare`, `Silence`, `Interrupt`, `Charm`, `Banish`, `Sap`, `Shackle`, `Turn`, `Disarm`, `Daze`, `Distract`, `Grip`, and `Knockback`) on the spawned `TempSummon` instance only (zero shared template contamination).
  - Escorts (`Rank 0–1`) and Champion/Lieutenant partners (`Rank 1–2`) remain intentionally CC- and interrupt-eligible for tactical council play.
- **Council Offensive Spell Pacing (`Bounty.CouncilSpellPacingMs`):**
  - Added `GlobalScalingObjectives.Bounty.CouncilSpellPacingMs` (default `2800` ms, tunable live in RAM via `.gsobj set councilpacing <ms>`, `0` to disable).
  - Automatically staggers initial offensive casts across council members (`CouncilSlotIndex`) and enforces a shared pacing window (`NextCouncilSpellMs`) between offensive AoE/spell casts from different bosses — preserving lethal 35% HP hits while eliminating unavoidable simultaneous 3+ AoE instant wipes.
- **Configurable Carrier Pool Exhaustion Logging (`Bounty.LogPoolExhausted`):**
  - Added `GlobalScalingObjectives.Bounty.LogPoolExhausted` (default `1`) to toggle console `CarrierPool exhausted` error messages on or off for debugging vs. clean production logs.
- **15 New Tactical Community `.ini` Packs (300+ Total Presets):**
  - Added 15 new community packs featuring multi-section role-based councils (`Rank 3` CC-immune leaders + `Rank 2` CC/interrupt-eligible champions), 7 additional large-scale Army Battles, Classic/TBC/WotLK/Shadowlands/Dragonflight tributes, world folklore packs, and 3v3 Gladiator Arena teams.
- **AI-Assisted Custom `.ini` Pack Workflow Guide:**
  - Documented a 1-line PowerShell index generator in `README.md` so server admins can feed a compact summary of their existing `.ini` library to any AI and generate brand-new packs with zero duplicate section IDs.

### Fixed
- **Playerbot Detection & RAM Carrier Pool Exhaustion (`IsBotSessionSafe`):**
  - Upgraded `IsLikelyBotPlayer()` with a portable C++17 SFINAE template (`IsBotSessionSafe`) detecting `WorldSession::IsHeadless()`, `WorldSession::IsBot()`, and bot address strings across all AzerothCore / `mod-playerbots` forks (preventing hundreds of background Playerbots from triggering `AutoSpawn` and exhausting the 200-shell RAM carrier pool).
- **Invalid Venomous Affix Aura (`33902` → `22577`):**
  - Replaced missing WotLK 3.3.5a Spell ID `33902` on the **Venomous** champion affix, built-in starter presets, and `.conf` comments with valid toxic visual aura `22577`, eliminating `CastSpell: unknown spell 33902` console errors.

---

## [v2.1.0] - 2026-12-31 — 10-Boss Grand Councils, Army Mode, Level-Aware Rewards & Anti-OS Balance

### Added
- **Multi-Boss Councils & Shared Health (2 to 10 Linked Bosses):**
  - Supports linked encounters of **2 to 10 bosses** (surpassing ToC 25 Faction Champions) via `.ini` section references (`Partner = Boss_B, Boss_C`) or inline definitions (`Partner = e34496 0.85 16567 Eydis Darkbane|Dark Twin`).
  - **`SharedHealth = 1`:** Synchronizes HP percentage across all living council members in `OnDamage` (recursion-guarded) with simultaneous defeat and a single unified reward payout (`+15%` HP per extra partner to offset cleave/multi-DoT).
  - **Independent Councils (`SharedHealth = 0`):** Automatically softens per-boss HP (`1 / sqrt(N)`) and damage (`1 / N^0.35`, floor `0.40`), expands spawn radius (`9.0 yd` for 6–10 bosses), hands off live radar tracking to the next living boss on kill, and awards loot when the final boss falls.
  - Pulling any boss or escort automatically rallies the entire council and army.
- **Massive Army Battles & Concentric Ring Formations (`EscortHealthMult`, `EscortDamageMult`):**
  - Increased escort pack cap from `4` to **`25` units per pack** and expanded RAM carrier pools to **200 clean `rank = 0` shells** (`64` Escort / `44` T1 / `44` T2 / `48` T3).
  - Escorts now deploy automatically in **concentric battalion rings** (`6 -> 12 -> 18 -> 24 -> 30...` spaced by `4.5 yd`) outside the boss(es) and lieutenants.
  - Added per-preset `.ini` keys `EscortHealthMult` and `EscortDamageMult` (down to `0.10x`) so armies of 30–40+ weak infantry melt cleanly under AoE while the General and Lieutenants anchor the fight.
- **Configurable Ranks, Escort Ranks & Anti-One-Shot Ceiling:**
  - Added `Bounty.Tier1..3.Rank`, `Bounty.Tier1..3.EscortRank`, `Bounty.Tier1..3.HealthMod`, `Bounty.Tier1..3.DamageMod`, and `Bounty.MaxHitPctHP` (default `35%` victim MaxHP per single hit/spell, running after all scaling hooks including `mod-global-scaling`).
  - Added per-preset `.ini` overrides (`Rank`, `EscortRank`, `HealthMult`) and live RAM commands (`.gsobj set maxhitpct`, `t1rank..t3rank`, `t1escrank..t3escrank`).
- **Level-Aware Rewards (Quadratic Gold Scaling & Currency Level Gating):**
  - Characters below max level now receive quadratically scaled Gold (`(level / maxLevel)^2`, floor `1g`) alongside `QuestXP.dbc` leveling XP and Streak multipliers, while max-level characters continue receiving 100% base Gold.
  - Automatically gates endgame currency tokens across objectives, `BonusItems`, and `DonorLoot`: **WotLK Emblems** (`40752`, `40753`, `45624`, `47241`, `49426`) require **Level 80+**, and **TBC Badge of Justice** (`29434`) requires **Level 70+**.
- **250+ Community `.ini` Bounty Packs (`objectives/bounties/community/`):**
  - Ships a massive optional community pack collection covering Vanilla, TBC, WotLK, Cataclysm–Midnight iconic villains, Corrupted Azeroth Heroes, 19 Massive Army Battles, 15 Grand Councils (7–10 bosses), Shared-Health Twins, Historical/Mythology/RPG tributes, Seasonal events, and solo leveling Lieutenants.
- **Addon Council Support (`GlobalScalingObjectivesUI` v2.1.0):**
  - Displays live council badges (`[2/2 Shared]`, `[10/10 Council]`) in the Tracker HUD, Active tab, and creature tooltips, highlights **every** linked council member GUID on hover, and uses compact hex GUID encoding when 6–10 bosses are active to stay safely within WoW 3.3.5a's `CHAT_MSG_ADDON` packet limit.

### Fixed
- **Empty RAM Carrier Pools (`0 | 0 | 0 | 0`) & Double-Dipping One-Shots:**
  - Fixed `BuildCarrierPoolsInRAM()` rejecting nearly all ACDB templates due to `UNIT_FLAG2_REGENERATE_POWER` (`0x800`), and restricted pools to clean unused `rank = 0` shells with normalized `ModHealth`, `ModHealthExtra`, `DamageModifier`, `BaseAttackTime`, and `unit_class` (eliminating multi-million hits from unspawned raid boss templates).
  - Eliminated silent fallback from `SpawnMode = 1` to `Mode 0` (logs explicit diagnostic messages instead of promoting local mobs) and switched carrier restoration to reference-counted `OnCreatureRemoveWorld` cleanup (zero leaked carriers, corpse names preserved while looting).
- **Wild Mob Interference & Smart Ground/Zone Spawning:**
  - Patched `faction` and `UNIT_FLAG_IMMUNE_TO_NPC` (`0x200`) onto leased templates **before** `SummonCreature` and rejected wild NPC damage in `OnDamage`/`ModifyMeleeDamage`, preventing local mobs from attacking or killing spawned bounties/escorts.
  - Flying mounts now snap spawns cleanly to real terrain (`300 yd` downward height lookup), and Tier 3 Nemesis spawns prioritize Level 80 hostile camps in the **same zone** (`40–110 yd`, max `160 yd`).
- **Bounty Champion Affixes & Neutral Combat Targeting:**
  - Replaced `25771` (*Forbearance*) on **Thornguard** and starter presets with `467` (*Thorns* Rank 1), and replaced `28478` (*Kel'Thuzad's Frostbolt*) in `Thane_Skadi_Kin` / README with `15659` (*Chain Lightning*).
  - Replaced `IsHostileTo()` with `IsActiveCombatEnemy()` in affix pulses and random-target spell selection so Neutral (`Faction 7`) bounties properly trigger *Flamebound*, *Frostborn*, *Stormcaller*, *Shadowveil*, and *Venomous* in combat, and moved affix ticking directly onto `BountyCombatEvent` with visual cues.
- **Complete `AnnounceChat = 0` Silence & Inline Partner Parsing:**
  - `GlobalScalingObjectives.AnnounceChat = 0` (`.gsobj set chat off`) now consistently silences all personal chat messages (spawn, timeout, council kills, trophy/bonus loot, and objective completion) while keeping the addon HUD and toasts active.
  - Properly strips optional `[WeaponMode]` and `[AuraSpellID]` tokens before inline `Partner` names (preventing Spell IDs like `16567` from leaking into boss names).

---

## [v2.0.0] - 2026-12-31 — Nemesis TempSummons, Community `.ini` Packs & Live Reload

### Added
- **100% RAM-Only Nemesis TempSummon Engine (`Bounty.SpawnMode = 1`):**
  - Leases unused `CreatureTemplate` shells at startup (zero SQL writes, zero MPQ edits, automatic backup & restore on despawn/logout/unload) with a clean `BountyBlankAI` combat loop.
  - Supports **3 Bounty Tiers** (**T1 Lieutenant**, **T2 Champion**, **T3 Nemesis**) with independent weights, expiration timers, in-combat grace periods, and optional T3 world announcements (`sWorldSessionMgr->SendServerMessage`).
  - Optional neutral-until-attacked safety (`NeutralUntilAttacked = 1`), themed multi-type **Escorts** that rally on pull, and optional Instance Bounties (`AllowInInstances`).
- **6 Overworld Champion Affixes (`Bounty.Affixes.*`):**
  - Distinct from `mod-epic-bosses` Dungeon/Raid affixes: *Flamebound*, *Frostborn*, *Thornguard*, *Stormcaller*, *Shadowveil*, and *Venomous*, with reward bonus multipliers (`+BonusPct%`) and extra emblems on 2-affix rolls.
- **External `.ini` Bounty Presets & Auto-Export (`BountiesDir`):**
  - Recursive `.ini` loader scanning `vanilla/`, `tbc/`, `wotlk/`, and `community/` (auto-exports starter packs and the rewritten `README_CUSTOM_BOUNTIES.ini` on first launch).
  - Per-GUID `DonorLoot` and `BonusItems` rewards, plus `Phase50Model` morphs, weather, camera shakes, and aggro sounds.
- **Expanded Command & Addon Suite:**
  - Added `.gsobj bounty [1|2|3|name|clear]`, `.gsobj reload`, and `.gsobj export [force]`.
  - Updated `GlobalScalingObjectivesUI` with **Reload .ini Packs**, **Export Default .ini Packs**, loaded preset counters (`T1/T2/T3`), countdown formatting, and `Neutral` / `Escorts` / `NemesisSpn` / `In Dun/Rd` RAM toggles.

### Fixed
- Replaced legacy `setFaction` and `sWorld->SendServerMessage` calls for modern AzerothCore APIs (`SetFaction` and `sWorldSessionMgr->SendServerMessage`), added `HasSpellSchoolImmuneMask` / `GetSchoolImmuneMaskSafe` SFINAE guard, and cleared non-attackable/pacified flags on spawned carriers.

---

## [v1.0.0] - 2026-12-30 — Initial Release

### Added
- **In-Memory, Plug-and-Play Objectives Engine (Zero SQL / Zero MPQ / Zero Hard Dependencies):**
  - **Overworld Zone Objectives (`Zone.*`):** Automatically generates *Zone Skirmish* (slay X enemies) or *Elite Purge* (slay X Elites/Rares) objectives when entering hostile Overworld zones while skipping peaceful cities and sanctuaries.
  - **Overworld Wanted Bounty Hunts (`Bounty.*`):** Scans nearby hostile creatures (`ScanRadius`, prioritizing Rares > Elites > Normals), applies a cosmetic aura (`AuraSpellId`) and safe damage/reduction combat buffs (`DmgPct` / `RedPct`, leaving `MaxHealth` untouched for 100% `mod-global-scaling` compatibility), and updates a live 2-second compass radar (distance in yards, 8-way direction, and target HP%).
  - **Dungeon & Raid Objectives (`Dungeon.*` & `Raid.*`):** Auto-tracks *Dungeon Expedition* (trash + bosses) and *Raid Conquest* (raid bosses) per `InstanceId`, preventing duplicate completions on the same cleared lockout and strictly excluding Battlegrounds and Arenas.
  - **Daily Contracts (`Daily.*`):** Deterministic daily rotation of 1–3 contracts from 12 templates (slay any, specific CreatureTypes, Elites/Rares, Dungeon/Raid bosses, Bounties, and Zone Objectives), rerollable live.
  - **Rewards & Session Streak Engine (`Rewards.*` & `Streak.*`):** Awards configurable Gold, `QuestXP.dbc` leveling XP (when below max level), and configurable Emblems/Tokens (`EmblemItemId`, default `49426` Emblem of Frost), amplified by a stackable session Streak multiplier (`+BonusPct%` per stack up to `Streak.Max`).
- **Playerbot-Safe Kill Credit & Silent Addon Sync (`CHAT_MSG_ADDON`, prefix `GSO`):**
  - Credits human players when pets or grouped Playerbots land the killing blow within 100 yd, while sending **zero `CHAT_MSG_ADDON` packets to Playerbots**.
- **In-Game Command Suite (`.gsobj`):**
  - Player commands: `.gsobj info`, `.gsobj status`, `.gsobj sync`, `.gsobj bounty [scan|clear]`, `.gsobj reroll [zone|bounty|daily|all]`, `.gsobj resetstreak`.
  - Admin commands: `.gsobj toggle`, `.gsobj set <key> [value]` (32 live RAM-only config keys with zero `.conf` writes).
- **Companion WoW 3.3.5a Client Addon (`addons/GlobalScalingObjectivesUI/`):**
  - Movable **Floating Objectives Tracker HUD** (`/gsobj hud`) with live Wanted Bounty compass radar, streak display, and quick `Panel` / `Bounty` / `Reroll` buttons.
  - **5-Tab Control Panel (`/gsobj` or `/gso`):** **Active**, **Config** (live RAM systems & goals tuning), **Rewards** (Emblem ItemID presets `49426`/`47241`/`0`, Gold/Emblem amounts, Streak tuning + `Restore .conf`), **Stats** (session counters), and **Options**.
  - Draggable Minimap button (`135°` default angle to sit cleanly alongside `GlobalScalingLootUI`, `GlobalScalingUI`, and `EpicBossesUI`), completion celebration toasts, `[OBJ] WANTED BOUNTY TARGET!` creature tooltips, and native **Interface → AddOns → Global Scaling Objectives** integration.
