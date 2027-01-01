# Changelog — mod-global-scaling-objectives

All notable changes to **`mod-global-scaling-objectives`** are documented in this file.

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
