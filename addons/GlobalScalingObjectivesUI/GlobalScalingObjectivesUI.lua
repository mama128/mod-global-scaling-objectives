--------------------------------------------------------------------------------
-- GlobalScalingObjectivesUI (WoW 3.3.5a Companion Addon v2.1.0)
-- Zero MPQ / Zero SQL - Real-time sync via CHAT_MSG_ADDON (prefix "GSO")
--------------------------------------------------------------------------------

local ADDON_NAME   = "GlobalScalingObjectivesUI"
local ADDON_PREFIX = "GSO"

local TIER_LABELS = {
    [1] = { name = "Lieutenant", color = "|cff66eeff", short = "T1" },
    [2] = { name = "Champion",   color = "|cffffaa33", short = "T2" },
    [3] = { name = "Nemesis",    color = "|cffff4444", short = "T3" },
}

local BOUNTY_AFFIXES = {
    { bit = 1,  name = "Flamebound",  color = "|cffff6622" },
    { bit = 2,  name = "Frostborn",   color = "|cff66ccff" },
    { bit = 4,  name = "Thornguard",  color = "|cffffd700" },
    { bit = 8,  name = "Stormcaller", color = "|cff88aaff" },
    { bit = 16, name = "Shadowveil",  color = "|cffcc66ff" },
    { bit = 32, name = "Venomous",    color = "|cff66ee44" },
}

local DEFAULT_DB = {
    showMinimap     = true,
    minimapAngle    = 135,
    showHUD         = true,
    lockHUD         = false,
    showUnitTooltip = true,
    showToasts      = true,
    playSounds      = true,
    hudPoint        = { "TOPRIGHT", "UIParent", "TOPRIGHT", -220, -530 },
    panelPoint      = { "CENTER",   "UIParent", "CENTER",   0,    0    },
}

local OBJ = {
    synced  = false,
    isAdmin = false,
    cfg = {
        enable          = true,
        zone            = true,
        bounty          = true,
        bountyAffix     = true,
        bountyAffixCnt  = 1,
        bountyAffixPct  = 25,
        bountyAffixEmb  = 1,
        tempsummon      = true,
        neutral         = true,
        escorts         = true,
        inInstances     = false,
        autoSpawnSec    = 0,
        autoSpawnChance = 35,
        dungeon         = true,
        raid            = true,
        daily           = true,
        autogen         = true,
        chat            = true,
        xp              = true,
        streak          = true,
        zoneKills       = 12,
        zoneElites      = 4,
        bountyRad       = 250,
        t1Weight        = 55, t2Weight = 30, t3Weight = 15,
        t1Dur           = 480, t2Dur   = 600, t3Dur   = 900,
        t1Gold          = 35, t1Emb    = 1,
        t2Gold          = 65, t2Emb    = 3,
        t3Gold          = 120, t3Emb   = 5,
        dunTrash        = 20,
        dunBoss         = 2,
        raidBoss        = 3,
        dailyCount      = 3,
        emblemId        = 49426,
        zoneGold        = 25,  zoneEmb   = 1,
        dunGold         = 60,  dunEmb    = 3,
        raidGold        = 120, raidEmb   = 5,
        dailyGold       = 50,  dailyEmb  = 2,
        streakPct       = 10,  streakMax = 5,
        pT1Count        = 0,   pT2Count  = 0, pT3Count = 0,
    },
    zone = {
        active    = false,
        completed = false,
        eliteOnly = false,
        zoneId    = 0,
        progress  = 0,
        goal      = 12,
        title     = "",
    },
    bounty = {
        active      = false,
        tier        = 1,
        entry       = 0,
        dist        = 0,
        dir         = "-",
        hpPct       = 100,
        affixMask   = 0,
        remSec      = 0,
        combatGrace = false,
        guidHex     = "",
        name        = "",
        title       = "",
        councilTag  = "",
    },
    inst = {
        active    = false,
        completed = false,
        isRaid    = false,
        mapId     = 0,
        trashProg = 0,
        trashGoal = 0,
        bossProg  = 0,
        bossGoal  = 0,
    },
    dailies = {},
    stats = {
        streak    = 0,
        total     = 0,
        zones     = 0,
        bounties  = 0,
        instances = 0,
        dailies   = 0,
        gold      = 0,
        emblems   = 0,
    },
    demoMode = false,
}

local UI = {}

--------------------------------------------------------------------------------
-- Utility helpers (WoW 3.3.5a Lua 5.1 safe)
--------------------------------------------------------------------------------

local function HasBit(mask, bitVal)
    mask = math.floor(tonumber(mask) or 0)
    return (math.floor(mask / bitVal) % 2) == 1
end

local function NormalizeGuidHex(guidStr)
    if not guidStr or guidStr == "" then return "" end
    local s = string.upper(tostring(guidStr))
    s = string.gsub(s, "^0X", "")
    s = string.gsub(s, "^0+", "")
    return s
end

local function FormatBountyAffixes(mask)
    if not mask or mask == 0 then return "" end
    local parts = {}
    for _, def in ipairs(BOUNTY_AFFIXES) do
        if HasBit(mask, def.bit) then
            table.insert(parts, def.color .. def.name .. "|r")
        end
    end
    return table.concat(parts, ", ")
end

local function FormatCountdown(sec, inGrace)
    if inGrace then
        return "|cffff5555COMBAT!|r"
    end
    sec = math.floor(tonumber(sec) or 0)
    if sec <= 0 then
        return ""
    end
    local m = math.floor(sec / 60)
    local s = sec % 60
    local col = (sec <= 60) and "|cffff6644" or "|cffcccccc"
    return string.format("%s%d:%02d|r", col, m, s)
end

local function PrintMsg(msg)
    DEFAULT_CHAT_FRAME:AddMessage("|cff33ccff[OBJ]|r " .. tostring(msg))
end

local function SafePlaySound(soundName)
    if GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.playSounds and soundName then
        pcall(PlaySound, soundName)
    end
end

local function SendServerCmd(cmd)
    if not cmd or cmd == "" then return end
    SendChatMessage(cmd, "SAY")
end

local function ParseInputNumber(editBox, minVal, maxVal)
    local raw = (editBox and editBox:GetText()) or ""
    raw = string.gsub(raw, "^%s*(.-)%s*$", "%1")
    local num = tonumber(raw)
    if not num then return nil end
    num = math.floor(num + 0.5)
    if minVal and num < minVal then num = minVal end
    if maxVal and num > maxVal then num = maxVal end
    return num
end

local function SyncEditBoxText(eb, text)
    if eb and not eb:HasFocus() then
        eb:SetText(tostring(text))
    end
end

local function CreateNumericBox(parent, name, width, maxLetters, onSubmit)
    local eb = CreateFrame("EditBox", name, parent, "InputBoxTemplate")
    eb:SetSize(width, 20)
    eb:SetAutoFocus(false)
    eb:SetMaxLetters(maxLetters or 6)
    eb:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
    eb:SetScript("OnEnterPressed", function(self)
        self:ClearFocus()
        if onSubmit then onSubmit(self) end
    end)
    return eb
end

local function ApplyBackdrop(frame, bgAlpha, borderR, borderG, borderB)
    frame:SetBackdrop({
        bgFile   = "Interface\\DialogFrame\\UI-DialogBox-Background",
        edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
        tile     = true,
        tileSize = 16,
        edgeSize = 14,
        insets   = { left = 3, right = 3, top = 3, bottom = 3 },
    })
    frame:SetBackdropColor(0.05, 0.08, 0.12, bgAlpha or 0.92)
    frame:SetBackdropBorderColor(borderR or 0.20, borderG or 0.72, borderB or 0.95, 0.92)
end

local function FormatToggleBtn(btn, label, isOn)
    if not btn then return end
    if isOn then
        btn:SetText(label .. ": |cff40ff80ON|r")
    else
        btn:SetText(label .. ": |cff999999OFF|r")
    end
end

-- Forward declarations
local RefreshPanelUI
local RefreshTrackerHUD
local RefreshBlizzOptionsPanel
local ShowCompletionToast
local UpdateMinimapPosition
local SelectTab

--------------------------------------------------------------------------------
-- 1. Movable Compact Floating Objectives Tracker HUD
--------------------------------------------------------------------------------

local trackerHUD = CreateFrame("Frame", "GSO_TrackerHUD", UIParent)
trackerHUD:SetSize(264, 136)
trackerHUD:SetPoint("TOPRIGHT", UIParent, "TOPRIGHT", -220, -530)
trackerHUD:SetFrameStrata("MEDIUM")
trackerHUD:SetClampedToScreen(true)
trackerHUD:EnableMouse(true)
trackerHUD:SetMovable(true)
trackerHUD:RegisterForDrag("LeftButton")
ApplyBackdrop(trackerHUD, 0.90, 0.20, 0.75, 0.95)
trackerHUD:Hide()

trackerHUD:SetScript("OnDragStart", function(self)
    if GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.lockHUD then return end
    self:StartMoving()
end)

trackerHUD:SetScript("OnDragStop", function(self)
    self:StopMovingOrSizing()
    local pt, _, relPt, x, y = self:GetPoint()
    if GlobalScalingObjectivesUIDB then
        GlobalScalingObjectivesUIDB.hudPoint = { pt, "UIParent", relPt, math.floor(x + 0.5), math.floor(y + 0.5) }
    end
end)

do
    UI.hudHeader = trackerHUD:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    UI.hudHeader:SetPoint("TOPLEFT", 10, -8)
    UI.hudHeader:SetPoint("TOPRIGHT", -24, -8)
    UI.hudHeader:SetJustifyH("LEFT")
    UI.hudHeader:SetText("|cff33ccffObjectives|r")

    local hudCloseBtn = CreateFrame("Button", nil, trackerHUD, "UIPanelCloseButton")
    hudCloseBtn:SetSize(20, 20)
    hudCloseBtn:SetPoint("TOPRIGHT", -2, -2)
    hudCloseBtn:SetScript("OnClick", function()
        OBJ.demoMode = false
        if GlobalScalingObjectivesUIDB then GlobalScalingObjectivesUIDB.showHUD = false end
        trackerHUD:Hide()
        if RefreshPanelUI then RefreshPanelUI() end
        if RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
    end)

    UI.hudLines = {}
    for i = 1, 5 do
        local fs = trackerHUD:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 10, -26 - (i - 1) * 15)
        fs:SetPoint("TOPRIGHT", -10, -26 - (i - 1) * 15)
        fs:SetJustifyH("LEFT")
        UI.hudLines[i] = fs
    end

    UI.hudPanelBtn = CreateFrame("Button", nil, trackerHUD, "UIPanelButtonTemplate")
    UI.hudPanelBtn:SetSize(72, 18)
    UI.hudPanelBtn:SetPoint("BOTTOMLEFT", 8, 7)
    UI.hudPanelBtn:SetText("Panel")

    local hudBountyBtn = CreateFrame("Button", nil, trackerHUD, "UIPanelButtonTemplate")
    hudBountyBtn:SetSize(84, 18)
    hudBountyBtn:SetPoint("LEFT", UI.hudPanelBtn, "RIGHT", 4, 0)
    hudBountyBtn:SetText("Bounty")
    hudBountyBtn:SetScript("OnClick", function() SendServerCmd(".gsobj bounty spawn") end)

    local hudRerollBtn = CreateFrame("Button", nil, trackerHUD, "UIPanelButtonTemplate")
    hudRerollBtn:SetSize(84, 18)
    hudRerollBtn:SetPoint("LEFT", hudBountyBtn, "RIGHT", 4, 0)
    hudRerollBtn:SetText("Reroll")
    hudRerollBtn:SetScript("OnClick", function() SendServerCmd(".gsobj reroll zone") end)
end

RefreshTrackerHUD = function()
    if not (GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.showHUD) and not OBJ.demoMode then
        trackerHUD:Hide()
        return
    end

    trackerHUD:Show()

    local st = OBJ.stats
    local streakTag = (OBJ.cfg.streak and st.streak > 0)
        and string.format(" |cffffd700[x%d +%d%%]|r", st.streak, st.streak * (OBJ.cfg.streakPct or 10))
        or ""
    UI.hudHeader:SetText("|cff33ccffObjectives|r" .. streakTag .. (OBJ.demoMode and " |cffffd700(Demo)|r" or ""))

    if not OBJ.cfg.enable then
        UI.hudLines[1]:SetText("|cffff5555Module Disabled|r")
        for i = 2, 5 do UI.hudLines[i]:SetText("") end
        return
    end

    local lines = {}
    local inst = OBJ.inst
    local z = OBJ.zone
    local b = OBJ.bounty

    if OBJ.demoMode and not z.active and not b.active and not inst.active then
        table.insert(lines, "|cff66eeff[Zone]|r Defeat Enemies: 7/12")
        table.insert(lines, "|cffff4444[T3]|r Khepri-Ra (32yd NE | 14:25)")
        table.insert(lines, "  |cffff6622Flamebound|r, |cffffd700Thornguard|r")
        table.insert(lines, "|cff99ff99[Daily]|r Slay 25 enemies: 14/25")
    else
        if b.active then
            local td = TIER_LABELS[b.tier] or TIER_LABELS[1]
            local timerStr = FormatCountdown(b.remSec, b.combatGrace)
            local timerPart = (timerStr ~= "") and (" | " .. timerStr) or ""
            local cPart = (b.councilTag and b.councilTag ~= "") and (" |cffffd700[" .. b.councilTag .. "]|r") or ""
            table.insert(lines, string.format("%s[%s]|r %s%s |cff66eeff(%dyd %s%s)|r",
                td.color, td.short, b.name, cPart, b.dist, b.dir, timerPart))
            if b.affixMask and b.affixMask > 0 then
                table.insert(lines, "  Traits: " .. FormatBountyAffixes(b.affixMask))
            end
        end

        if inst.active and #lines < 5 then
            local tag = inst.isRaid and "|cffff6655[Raid]|r " or "|cff66ccff[Dun]|r "
            if inst.completed then
                table.insert(lines, tag .. "|cff40ff80Instance Objective Complete!|r")
            elseif inst.isRaid then
                table.insert(lines, string.format("%sBosses: |cffffd700%d/%d|r", tag, inst.bossProg, inst.bossGoal))
            else
                table.insert(lines, string.format("%sTrash: %d/%d | Boss: |cffffd700%d/%d|r",
                    tag, inst.trashProg, inst.trashGoal, inst.bossProg, inst.bossGoal))
            end
        elseif z.active and #lines < 5 then
            if z.completed then
                table.insert(lines, "|cff40ff80[Zone] Completed! (Click Reroll)|r")
            else
                local lbl = z.eliteOnly and "Elites" or "Enemies"
                table.insert(lines, string.format("|cff66eeff[Zone]|r %s: |cffffd700%d/%d|r", lbl, z.progress, z.goal))
            end
        end

        for _, d in ipairs(OBJ.dailies) do
            if #lines < 5 then
                if d.completed then
                    table.insert(lines, "|cff40ff80[Done]|r " .. d.title)
                else
                    table.insert(lines, string.format("|cffcccccc[Daily]|r %s |cffffd700(%d/%d)|r",
                        string.sub(d.title, 1, 24), d.progress, d.goal))
                end
            end
        end

        if #lines == 0 then
            table.insert(lines, "|cff888888Click Bounty to spawn a Nemesis target.|r")
        end
    end

    for i = 1, 5 do
        UI.hudLines[i]:SetText(lines[i] or "")
    end
end

--------------------------------------------------------------------------------
-- 2. Objective Completion Celebration Toast
--------------------------------------------------------------------------------

local compToast = CreateFrame("Button", "GSO_CompletionToast", UIParent)
compToast:SetSize(356, 52)
compToast:SetPoint("TOP", UIParent, "TOP", 0, -135)
compToast:SetFrameStrata("HIGH")
compToast:EnableMouse(true)
ApplyBackdrop(compToast, 0.94, 0.25, 0.85, 1.0)
compToast:Hide()

do
    local icon = compToast:CreateTexture(nil, "ARTWORK")
    icon:SetSize(34, 34)
    icon:SetPoint("LEFT", 9, 0)
    icon:SetTexture("Interface\\Icons\\Achievement_General_StayClassy")

    UI.toastTitle = compToast:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    UI.toastTitle:SetPoint("TOPLEFT", icon, "TOPRIGHT", 8, -2)
    UI.toastTitle:SetText("|cff33ccffObjective Complete!|r")

    UI.toastBody = compToast:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.toastBody:SetPoint("BOTTOMLEFT", icon, "BOTTOMRIGHT", 8, 3)
    UI.toastBody:SetText("")
end

compToast.hideAt = 0
compToast:SetScript("OnClick", function(self) self:Hide() end)

ShowCompletionToast = function(kind, title, gold, emblems, xp, streak)
    if not GlobalScalingObjectivesUIDB or not GlobalScalingObjectivesUIDB.showToasts then return end
    UI.toastTitle:SetText("|cff33ccff" .. tostring(kind) .. " Complete!|r")
    local rew = {}
    if gold and gold > 0 then table.insert(rew, "|cffffd700+" .. tostring(gold) .. "g|r") end
    if emblems and emblems > 0 then table.insert(rew, "|cff66ccff+" .. tostring(emblems) .. " Emblem(s)|r") end
    if xp and xp > 0 then table.insert(rew, "|cffcc88ff+" .. tostring(xp) .. " XP|r") end
    if streak and streak > 0 then table.insert(rew, "|cff40ff80Streak x" .. tostring(streak) .. "|r") end
    UI.toastBody:SetText(tostring(title) .. "  (" .. table.concat(rew, " ") .. ")")

    compToast.hideAt = GetTime() + 6.0
    compToast:SetAlpha(1.0)
    compToast:Show()
    SafePlaySound("igQuestListComplete")
end

--------------------------------------------------------------------------------
-- 3. Main Control Panel (Active | Config | Rewards | Stats | Options)
--------------------------------------------------------------------------------

local panel = CreateFrame("Frame", "GSO_MainPanel", UIParent)
panel:SetSize(432, 488)
panel:SetPoint("CENTER", UIParent, "CENTER", 0, 0)
panel:SetFrameStrata("DIALOG")
panel:SetClampedToScreen(true)
panel:EnableMouse(true)
panel:SetMovable(true)
panel:RegisterForDrag("LeftButton")
ApplyBackdrop(panel, 0.95, 0.20, 0.72, 0.95)
panel:Hide()
tinsert(UISpecialFrames, "GSO_MainPanel")

panel:SetScript("OnDragStart", function(self) self:StartMoving() end)
panel:SetScript("OnDragStop", function(self)
    self:StopMovingOrSizing()
    local pt, _, relPt, x, y = self:GetPoint()
    if GlobalScalingObjectivesUIDB then
        GlobalScalingObjectivesUIDB.panelPoint = { pt, "UIParent", relPt, math.floor(x + 0.5), math.floor(y + 0.5) }
    end
end)

do
    local pTitle = panel:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge")
    pTitle:SetPoint("TOPLEFT", 14, -12)
    pTitle:SetText("|cff33ccffGlobal Scaling Objectives|r")

    UI.panelSyncLabel = panel:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.panelSyncLabel:SetPoint("TOPRIGHT", -34, -15)
    UI.panelSyncLabel:SetText("|cffffaa00Syncing...|r")

    local pClose = CreateFrame("Button", nil, panel, "UIPanelCloseButton")
    pClose:SetPoint("TOPRIGHT", -4, -4)
end

local activeTab   = 1
local tabContents = {}
local tabButtons  = {}

SelectTab = function(idx)
    activeTab = idx
    for i = 1, 5 do
        if tabContents[i] then
            if i == idx then tabContents[i]:Show() else tabContents[i]:Hide() end
        end
        if tabButtons[i] then
            if i == idx then tabButtons[i]:Disable() else tabButtons[i]:Enable() end
        end
    end
    if RefreshPanelUI then RefreshPanelUI() end
end

do
    local tabNames = { "Active", "Config", "Rewards", "Stats", "Options" }
    for i = 1, 5 do
        local tb = CreateFrame("Button", nil, panel, "UIPanelButtonTemplate")
        tb:SetSize(78, 22)
        tb:SetPoint("TOPLEFT", 14 + (i - 1) * 81, -36)
        tb:SetText(tabNames[i])
        tb:SetScript("OnClick", function() SelectTab(i) end)
        tabButtons[i] = tb

        local content = CreateFrame("Frame", nil, panel)
        content:SetPoint("TOPLEFT", 12, -64)
        content:SetPoint("BOTTOMRIGHT", -12, 12)
        content:Hide()
        tabContents[i] = content
    end
end

UI.hudPanelBtn:SetScript("OnClick", function()
    if panel:IsShown() then panel:Hide() else RefreshPanelUI(); SelectTab(activeTab); panel:Show() end
end)

--- TAB 1: Active Objectives & Tier Bounty Spawner ---
do
    local tab1 = tabContents[1]

    local zBox = CreateFrame("Frame", nil, tab1)
    zBox:SetPoint("TOPLEFT", 2, -2)
    zBox:SetPoint("TOPRIGHT", -2, -2)
    zBox:SetHeight(124)
    ApplyBackdrop(zBox, 0.72, 0.20, 0.65, 0.90)

    local actKeys = { "actZoneLine", "actBountyLine", "actBountyAfxLine", "actInstLine", "actStreakLine" }
    for idx, k in ipairs(actKeys) do
        local fs = zBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 8, -9 - (idx - 1) * 21)
        fs:SetPoint("TOPRIGHT", -8, -9 - (idx - 1) * 21)
        fs:SetJustifyH("LEFT")
        UI[k] = fs
    end

    local dHdr = tab1:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    dHdr:SetPoint("TOPLEFT", 4, -134)
    dHdr:SetText("Daily Contracts")

    local dBox = CreateFrame("Frame", nil, tab1)
    dBox:SetPoint("TOPLEFT", 2, -150)
    dBox:SetPoint("TOPRIGHT", -2, -150)
    dBox:SetHeight(74)
    ApplyBackdrop(dBox, 0.72, 0.25, 0.55, 0.70)

    UI.dailyRows = {}
    for i = 1, 3 do
        local fs = dBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 8, -9 - (i - 1) * 21)
        fs:SetPoint("TOPRIGHT", -8, -9 - (i - 1) * 21)
        fs:SetJustifyH("LEFT")
        UI.dailyRows[i] = fs
    end

    local spHdr = tab1:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    spHdr:SetPoint("TOPLEFT", 4, -234)
    spHdr:SetText("Spawn Wanted Bounty (TempSummon Nemesis / Escort)")

    local bSpRnd = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bSpRnd:SetSize(96, 22)
    bSpRnd:SetPoint("TOPLEFT", 4, -252)
    bSpRnd:SetText("Random")
    bSpRnd:SetScript("OnClick", function() SendServerCmd(".gsobj bounty spawn") end)

    local bSpT1 = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bSpT1:SetSize(96, 22)
    bSpT1:SetPoint("LEFT", bSpRnd, "RIGHT", 5, 0)
    bSpT1:SetText("|cff66eeffT1 Solo|r")
    bSpT1:SetScript("OnClick", function() SendServerCmd(".gsobj bounty 1") end)

    local bSpT2 = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bSpT2:SetSize(96, 22)
    bSpT2:SetPoint("LEFT", bSpT1, "RIGHT", 5, 0)
    bSpT2:SetText("|cffffaa33T2 Champ|r")
    bSpT2:SetScript("OnClick", function() SendServerCmd(".gsobj bounty 2") end)

    local bSpT3 = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bSpT3:SetSize(98, 22)
    bSpT3:SetPoint("LEFT", bSpT2, "RIGHT", 5, 0)
    bSpT3:SetText("|cffff5555T3 Nemesis|r")
    bSpT3:SetScript("OnClick", function() SendServerCmd(".gsobj bounty 3") end)

    local bClrBounty = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bClrBounty:SetSize(130, 22)
    bClrBounty:SetPoint("TOPLEFT", 4, -280)
    bClrBounty:SetText("Clear Bounty")
    bClrBounty:SetScript("OnClick", function() SendServerCmd(".gsobj bounty clear") end)

    local bRerollZone = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bRerollZone:SetSize(130, 22)
    bRerollZone:SetPoint("LEFT", bClrBounty, "RIGHT", 5, 0)
    bRerollZone:SetText("New Zone Obj")
    bRerollZone:SetScript("OnClick", function() SendServerCmd(".gsobj reroll zone") end)

    local bRerollDaily = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bRerollDaily:SetSize(130, 22)
    bRerollDaily:SetPoint("LEFT", bRerollZone, "RIGHT", 5, 0)
    bRerollDaily:SetText("Reroll Dailies")
    bRerollDaily:SetScript("OnClick", function() SendServerCmd(".gsobj reroll daily") end)

    local bToggleHUD = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bToggleHUD:SetSize(130, 22)
    bToggleHUD:SetPoint("TOPLEFT", 4, -308)
    bToggleHUD:SetText("Toggle Tracker")
    bToggleHUD:SetScript("OnClick", function()
        if GlobalScalingObjectivesUIDB then GlobalScalingObjectivesUIDB.showHUD = not GlobalScalingObjectivesUIDB.showHUD end
        RefreshTrackerHUD()
        RefreshPanelUI()
    end)

    local bReloadIni = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bReloadIni:SetSize(130, 22)
    bReloadIni:SetPoint("LEFT", bToggleHUD, "RIGHT", 5, 0)
    bReloadIni:SetText("Reload .ini Packs")
    bReloadIni:SetScript("OnClick", function() SendServerCmd(".gsobj reload") end)

    local bModToggle = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bModToggle:SetSize(130, 22)
    bModToggle:SetPoint("LEFT", bReloadIni, "RIGHT", 5, 0)
    bModToggle:SetText("Module ON/OFF")
    bModToggle:SetScript("OnClick", function() SendServerCmd(".gsobj toggle") end)

    local bChatStatus = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bChatStatus:SetSize(198, 22)
    bChatStatus:SetPoint("TOPLEFT", 4, -338)
    bChatStatus:SetText("Print .gsobj status")
    bChatStatus:SetScript("OnClick", function() SendServerCmd(".gsobj status") end)

    local bReloadCfg = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bReloadCfg:SetSize(198, 22)
    bReloadCfg:SetPoint("LEFT", bChatStatus, "RIGHT", 6, 0)
    bReloadCfg:SetText(".reload config")
    bReloadCfg:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 2 & TAB 3: Live RAM Config & Rewards ---
do
    local tab2 = tabContents[2]

    local sHdr = tab2:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    sHdr:SetPoint("TOPLEFT", 4, -2)
    sHdr:SetText("Systems, Safety & Nemesis Options (Admin RAM Tuning)")

    local togDefs = {
        { uiKey = "cZone",        label = "Zone Obj",   cmd = "zone" },
        { uiKey = "cBounty",      label = "Bounties",   cmd = "bounty" },
        { uiKey = "cBountyAffix", label = "B.Affixes",  cmd = "bountyaffix" },
        { uiKey = "cTempSummon",  label = "NemesisSpn", cmd = "tempsummon" },
        { uiKey = "cNeutral",     label = "Neutral",    cmd = "neutral" },
        { uiKey = "cEscorts",     label = "Escorts",    cmd = "escorts" },
        { uiKey = "cInInst",      label = "In Dun/Rd",  cmd = "ininstances" },
        { uiKey = "cDungeon",     label = "Dun Obj",    cmd = "dungeon" },
        { uiKey = "cRaid",        label = "Raid Obj",   cmd = "raid" },
        { uiKey = "cDaily",       label = "Dailies",    cmd = "daily" },
        { uiKey = "cXP",          label = "QuestXP",    cmd = "xp" },
        { uiKey = "cStreak",      label = "Streak",     cmd = "streak" },
    }

    for idx, def in ipairs(togDefs) do
        local col = (idx - 1) % 3
        local row = math.floor((idx - 1) / 3)
        local b = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
        b:SetSize(130, 21)
        b:SetPoint("TOPLEFT", 4 + col * 134, -20 - row * 24)
        b:SetScript("OnClick", function() SendServerCmd(".gsobj set " .. def.cmd) end)
        UI[def.uiKey] = b
    end

    local gHdr = tab2:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    gHdr:SetPoint("TOPLEFT", 4, -122)
    gHdr:SetText("Spawn Weights, Timers (sec) & Goals")

    UI.cfgBoxes = {}

    local function AddPair(parent, yOff, l1, k1, cmd1, min1, max1, l2, k2, cmd2, min2, max2)
        local fs1 = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs1:SetPoint("TOPLEFT", 4, yOff)
        fs1:SetText(l1)

        local function Sub1()
            local v = ParseInputNumber(UI.cfgBoxes[k1], min1, max1)
            if v ~= nil then SendServerCmd(".gsobj set " .. cmd1 .. " " .. tostring(v)) end
        end
        local eb1 = CreateNumericBox(parent, "GSO_Cfg_" .. k1, 46, 6, Sub1)
        eb1:SetPoint("TOPLEFT", 100, yOff + 4)
        UI.cfgBoxes[k1] = eb1

        local b1 = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate")
        b1:SetSize(38, 18)
        b1:SetPoint("LEFT", eb1, "RIGHT", 4, 0)
        b1:SetText("Set")
        b1:SetScript("OnClick", Sub1)

        if l2 then
            local fs2 = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
            fs2:SetPoint("TOPLEFT", 206, yOff)
            fs2:SetText(l2)

            local function Sub2()
                local v = ParseInputNumber(UI.cfgBoxes[k2], min2, max2)
                if v ~= nil then SendServerCmd(".gsobj set " .. cmd2 .. " " .. tostring(v)) end
            end
            local eb2 = CreateNumericBox(parent, "GSO_Cfg_" .. k2, 46, 6, Sub2)
            eb2:SetPoint("TOPLEFT", 304, yOff + 4)
            UI.cfgBoxes[k2] = eb2

            local b2 = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate")
            b2:SetSize(38, 18)
            b2:SetPoint("LEFT", eb2, "RIGHT", 4, 0)
            b2:SetText("Set")
            b2:SetScript("OnClick", Sub2)
        end
    end

    AddPair(tab2, -144, "T1 Weight:",    "t1Weight",        "t1weight",         0, 1000,  "T1 Dur (s):",  "t1Dur",           "t1dur",           0, 7200)
    AddPair(tab2, -170, "T2 Weight:",    "t2Weight",        "t2weight",         0, 1000,  "T2 Dur (s):",  "t2Dur",           "t2dur",           0, 7200)
    AddPair(tab2, -196, "T3 Weight:",    "t3Weight",        "t3weight",         0, 1000,  "T3 Dur (s):",  "t3Dur",           "t3dur",           0, 7200)
    AddPair(tab2, -222, "AutoSpn (s):",  "autoSpawnSec",    "autospawnsec",     0, 86400, "AutoSpn %:",   "autoSpawnChance", "autospawnchance", 1, 100)
    AddPair(tab2, -248, "B.Affix Cnt:",  "bountyAffixCnt",  "bountyaffixcount", 0, 2,     "Zone Kills:",  "zoneKills",       "zonekills",       1, 100)
    AddPair(tab2, -274, "Dun Trash:",    "dunTrash",        "duntrash",         0, 150,   "Dun Bosses:",  "dunBoss",         "dunboss",         1, 20)
    AddPair(tab2, -300, "Raid Boss:",    "raidBoss",        "raidboss",         1, 20,    "Daily Count:", "dailyCount",      "dailycount",      1, 3)

    local foot = tab2:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    foot:SetPoint("TOPLEFT", 4, -334)
    foot:SetWidth(270)
    foot:SetJustifyH("LEFT")
    foot:SetText("RAM-only tuning. AutoSpn 0 = manual only. Dur 0 = unlimited timer (in-combat grace always active).")

    local bRest = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
    bRest:SetSize(124, 22)
    bRest:SetPoint("TOPRIGHT", -4, -334)
    bRest:SetText("Restore .conf")
    bRest:SetScript("OnClick", function() SendServerCmd(".reload config") end)

    --- TAB 3: Rewards per Tier & Streak ---
    local tab3 = tabContents[3]

    local rHdr = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    rHdr:SetPoint("TOPLEFT", 4, -2)
    rHdr:SetText("Tier Rewards, Emblems & Streak Tuning (RAM-Only)")

    AddPair(tab3, -26, "Emblem ID:", "emblemId", "emblemid", 0, 999999, nil, nil, nil, 0, 0)

    local embPresets = {
        { lbl = "Frost (49426)",   id = 49426 },
        { lbl = "Triumph (47241)", id = 47241 },
        { lbl = "None (0)",        id = 0 },
    }
    for i, ep in ipairs(embPresets) do
        local pb = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        pb:SetSize(128, 20)
        pb:SetPoint("TOPLEFT", 4 + (i - 1) * 133, -54)
        pb:SetText(ep.lbl)
        pb:SetScript("OnClick", function() SendServerCmd(".gsobj set emblemid " .. tostring(ep.id)) end)
    end

    AddPair(tab3, -86,  "T1 Gold:",     "t1Gold",         "t1gold",         0, 10000, "T1 Emb:",     "t1Emb",          "t1emb",          0, 100)
    AddPair(tab3, -112, "T2 Gold:",     "t2Gold",         "t2gold",         0, 10000, "T2 Emb:",     "t2Emb",          "t2emb",          0, 100)
    AddPair(tab3, -138, "T3 Gold:",     "t3Gold",         "t3gold",         0, 10000, "T3 Emb:",     "t3Emb",          "t3emb",          0, 100)
    AddPair(tab3, -164, "Zone Gold:",   "zoneGold",       "zonegold",       0, 10000, "Zone Emb:",   "zoneEmb",        "zoneemb",        0, 100)
    AddPair(tab3, -190, "Dun Gold:",    "dunGold",        "dungold",        0, 10000, "Dun Emb:",    "dunEmb",         "dunemb",         0, 100)
    AddPair(tab3, -216, "Raid Gold:",   "raidGold",       "raidgold",       0, 10000, "Raid Emb:",   "raidEmb",        "raidemb",        0, 100)
    AddPair(tab3, -242, "Daily Gold:",  "dailyGold",      "dailygold",      0, 10000, "Daily Emb:",  "dailyEmb",       "dailyemb",       0, 100)
    AddPair(tab3, -268, "Affix +%:",    "bountyAffixPct", "bountyaffixpct", 0, 200,   "2-Afx Emb:",  "bountyAffixEmb", "bountyaffixemb", 0, 20)
    AddPair(tab3, -294, "Streak +%:",   "streakPct",      "streakpct",      0, 100,   "Streak Max:", "streakMax",      "streakmax",      1, 20)

    local rFoot = tab3:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    rFoot:SetPoint("TOPLEFT", 4, -332)
    rFoot:SetWidth(270)
    rFoot:SetJustifyH("LEFT")
    rFoot:SetText("Set Emblem ID to 0 for Gold & XP only. Presets can also grant custom DonorLoot & BonusItems per GUID.")

    local bRest3 = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    bRest3:SetSize(124, 22)
    bRest3:SetPoint("TOPRIGHT", -4, -332)
    bRest3:SetText("Restore .conf")
    bRest3:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 4: Session Stats & Community Presets ---
do
    local tab4 = tabContents[4]

    local sHdr = tab4:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    sHdr:SetPoint("TOPLEFT", 4, -2)
    sHdr:SetText("Session Statistics & Community Bounty Packs")

    local sBox = CreateFrame("Frame", nil, tab4)
    sBox:SetPoint("TOPLEFT", 2, -20)
    sBox:SetPoint("TOPRIGHT", -2, -20)
    sBox:SetHeight(184)
    ApplyBackdrop(sBox, 0.72, 0.25, 0.65, 0.85)

    UI.statLines = {}
    for i = 1, 9 do
        local fs = sBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 10, -10 - (i - 1) * 18)
        fs:SetPoint("TOPRIGHT", -10, -10 - (i - 1) * 18)
        fs:SetJustifyH("LEFT")
        UI.statLines[i] = fs
    end

    local bResetStreak = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bResetStreak:SetSize(196, 22)
    bResetStreak:SetPoint("TOPLEFT", 4, -214)
    bResetStreak:SetText("Reset Active Streak")
    bResetStreak:SetScript("OnClick", function() SendServerCmd(".gsobj resetstreak") end)

    local bRefreshStats = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bRefreshStats:SetSize(196, 22)
    bRefreshStats:SetPoint("LEFT", bResetStreak, "RIGHT", 8, 0)
    bRefreshStats:SetText("Refresh Stats")
    bRefreshStats:SetScript("OnClick", function() SendServerCmd(".gsobj sync") end)

    local bReloadPacks = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bReloadPacks:SetSize(196, 22)
    bReloadPacks:SetPoint("TOPLEFT", 4, -242)
    bReloadPacks:SetText("Reload .ini Packs (.gsobj reload)")
    bReloadPacks:SetScript("OnClick", function() SendServerCmd(".gsobj reload") end)

    local bExportPacks = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bExportPacks:SetSize(196, 22)
    bExportPacks:SetPoint("LEFT", bReloadPacks, "RIGHT", 8, 0)
    bExportPacks:SetText("Export Default .ini Packs")
    bExportPacks:SetScript("OnClick", function() SendServerCmd(".gsobj export") end)

    local packTip = tab4:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    packTip:SetPoint("TOPLEFT", 4, -276)
    packTip:SetWidth(396)
    packTip:SetJustifyH("LEFT")
    packTip:SetText("Community packs: Drop any custom .ini file inside configs/modules/objectives/bounties/community/ and click 'Reload .ini Packs' to load new Nemesis bosses live without restarting!")
end

--- TAB 5: Options ---
do
    local tab5 = tabContents[5]

    local optHdr = tab5:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    optHdr:SetPoint("TOPLEFT", 4, -2)
    optHdr:SetText("Display & Addon Options")

    local function CreateOptCB(yOff, label, dbKey, onToggle)
        local cb = CreateFrame("CheckButton", nil, tab5, "UICheckButtonTemplate")
        cb:SetSize(22, 22)
        cb:SetPoint("TOPLEFT", 2, yOff)
        local txt = cb:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        txt:SetPoint("LEFT", cb, "RIGHT", 4, 0)
        txt:SetText(label)
        cb.dbKey = dbKey
        cb:SetScript("OnClick", function(self)
            local val = self:GetChecked() and true or false
            if GlobalScalingObjectivesUIDB then GlobalScalingObjectivesUIDB[dbKey] = val end
            if onToggle then onToggle(val) end
            if UI.blizzPanel and UI.blizzPanel:IsShown() and RefreshBlizzOptionsPanel then
                RefreshBlizzOptionsPanel()
            end
        end)
        return cb
    end

    UI.optCBs = {
        CreateOptCB(-24,  "Show Floating Objectives Tracker HUD", "showHUD", function() RefreshTrackerHUD() end),
        CreateOptCB(-46,  "Lock Floating Tracker HUD position", "lockHUD"),
        CreateOptCB(-68,  "Highlight exact Wanted Bounty GUID on creature tooltips", "showUnitTooltip"),
        CreateOptCB(-90,  "Show Objective Complete celebration toasts", "showToasts"),
        CreateOptCB(-112, "Play sound on objective completion", "playSounds"),
        CreateOptCB(-134, "Show Minimap button", "showMinimap", function(val)
            if GSO_MinimapButton then
                if val then GSO_MinimapButton:Show() else GSO_MinimapButton:Hide() end
            end
        end),
    }

    UI.btnDemo = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnDemo:SetSize(196, 22)
    UI.btnDemo:SetPoint("TOPLEFT", 4, -172)
    UI.btnDemo:SetText("Preview Tracker & Toast")
    UI.btnDemo:SetScript("OnClick", function()
        OBJ.demoMode = true
        RefreshTrackerHUD()
        ShowCompletionToast("T3 Nemesis", "Khepri-Ra [Flamebound, Thornguard]", 180, 6, 0, 1)
    end)

    UI.btnResetPos = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnResetPos:SetSize(196, 22)
    UI.btnResetPos:SetPoint("LEFT", UI.btnDemo, "RIGHT", 8, 0)
    UI.btnResetPos:SetText("Reset Window Positions")
    UI.btnResetPos:SetScript("OnClick", function()
        trackerHUD:ClearAllPoints()
        trackerHUD:SetPoint("TOPRIGHT", UIParent, "TOPRIGHT", -220, -530)
        panel:ClearAllPoints()
        panel:SetPoint("CENTER", UIParent, "CENTER", 0, 0)
        if GlobalScalingObjectivesUIDB then
            GlobalScalingObjectivesUIDB.hudPoint   = { "TOPRIGHT", "UIParent", "TOPRIGHT", -220, -530 }
            GlobalScalingObjectivesUIDB.panelPoint = { "CENTER",   "UIParent", "CENTER",   0,    0    }
        end
        PrintMsg("Window positions reset.")
    end)

    local cmdHint = tab5:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    cmdHint:SetPoint("TOPLEFT", 4, -208)
    cmdHint:SetWidth(396)
    cmdHint:SetJustifyH("LEFT")
    cmdHint:SetText("Slash commands: /gsobj (or /gso) | /gsobj config | /gsobj rewards | /gsobj stats | /gsobj hud | /gsobj bounty [1|2|3] | /gsobj reroll | /gsobj sync | /gsobj demo | /gsobj minimap")
end

RefreshPanelUI = function()
    if OBJ.synced then
        UI.panelSyncLabel:SetText("|cff40ff80Synced|r" .. (OBJ.isAdmin and " |cffffd700(Admin)|r" or ""))
    else
        UI.panelSyncLabel:SetText("|cffffaa00Waiting sync...|r")
    end

    local c = OBJ.cfg
    local z = OBJ.zone
    local b = OBJ.bounty
    local inst = OBJ.inst
    local st = OBJ.stats

    -- Tab 1: Active
    local zoneName = GetRealZoneText() or ("Zone #" .. tostring(z.zoneId))
    if z.active then
        UI.actZoneLine:SetText(string.format("|cff66eeff[Zone - %s]|r %s  (|cffffd700%d/%d|r)%s",
            zoneName, z.title, z.progress, z.goal, z.completed and " |cff40ff80[DONE]|r" or ""))
    else
        UI.actZoneLine:SetText("|cff888888[Zone] No active Overworld objective here.|r")
    end

    if b.active then
        local td = TIER_LABELS[b.tier] or TIER_LABELS[1]
        local timerStr = FormatCountdown(b.remSec, b.combatGrace)
        local timerPart = (timerStr ~= "") and (" | " .. timerStr) or ""
        local cPart = (b.councilTag and b.councilTag ~= "") and (" |cffffd700[" .. b.councilTag .. "]|r") or ""
        UI.actBountyLine:SetText(string.format("%s[%s %s]|r |cffffffff%s|r%s - |cff66eeff%dyd %s|r | HP %d%%%s",
            td.color, td.short, td.name, b.name, cPart, b.dist, b.dir, b.hpPct, timerPart))
        local titlePart = (b.title ~= "") and ("<" .. b.title .. ">  ") or ""
        if b.affixMask and b.affixMask > 0 then
            UI.actBountyAfxLine:SetText("  " .. titlePart .. "Traits: " .. FormatBountyAffixes(b.affixMask))
        else
            UI.actBountyAfxLine:SetText("  |cffaaaaaa" .. titlePart .. "(Base Tier Empowerment)|r")
        end
    else
        UI.actBountyLine:SetText("|cff888888[Bounty] None active. Spawn a T1 / T2 / T3 Nemesis below!|r")
        UI.actBountyAfxLine:SetText("")
    end

    if inst.active then
        local tag = inst.isRaid and "|cffff6655[Raid]|r" or "|cff66ccff[Dungeon]|r"
        UI.actInstLine:SetText(string.format("%s Trash: %d/%d  |  Bosses: |cffffd700%d/%d|r%s",
            tag, inst.trashProg, inst.trashGoal, inst.bossProg, inst.bossGoal,
            inst.completed and " |cff40ff80[DONE]|r" or ""))
    else
        UI.actInstLine:SetText("|cff888888[Instance] Enter any Dungeon or Raid to start an instance objective.|r")
    end

    UI.actStreakLine:SetText(string.format("Streak: |cffffd700x%d|r (+%d%%, max x%d) | Mode: %s | %s",
        st.streak, c.streak and (st.streak * c.streakPct) or 0, c.streakMax,
        c.tempsummon and "|cff66eeffNemesis|r" or "|cffffaa33Promote|r",
        c.enable and "|cff40ff80ON|r" or "|cffff4444OFF|r"))

    for i = 1, 3 do
        local d = OBJ.dailies[i]
        if d then
            UI.dailyRows[i]:SetText(string.format("#%d %s  (|cffffd700%d/%d|r)%s",
                i, d.title, d.progress, d.goal, d.completed and " |cff40ff80[DONE]|r" or ""))
        else
            UI.dailyRows[i]:SetText(i == 1 and "|cff888888No daily contracts active.|r" or "")
        end
    end

    -- Tab 2 & 3
    FormatToggleBtn(UI.cZone,        "Zone Obj",   c.zone)
    FormatToggleBtn(UI.cBounty,      "Bounties",   c.bounty)
    FormatToggleBtn(UI.cBountyAffix, "B.Affixes",  c.bountyAffix)
    FormatToggleBtn(UI.cTempSummon,  "NemesisSpn", c.tempsummon)
    FormatToggleBtn(UI.cNeutral,     "Neutral",    c.neutral)
    FormatToggleBtn(UI.cEscorts,     "Escorts",    c.escorts)
    FormatToggleBtn(UI.cInInst,      "In Dun/Rd",  c.inInstances)
    FormatToggleBtn(UI.cDungeon,     "Dun Obj",    c.dungeon)
    FormatToggleBtn(UI.cRaid,        "Raid Obj",   c.raid)
    FormatToggleBtn(UI.cDaily,       "Dailies",    c.daily)
    FormatToggleBtn(UI.cXP,          "QuestXP",    c.xp)
    FormatToggleBtn(UI.cStreak,      "Streak",     c.streak)

    for k, eb in pairs(UI.cfgBoxes) do
        SyncEditBoxText(eb, tostring(c[k] or 0))
    end

    -- Tab 4: Stats
    UI.statLines[1]:SetText("Active Session Streak: |cffffd700x" .. tostring(st.streak) .. "|r")
    UI.statLines[2]:SetText("Total Objectives Completed: |cff40ff80" .. tostring(st.total) .. "|r")
    UI.statLines[3]:SetText("  Zone Objectives: |cffffffff" .. tostring(st.zones) .. "|r")
    UI.statLines[4]:SetText("  Wanted Bounties Defeated: |cffffffff" .. tostring(st.bounties) .. "|r")
    UI.statLines[5]:SetText("  Dungeon & Raid Objectives: |cffffffff" .. tostring(st.instances) .. "|r")
    UI.statLines[6]:SetText("  Daily Contracts: |cffffffff" .. tostring(st.dailies) .. "|r")
    UI.statLines[7]:SetText("Total Gold Earned: |cffffd700" .. tostring(st.gold) .. "g|r")
    UI.statLines[8]:SetText("Total Emblems Earned: |cff66ccff" .. tostring(st.emblems) .. "|r  (ItemID " .. tostring(c.emblemId) .. ")")
    UI.statLines[9]:SetText(string.format("Loaded .ini Presets: |cff66eeffT1: %d|r | |cffffaa33T2: %d|r | |cffff5555T3: %d|r  (Total: %d)",
        c.pT1Count, c.pT2Count, c.pT3Count, c.pT1Count + c.pT2Count + c.pT3Count))

    -- Tab 5: Options
    if GlobalScalingObjectivesUIDB then
        for _, cb in ipairs(UI.optCBs) do
            cb:SetChecked(GlobalScalingObjectivesUIDB[cb.dbKey] and true or false)
        end
    end
end

--------------------------------------------------------------------------------
-- 4. Draggable Minimap Button (135 deg) + Right-Click Quick Menu
--------------------------------------------------------------------------------

local quickDropdown = CreateFrame("Frame", "GSO_QuickDropDown", UIParent, "UIDropDownMenuTemplate")

local function InitQuickDropdown(self, level)
    local info = UIDropDownMenu_CreateInfo()
    info.isTitle = true
    info.notCheckable = true
    info.text = "|cff33ccffObjectives & Bounties Menu|r"
    UIDropDownMenu_AddButton(info, level)

    local items = {
        {
            text = (GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.showHUD) and "Hide Tracker HUD" or "Show Tracker HUD",
            func = function()
                GlobalScalingObjectivesUIDB.showHUD = not GlobalScalingObjectivesUIDB.showHUD
                RefreshTrackerHUD()
            end,
        },
        { text = "Spawn Random Bounty",                  func = function() SendServerCmd(".gsobj bounty spawn") end },
        { text = "|cff66eeffSpawn Tier 1 (Lieutenant)|r", func = function() SendServerCmd(".gsobj bounty 1") end },
        { text = "|cffffaa33Spawn Tier 2 (Champion)|r",   func = function() SendServerCmd(".gsobj bounty 2") end },
        { text = "|cffff5555Spawn Tier 3 (Nemesis)|r",    func = function() SendServerCmd(".gsobj bounty 3") end },
        { text = "Clear Active Bounty",                  func = function() SendServerCmd(".gsobj bounty clear") end },
        { text = "Reroll Zone Objective",                func = function() SendServerCmd(".gsobj reroll zone") end },
        { text = "Reload Community .ini Packs",          func = function() SendServerCmd(".gsobj reload") end },
    }

    for _, def in ipairs(items) do
        local btn = UIDropDownMenu_CreateInfo()
        btn.notCheckable = true
        btn.text = def.text
        btn.func = def.func
        UIDropDownMenu_AddButton(btn, level)
    end
end

UIDropDownMenu_Initialize(quickDropdown, InitQuickDropdown, "MENU")

local minimapBtn = CreateFrame("Button", "GSO_MinimapButton", Minimap)
minimapBtn:SetSize(31, 31)
minimapBtn:SetFrameStrata("MEDIUM")
minimapBtn:SetFrameLevel(8)
minimapBtn:RegisterForClicks("LeftButtonUp", "RightButtonUp")
minimapBtn:RegisterForDrag("LeftButton")
minimapBtn:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight")

do
    local mmBg = minimapBtn:CreateTexture(nil, "BACKGROUND")
    mmBg:SetTexture("Interface\\Icons\\INV_Misc_Note_01")
    mmBg:SetSize(20, 20)
    mmBg:SetPoint("CENTER", 0, 1)

    local mmBorder = minimapBtn:CreateTexture(nil, "OVERLAY")
    mmBorder:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder")
    mmBorder:SetSize(52, 52)
    mmBorder:SetPoint("TOPLEFT", 0, 0)
end

UpdateMinimapPosition = function()
    local angle = math.rad((GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.minimapAngle) or 135)
    local x = math.cos(angle) * 80
    local y = math.sin(angle) * 80
    minimapBtn:ClearAllPoints()
    minimapBtn:SetPoint("CENTER", Minimap, "CENTER", x, y)
end

minimapBtn:SetScript("OnDragStart", function(self)
    self:SetScript("OnUpdate", function()
        local mx, my = Minimap:GetCenter()
        local cx, cy = GetCursorPosition()
        local scale  = Minimap:GetEffectiveScale()
        cx, cy = cx / scale, cy / scale
        local angle = math.deg(math.atan2(cy - my, cx - mx))
        if GlobalScalingObjectivesUIDB then GlobalScalingObjectivesUIDB.minimapAngle = angle end
        UpdateMinimapPosition()
    end)
end)
minimapBtn:SetScript("OnDragStop", function(self) self:SetScript("OnUpdate", nil) end)

minimapBtn:SetScript("OnClick", function(self, button)
    if button == "RightButton" then
        ToggleDropDownMenu(1, nil, quickDropdown, self, 0, 0)
    else
        if panel:IsShown() then panel:Hide() else RefreshPanelUI(); SelectTab(activeTab); panel:Show() end
    end
end)

minimapBtn:SetScript("OnEnter", function(self)
    GameTooltip:SetOwner(self, "ANCHOR_LEFT")
    GameTooltip:AddLine("|cff33ccffGlobal Scaling Objectives|r")
    GameTooltip:AddLine("Streak: |cffffd700x" .. tostring(OBJ.stats.streak) .. "|r  |  Done: " .. tostring(OBJ.stats.total), 1, 1, 1)
    if OBJ.bounty.active then
        local td = TIER_LABELS[OBJ.bounty.tier] or TIER_LABELS[1]
        GameTooltip:AddLine(string.format("%s[%s]|r %s (%d yd %s)", td.color, td.short, OBJ.bounty.name, OBJ.bounty.dist, OBJ.bounty.dir), 1, 0.9, 0.6)
        if OBJ.bounty.affixMask and OBJ.bounty.affixMask > 0 then
            GameTooltip:AddLine("  Traits: " .. FormatBountyAffixes(OBJ.bounty.affixMask), 0.9, 0.9, 0.9)
        end
    end
    GameTooltip:AddLine(" ")
    GameTooltip:AddLine("|cff00ff00Left-Click:|r Open Objectives Panel", 0.8, 0.8, 0.8)
    GameTooltip:AddLine("|cff00ff00Right-Click:|r Quick Spawn T1/T2/T3 Menu", 0.8, 0.8, 0.8)
    GameTooltip:Show()
end)
minimapBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

--------------------------------------------------------------------------------
-- 5. Exact Per-GUID Wanted Bounty Tooltip Integration
--------------------------------------------------------------------------------

GameTooltip:HookScript("OnTooltipCleared", function(self) self._gsoStamped = nil end)

GameTooltip:HookScript("OnTooltipSetUnit", function(self)
    if self._gsoStamped or not GlobalScalingObjectivesUIDB or not GlobalScalingObjectivesUIDB.showUnitTooltip or not OBJ.synced or not OBJ.cfg.enable then
        return
    end
    local _, unit = self:GetUnit()
    if not unit or UnitIsPlayer(unit) then return end
    if OBJ.bounty.active and OBJ.bounty.guidHex ~= "" then
        local uGuid = NormalizeGuidHex(UnitGUID(unit))
        local matched = false
        if uGuid ~= "" then
            for _, gTok in ipairs({ strsplit(",", OBJ.bounty.guidHex) }) do
                if uGuid == NormalizeGuidHex(gTok) then
                    matched = true
                    break
                end
            end
        end
        if matched then
            local td = TIER_LABELS[OBJ.bounty.tier] or TIER_LABELS[1]
            local cInfo = (OBJ.bounty.councilTag and OBJ.bounty.councilTag ~= "") and (" [" .. OBJ.bounty.councilTag .. "]") or ""
            self._gsoStamped = true
            self:AddLine("|cff33ccff[OBJ]|r " .. td.color .. "WANTED " .. string.upper(td.name) .. " (" .. td.short .. ")" .. cInfo .. "|r", 1.0, 0.85, 0.30)
            if OBJ.bounty.affixMask and OBJ.bounty.affixMask > 0 then
                self:AddLine("  Traits: " .. FormatBountyAffixes(OBJ.bounty.affixMask), 0.95, 0.90, 0.80)
            end
            self:Show()
        end
    end
end)

--------------------------------------------------------------------------------
-- 6. Protocol Parser (CHAT_MSG_ADDON prefix "GSO") & Event Loop
--------------------------------------------------------------------------------

local function RefreshAllViews()
    RefreshTrackerHUD()
    if panel:IsShown() then RefreshPanelUI() end
    if UI.blizzPanel and UI.blizzPanel:IsShown() and RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
end

local function HandleAddonMessage(msg)
    if not msg or msg == "" then return end
    local p = { strsplit("|", msg) }
    local tag = p[1]

    if tag == "CFG1" then
        OBJ.synced              = true
        OBJ.cfg.enable          = (tonumber(p[2]) == 1)
        OBJ.cfg.zone            = (tonumber(p[3]) == 1)
        OBJ.cfg.bounty          = (tonumber(p[4]) == 1)
        OBJ.cfg.dungeon         = (tonumber(p[5]) == 1)
        OBJ.cfg.raid            = (tonumber(p[6]) == 1)
        OBJ.cfg.daily           = (tonumber(p[7]) == 1)
        OBJ.cfg.autogen         = (tonumber(p[8]) == 1)
        OBJ.cfg.chat            = (tonumber(p[9]) == 1)
        OBJ.cfg.xp              = (tonumber(p[10]) == 1)
        OBJ.cfg.streak          = (tonumber(p[11]) == 1)
        OBJ.cfg.zoneKills       = tonumber(p[12]) or 12
        OBJ.cfg.zoneElites      = tonumber(p[13]) or 4
        OBJ.cfg.bountyRad       = tonumber(p[14]) or 250
        OBJ.cfg.tempsummon      = (tonumber(p[15]) == 1)
        OBJ.cfg.neutral         = (tonumber(p[16]) == 1)
        OBJ.cfg.escorts         = (tonumber(p[17]) == 1)
        OBJ.cfg.inInstances     = (tonumber(p[18]) == 1)
        OBJ.cfg.autoSpawnSec    = tonumber(p[19]) or 0
        OBJ.cfg.autoSpawnChance = tonumber(p[20]) or 35
        OBJ.isAdmin             = (tonumber(p[21]) == 1)
        OBJ.cfg.bountyAffix     = (tonumber(p[22]) == 1)
        OBJ.cfg.bountyAffixCnt  = tonumber(p[23]) or 1
        RefreshAllViews()

    elseif tag == "CFG2" then
        OBJ.cfg.emblemId       = tonumber(p[2]) or 49426
        OBJ.cfg.zoneGold       = tonumber(p[3]) or 25
        OBJ.cfg.zoneEmb        = tonumber(p[4]) or 1
        OBJ.cfg.t1Gold         = tonumber(p[5]) or 35
        OBJ.cfg.t1Emb          = tonumber(p[6]) or 1
        OBJ.cfg.t2Gold         = tonumber(p[7]) or 65
        OBJ.cfg.t2Emb          = tonumber(p[8]) or 3
        OBJ.cfg.t3Gold         = tonumber(p[9]) or 120
        OBJ.cfg.t3Emb          = tonumber(p[10]) or 5
        OBJ.cfg.dunGold        = tonumber(p[11]) or 60
        OBJ.cfg.dunEmb         = tonumber(p[12]) or 3
        OBJ.cfg.raidGold       = tonumber(p[13]) or 120
        OBJ.cfg.raidEmb        = tonumber(p[14]) or 5
        OBJ.cfg.dailyGold      = tonumber(p[15]) or 50
        OBJ.cfg.dailyEmb       = tonumber(p[16]) or 2
        OBJ.cfg.streakPct      = tonumber(p[17]) or 10
        OBJ.cfg.streakMax      = tonumber(p[18]) or 5
        OBJ.cfg.bountyAffixPct = tonumber(p[19]) or 25
        OBJ.cfg.bountyAffixEmb = tonumber(p[20]) or 1
        RefreshAllViews()

    elseif tag == "CFG3" then
        OBJ.cfg.t1Weight   = tonumber(p[2]) or 55
        OBJ.cfg.t2Weight   = tonumber(p[3]) or 30
        OBJ.cfg.t3Weight   = tonumber(p[4]) or 15
        OBJ.cfg.t1Dur      = tonumber(p[5]) or 480
        OBJ.cfg.t2Dur      = tonumber(p[6]) or 600
        OBJ.cfg.t3Dur      = tonumber(p[7]) or 900
        OBJ.cfg.dunTrash   = tonumber(p[8]) or 20
        OBJ.cfg.dunBoss    = tonumber(p[9]) or 2
        OBJ.cfg.raidBoss   = tonumber(p[10]) or 3
        OBJ.cfg.dailyCount = tonumber(p[11]) or 3
        OBJ.cfg.pT1Count   = tonumber(p[12]) or 0
        OBJ.cfg.pT2Count   = tonumber(p[13]) or 0
        OBJ.cfg.pT3Count   = tonumber(p[14]) or 0
        RefreshAllViews()

    elseif tag == "ZONE" then
        OBJ.synced         = true
        OBJ.zone.active    = (tonumber(p[2]) == 1)
        OBJ.zone.completed = (tonumber(p[3]) == 1)
        OBJ.zone.eliteOnly = (tonumber(p[4]) == 1)
        OBJ.zone.zoneId    = tonumber(p[5]) or 0
        OBJ.zone.progress  = tonumber(p[6]) or 0
        OBJ.zone.goal      = tonumber(p[7]) or 12
        OBJ.zone.title     = p[8] or ""
        RefreshAllViews()

    elseif tag == "BOUNTY" then
        OBJ.bounty.active      = (tonumber(p[2]) == 1)
        OBJ.bounty.tier        = tonumber(p[3]) or 1
        OBJ.bounty.entry       = tonumber(p[4]) or 0
        OBJ.bounty.dist        = tonumber(p[5]) or 0
        OBJ.bounty.dir         = p[6] or "-"
        OBJ.bounty.hpPct       = tonumber(p[7]) or 100
        OBJ.bounty.affixMask   = tonumber(p[8]) or 0
        OBJ.bounty.remSec      = tonumber(p[9]) or 0
        OBJ.bounty.combatGrace = (tonumber(p[10]) == 1)
        OBJ.bounty.guidHex     = p[11] or ""
        OBJ.bounty.name        = p[12] or ""
        OBJ.bounty.title       = p[13] or ""
        OBJ.bounty.councilTag  = p[14] or ""
        RefreshAllViews()

    elseif tag == "RADAR" then
        if OBJ.bounty.active then
            OBJ.bounty.dist        = tonumber(p[2]) or 0
            OBJ.bounty.dir         = p[3] or "-"
            OBJ.bounty.hpPct       = tonumber(p[4]) or 100
            OBJ.bounty.remSec      = tonumber(p[5]) or 0
            OBJ.bounty.combatGrace = (tonumber(p[6]) == 1)
            RefreshAllViews()
        end

    elseif tag == "INST" then
        OBJ.inst.active    = (tonumber(p[2]) == 1)
        OBJ.inst.completed = (tonumber(p[3]) == 1)
        OBJ.inst.isRaid    = (tonumber(p[4]) == 1)
        OBJ.inst.mapId     = tonumber(p[5]) or 0
        OBJ.inst.trashProg = tonumber(p[6]) or 0
        OBJ.inst.trashGoal = tonumber(p[7]) or 0
        OBJ.inst.bossProg  = tonumber(p[8]) or 0
        OBJ.inst.bossGoal  = tonumber(p[9]) or 0
        RefreshAllViews()

    elseif tag == "DAILY" and p[2] == "CLEAR" then
        OBJ.dailies = {}
        RefreshAllViews()

    elseif tag == "DAILY" then
        table.insert(OBJ.dailies, {
            completed = (tonumber(p[3]) == 1),
            progress  = tonumber(p[4]) or 0,
            goal      = tonumber(p[5]) or 1,
            title     = p[6] or "",
        })
        RefreshAllViews()

    elseif tag == "STATS" then
        OBJ.stats.streak    = tonumber(p[2]) or 0
        OBJ.stats.total     = tonumber(p[3]) or 0
        OBJ.stats.zones     = tonumber(p[4]) or 0
        OBJ.stats.bounties  = tonumber(p[5]) or 0
        OBJ.stats.instances = tonumber(p[6]) or 0
        OBJ.stats.dailies   = tonumber(p[7]) or 0
        OBJ.stats.gold      = tonumber(p[8]) or 0
        OBJ.stats.emblems   = tonumber(p[9]) or 0
        RefreshAllViews()

    elseif tag == "COMPLETE" then
        ShowCompletionToast(p[2], p[3], tonumber(p[4]) or 0, tonumber(p[5]) or 0, tonumber(p[6]) or 0, tonumber(p[7]) or 0)
    end
end

local eventFrame = CreateFrame("Frame")
eventFrame:RegisterEvent("ADDON_LOADED")
eventFrame:RegisterEvent("PLAYER_ENTERING_WORLD")
eventFrame:RegisterEvent("ZONE_CHANGED_NEW_AREA")
eventFrame:RegisterEvent("CHAT_MSG_ADDON")

local pendingSyncAt = 0

local function InitSavedVariables()
    if type(GlobalScalingObjectivesUIDB) ~= "table" then GlobalScalingObjectivesUIDB = {} end
    for k, v in pairs(DEFAULT_DB) do
        if GlobalScalingObjectivesUIDB[k] == nil then GlobalScalingObjectivesUIDB[k] = v end
    end

    if type(GlobalScalingObjectivesUIDB.hudPoint) == "table" then
        local hp = GlobalScalingObjectivesUIDB.hudPoint
        trackerHUD:ClearAllPoints()
        trackerHUD:SetPoint(hp[1] or "TOPRIGHT", UIParent, hp[3] or "TOPRIGHT", hp[4] or -220, hp[5] or -530)
    end
    if type(GlobalScalingObjectivesUIDB.panelPoint) == "table" then
        local pp = GlobalScalingObjectivesUIDB.panelPoint
        panel:ClearAllPoints()
        panel:SetPoint(pp[1] or "CENTER", UIParent, pp[3] or "CENTER", pp[4] or 0, pp[5] or 0)
    end

    UpdateMinimapPosition()
    if GlobalScalingObjectivesUIDB.showMinimap then minimapBtn:Show() else minimapBtn:Hide() end
    RefreshTrackerHUD()
end

eventFrame:SetScript("OnEvent", function(self, event, arg1, arg2)
    if event == "ADDON_LOADED" and arg1 == ADDON_NAME then
        InitSavedVariables()
        SelectTab(1)
    elseif event == "PLAYER_ENTERING_WORLD" then
        pendingSyncAt = GetTime() + 2.4
    elseif event == "ZONE_CHANGED_NEW_AREA" then
        pendingSyncAt = GetTime() + 1.3
    elseif event == "CHAT_MSG_ADDON" and arg1 == ADDON_PREFIX then
        HandleAddonMessage(arg2)
    end
end)

eventFrame:SetScript("OnUpdate", function(self, elapsed)
    local now = GetTime()
    if pendingSyncAt > 0 and now >= pendingSyncAt then
        pendingSyncAt = 0
        SendServerCmd(".gsobj sync")
    end
    if compToast:IsShown() and compToast.hideAt > 0 then
        local rem = compToast.hideAt - now
        if rem <= 0 then compToast:Hide() elseif rem < 1.0 then compToast:SetAlpha(rem) end
    end
end)

--------------------------------------------------------------------------------
-- 7. Blizzard Interface -> AddOns Options Panel (355px safe width)
--------------------------------------------------------------------------------

do
    local blizzPanel = CreateFrame("Frame", "GSO_InterfaceOptionsPanel", UIParent)
    blizzPanel.name = "Global Scaling Objectives"
    UI.blizzPanel = blizzPanel

    local bpTitle = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontNormalLarge")
    bpTitle:SetPoint("TOPLEFT", 16, -16)
    bpTitle:SetText("|cff33ccffGlobal Scaling Objectives UI|r  |cff888888v2.1.0|r")

    local bpSub = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
    bpSub:SetPoint("TOPLEFT", bpTitle, "BOTTOMLEFT", 0, -6)
    bpSub:SetWidth(355)
    bpSub:SetJustifyH("LEFT")
    bpSub:SetText("Companion UI for mod-global-scaling-objectives: 3-Tier TempSummon Nemesis Bounties with BlankAI, themed escorts, countdown timers, community .ini packs, Zone/Instance Objectives, Daily Contracts, and live RAM tuning.")

    UI.bpStatus = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
    UI.bpStatus:SetPoint("TOPLEFT", bpSub, "BOTTOMLEFT", 0, -10)
    UI.bpStatus:SetWidth(355)
    UI.bpStatus:SetJustifyH("LEFT")
    UI.bpStatus:SetText("Server: Waiting sync...\nStreak: x0 | Completed: 0")

    local bpOpenBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpOpenBtn:SetSize(180, 22)
    bpOpenBtn:SetPoint("TOPLEFT", UI.bpStatus, "BOTTOMLEFT", 0, -10)
    bpOpenBtn:SetText("Open Panel (/gsobj)")
    bpOpenBtn:SetScript("OnClick", function()
        if InterfaceOptionsFrame and InterfaceOptionsFrame:IsShown() then InterfaceOptionsFrame:Hide() end
        RefreshPanelUI(); SelectTab(activeTab); panel:Show()
    end)

    local bpSyncBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpSyncBtn:SetSize(145, 22)
    bpSyncBtn:SetPoint("LEFT", bpOpenBtn, "RIGHT", 8, 0)
    bpSyncBtn:SetText("Resync (.gsobj)")
    bpSyncBtn:SetScript("OnClick", function() SendServerCmd(".gsobj sync") end)

    local bpOptHdr = blizzPanel:CreateFontString(nil, "ARTWORK", "GameFontNormal")
    bpOptHdr:SetPoint("TOPLEFT", bpOpenBtn, "BOTTOMLEFT", 0, -14)
    bpOptHdr:SetText("Display & Addon Options")

    UI.bpCheckboxes = {}
    local bpDefs = {
        { label = "Show Floating Objectives Tracker HUD",             dbKey = "showHUD", isHUD = true },
        { label = "Lock Floating Tracker HUD position",               dbKey = "lockHUD" },
        { label = "Highlight exact Wanted Bounty GUID on tooltips",   dbKey = "showUnitTooltip" },
        { label = "Show Objective Complete celebration toasts",       dbKey = "showToasts" },
        { label = "Play sound on objective completion",               dbKey = "playSounds" },
        { label = "Show Minimap button",                              dbKey = "showMinimap", isMinimap = true },
    }

    for idx, def in ipairs(bpDefs) do
        local cb = CreateFrame("CheckButton", "GSO_BlizzOptCB" .. idx, blizzPanel, "UICheckButtonTemplate")
        cb:SetSize(20, 20)
        cb:SetPoint("TOPLEFT", bpOptHdr, "BOTTOMLEFT", 0, -4 - (idx - 1) * 21)
        local lbl = cb:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
        lbl:SetPoint("LEFT", cb, "RIGHT", 4, 0)
        lbl:SetText(def.label)
        cb.dbKey = def.dbKey
        cb:SetScript("OnClick", function(self)
            local val = self:GetChecked() and true or false
            if GlobalScalingObjectivesUIDB then GlobalScalingObjectivesUIDB[def.dbKey] = val end
            if def.isMinimap and GSO_MinimapButton then
                if val then GSO_MinimapButton:Show() else GSO_MinimapButton:Hide() end
            end
            if def.isHUD then RefreshTrackerHUD() end
            if panel:IsShown() then RefreshPanelUI() end
        end)
        UI.bpCheckboxes[idx] = cb
    end

    local bpDemoBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpDemoBtn:SetSize(165, 22)
    bpDemoBtn:SetPoint("TOPLEFT", bpOptHdr, "BOTTOMLEFT", 0, -138)
    bpDemoBtn:SetText("Preview Tracker & Toast")
    bpDemoBtn:SetScript("OnClick", function() UI.btnDemo:Click() end)

    local bpResetBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpResetBtn:SetSize(170, 22)
    bpResetBtn:SetPoint("LEFT", bpDemoBtn, "RIGHT", 8, 0)
    bpResetBtn:SetText("Reset Window Positions")
    bpResetBtn:SetScript("OnClick", function() UI.btnResetPos:Click() end)

    RefreshBlizzOptionsPanel = function()
        local syncStr = OBJ.synced and "|cff40ff80Synced|r" or "|cffffaa00Waiting sync...|r"
        local modStr  = OBJ.cfg.enable and "|cff40ff80ENABLED|r" or "|cffff4444DISABLED|r"
        UI.bpStatus:SetText(string.format("Server: %s   |   Module: %s\nStreak: |cffffd700x%d|r | Done: %d | Presets: %d",
            syncStr, modStr, OBJ.stats.streak, OBJ.stats.total, OBJ.cfg.pT1Count + OBJ.cfg.pT2Count + OBJ.cfg.pT3Count))
        if GlobalScalingObjectivesUIDB then
            for _, cb in ipairs(UI.bpCheckboxes) do
                cb:SetChecked(GlobalScalingObjectivesUIDB[cb.dbKey] and true or false)
            end
        end
    end

    blizzPanel:SetScript("OnShow", RefreshBlizzOptionsPanel)
    blizzPanel.refresh = RefreshBlizzOptionsPanel
    InterfaceOptions_AddCategory(blizzPanel)
end

--------------------------------------------------------------------------------
-- 8. Slash Commands (/gsobj | /gso)
--------------------------------------------------------------------------------

SLASH_GSOUI1 = "/gsobj"
SLASH_GSOUI2 = "/gso"
SlashCmdList["GSOUI"] = function(msg)
    msg = string.lower(string.gsub(msg or "", "^%s*(.-)%s*$", "%1"))
    local cmd, arg = string.match(msg, "^(%S+)%s*(.*)$")
    cmd = cmd or ""

    if cmd == "" or cmd == "ui" then
        if panel:IsShown() then panel:Hide() else RefreshPanelUI(); SelectTab(activeTab); panel:Show() end
    elseif cmd == "config" or cmd == "set" then
        SelectTab(2); panel:Show()
    elseif cmd == "rewards" then
        SelectTab(3); panel:Show()
    elseif cmd == "stats" or cmd == "packs" then
        SelectTab(4); panel:Show()
    elseif cmd == "hud" then
        GlobalScalingObjectivesUIDB.showHUD = not GlobalScalingObjectivesUIDB.showHUD
        RefreshTrackerHUD()
        PrintMsg("Floating Objectives Tracker " .. (GlobalScalingObjectivesUIDB.showHUD and "shown." or "hidden."))
    elseif cmd == "bounty" then
        if arg and arg ~= "" then SendServerCmd(".gsobj bounty " .. arg) else SendServerCmd(".gsobj bounty spawn") end
    elseif cmd == "reroll" then
        SendServerCmd(".gsobj reroll zone")
    elseif cmd == "reload" then
        SendServerCmd(".gsobj reload")
    elseif cmd == "sync" then
        SendServerCmd(".gsobj sync")
    elseif cmd == "demo" then
        UI.btnDemo:Click()
    elseif cmd == "minimap" then
        GlobalScalingObjectivesUIDB.showMinimap = not GlobalScalingObjectivesUIDB.showMinimap
        if GlobalScalingObjectivesUIDB.showMinimap then minimapBtn:Show() else minimapBtn:Hide() end
    else
        PrintMsg("Commands: /gsobj | /gsobj config | /gsobj rewards | /gsobj stats | /gsobj hud | /gsobj bounty [1|2|3|name] | /gsobj reroll | /gsobj reload | /gsobj sync | /gsobj demo | /gsobj minimap")
    end
end
