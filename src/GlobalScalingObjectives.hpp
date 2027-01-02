/*
 * Copyright (C) 2016-2026 AzerothCore <http://www.azerothcore.org/>
 * Licensed under the AGPL v3 license.
 */

#ifndef MOD_GLOBAL_SCALING_OBJECTIVES_HPP
#define MOD_GLOBAL_SCALING_OBJECTIVES_HPP

#include "ScriptMgr.h"
#include "Config.h"
#include "Creature.h"
#include "Player.h"
#include "Chat.h"
#include "ChatCommand.h"
#include "Optional.h"
#include <string>

class Global_Scaling_Objectives_WorldScript : public WorldScript
{
public:
    Global_Scaling_Objectives_WorldScript() : WorldScript("Global_Scaling_Objectives_WorldScript") { }

    void OnAfterConfigLoad(bool reload) override;
    void OnStartup() override;
};

class Global_Scaling_Objectives_CreatureScript : public AllCreatureScript
{
public:
    Global_Scaling_Objectives_CreatureScript() : AllCreatureScript("Global_Scaling_Objectives_CreatureScript") { }

    void OnCreatureRemoveWorld(Creature* creature) override;
};

class Global_Scaling_Objectives_UnitScript : public UnitScript
{
public:
    Global_Scaling_Objectives_UnitScript() : UnitScript("Global_Scaling_Objectives_UnitScript") { }

    void OnUnitEnterCombat(Unit* unit, Unit* victim) override;
    void OnUnitDeath(Unit* unit, Unit* killer) override;
    void OnDamage(Unit* attacker, Unit* victim, uint32& damage) override;
    void ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage) override;
    void ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* spellInfo) override;
    void ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* spellInfo) override;
};

class Global_Scaling_Objectives_PlayerScript : public PlayerScript
{
public:
    Global_Scaling_Objectives_PlayerScript() : PlayerScript("Global_Scaling_Objectives_PlayerScript") { }

    void OnPlayerLogin(Player* player) override;
    void OnPlayerLogout(Player* player) override;
    void OnPlayerMapChanged(Player* player) override;
    void OnPlayerUpdateZone(Player* player, uint32 newZone, uint32 newArea) override;
    void OnPlayerGiveXP(Player* player, uint32& amount, Unit* victim, uint8 xpSource) override;
};

class global_scaling_objectives_commandscript : public CommandScript
{
public:
    global_scaling_objectives_commandscript() : CommandScript("global_scaling_objectives_commandscript") { }

    Acore::ChatCommands::ChatCommandTable GetCommands() const override;

    static bool HandleInfoCommand(ChatHandler* handler);
    static bool HandleStatusCommand(ChatHandler* handler);
    static bool HandleSyncCommand(ChatHandler* handler);
    static bool HandleToggleCommand(ChatHandler* handler);
    static bool HandleReloadCommand(ChatHandler* handler);
    static bool HandleExportCommand(ChatHandler* handler, Optional<std::string> forceArg);
    static bool HandleBountyCommand(ChatHandler* handler, Optional<std::string> actionArg, Optional<std::string> extraArg);
    static bool HandleRerollCommand(ChatHandler* handler, Optional<std::string> scopeArg);
    static bool HandleResetStreakCommand(ChatHandler* handler);
    static bool HandleSetCommand(ChatHandler* handler, Optional<std::string> keyArg, Optional<std::string> valArg);
};

void AddSC_mod_global_scaling_objectives();

#endif // MOD_GLOBAL_SCALING_OBJECTIVES_HPP
