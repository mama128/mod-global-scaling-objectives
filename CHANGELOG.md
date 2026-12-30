# Changelog — mod-global-scaling-objectives

All notable changes to **`mod-global-scaling-objectives`** are documented in this file.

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
