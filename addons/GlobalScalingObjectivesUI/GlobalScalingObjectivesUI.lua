--------------------------------------------------------------------------------
-- GlobalScalingObjectivesUI (WoW 3.3.5a Companion Addon v2.3.1)
-- Zero MPQ / Zero SQL - Real-time sync via CHAT_MSG_ADDON (prefix "GSO")
--------------------------------------------------------------------------------

local ADDON_NAME   = "GlobalScalingObjectivesUI"
local ADDON_PREFIX = "GSO"

local TIER_LABELS = {
    [1] = { name = "Lieutenant", color = "|cff66eeff", short = "T1" },
    [2] = { name = "Champion",   color = "|cffffaa33", short = "T2" },
    [3] = { name = "Nemesis",    color = "|cffff4444", short = "T3" },
}

local CURRENCY_PRESETS = {
    { id = 40752, short = "Heroism",          full = "Emblem of Heroism",  req = "WotLK (Lv 80+)" },
    { id = 40753, short = "Valor",            full = "Emblem of Valor",    req = "WotLK (Lv 80+)" },
    { id = 45624, short = "Conquest",         full = "Emblem of Conquest", req = "WotLK (Lv 80+)" },
    { id = 47241, short = "Triumph",          full = "Emblem of Triumph",  req = "WotLK (Lv 80+)" },
    { id = 49426, short = "Frost",            full = "Emblem of Frost",    req = "WotLK (Lv 80+)" },
    { id = 29434, short = "Badge of Justice", full = "Badge of Justice",   req = "TBC (Lv 70+)"   },
    { id = 0,     short = "None (Off)",       full = "Disabled (Gold/XP)", req = "No currency"    },
}

local function GetCurrencyNameById(id)
    id = tonumber(id) or 0
    for _, cp in ipairs(CURRENCY_PRESETS) do
        if cp.id == id then return cp.full end
    end
    if id > 0 and GetItemInfo then
        local nm = GetItemInfo(id)
        if nm then return nm end
    end
    return (id == 0) and "None" or ("Item #" .. tostring(id))
end

local BOUNTY_AFFIXES = {
    { bit = 1,   tok = "flamebound",  name = "Flamebound",  color = "|cffff6622", desc = "Periodic Fire Nova (15 yd) + Ignite Burn DoT every 2s." },
    { bit = 2,   tok = "frostborn",   name = "Frostborn",   color = "|cff66ccff", desc = "Frost Armor (reapplies after Dispel Delay if dispelled) + Frost Nova slowing cast speed." },
    { bit = 4,   tok = "thornguard",  name = "Thornguard",  color = "|cffffd700", desc = "Level-scaled Thorns (reapplies after Dispel Delay if dispelled) + damage reduction & melee reflect." },
    { bit = 8,   tok = "stormcaller", name = "Stormcaller", color = "|cff88aaff", desc = "9-charge Lightning Shield: triggers Thunderstorm AoE + knockback at 0 charges, then reapplies after Storm Delay." },
    { bit = 16,  tok = "shadowveil",  name = "Shadowveil",  color = "|cffcc66ff", desc = "Periodic Shadow Shroud (-35% dmg taken, magic spell reflect) + Shadow Lash on tank." },
    { bit = 32,  tok = "venomous",    name = "Venomous",    color = "|cff66ee44", desc = "Stackable Poison DoT (cleansable), -12% attacker dmg & Expose Armor on melee hits." },
    { bit = 64,  tok = "arcanebound", name = "Arcanebound", color = "|cffff66dd", desc = "Arcane Explosion (20 yd) + Mind Warp (+100% spell mana cost debuff)." },
    { bit = 128, tok = "tidecaller",  name = "Tidecaller",  color = "|cff33ddcc", desc = "Water Shield (reapplies after Dispel Delay) + summons killable Healing Tide Totem healing the boss group." },
}

local DEFAULT_DB = {
    showMinimap       = true,
    minimapAngle      = 135,
    showHUD           = true,
    lockHUD           = false,
    showArrow         = true,
    lockArrow         = false,
    hideArrowInCombat = true,
    trackFreeBounties = true,
    showUnitTooltip   = true,
    showToasts        = true,
    playSounds        = true,
    enableScreenShake = true,
    shakeStrengthPct  = 100,
    hudPoint          = { "TOPRIGHT", "UIParent", "TOPRIGHT", -220, -530 },
    arrowPoint        = { "TOP",      "UIParent", "TOP",      0,    -96  },
    panelPoint        = { "CENTER",   "UIParent", "CENTER",   0,    0    },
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
        affixPoolMask   = 255,
        bountyAffixPct  = 25,
        bountyAffixEmb  = 1,
        afxThornRefl    = 5,
        afxShadowRefl   = 5,
        afxStormKb      = 20,
        afxFrostSlow    = 35,
        afxArcaneMana    = 100,
        afxTideHeal      = 3,
        afxDispelReapply = 20000,
        afxStormReapply  = 8000,
        tempsummon      = true,
        neutral         = true,
        escorts         = true,
        inDungeons      = false,
        inRaids         = false,
        inCities        = false,
        weatherOn       = true,
        weatherInSec    = 6,
        weatherOutSec   = 8,
        weatherSteps    = 5,
        weatherPct      = 100,
        shakeOn         = true,
        shakePct        = 100,
        shakeDurMs      = 1200,
        shakePulses     = 2,
        shakeEvents     = 7,
        shakeAllT3      = true,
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
        t1Gold          = 35, t1Emb    = 1, t1Xp    = 100,
        t2Gold          = 65, t2Emb    = 3, t2Xp    = 150,
        t3Gold          = 120, t3Emb   = 5, t3Xp    = 225,
        dunTrash        = 20,
        dunBoss         = 2,
        raidTrash       = 0,
        raidBoss        = 3,
        dailyCount      = 3,
        emblemId         = 0,
        customItemId     = 0,
        customItemCount  = 1,
        customItemChance = 100,
        customItemMode   = 0, -- 0=Add alongside Emblem, 1=Replace Emblem
        customItemScope  = 0, -- 0=All, 1=Bounties, 2=Dun/Raid/T3, 3=Non-Bounty, 4=Dungeons Only, 5=Raids Only
        zoneGold        = 25,  zoneEmb   = 1, zoneXp  = 100,
        dunGold         = 60,  dunEmb    = 3, dunXp   = 150,
        raidGold        = 120, raidEmb   = 5, raidXp  = 250,
        dailyGold       = 50,  dailyEmb  = 2, dailyXp = 125,
        killStreakXp    = 5,   bountyKillXp = 50,
        xpBuffPct       = 15,  xpBuffDurSec = 600,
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
        bearingDeg  = nil,
        inCombat    = false,
        hpPct       = 100,
        affixMask   = 0,
        remSec      = 0,
        combatGrace = false,
        guidHex     = "",
        name        = "",
        title       = "",
        councilTag  = "",
    },
    freeBounty = {
        active     = false,
        tier       = 1,
        dist       = 0,
        dir        = "-",
        hpPct      = 100,
        affixMask  = 0,
        bearingDeg = nil,
        inCombat   = false,
        name       = "",
    },
    presets = {
        loaded       = false,
        loading      = false,
        expectedCnt  = 0,
        list         = {},
        filtered     = {},
        search       = "",
        tierFilter   = 0,    -- 0=All, 1=T1, 2=T2, 3=T3
        kindFilter   = "A",  -- A=All, S=Solo, C=Council, M=Army
        statusFilter = 0,    -- 0=All, 1=Unkilled, 2=Defeated
        offset       = 0,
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
        gold        = 0,
        emblems     = 0,
        xpBuffPct   = 0,
        xpBuffEndAt = 0,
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

local function BuildAffixPoolTokenString(mask)
    mask = math.floor(tonumber(mask) or 0)
    if mask <= 0 then return "none" end
    if mask >= 255 then return "all" end
    local toks = {}
    for _, def in ipairs(BOUNTY_AFFIXES) do
        if HasBit(mask, def.bit) then
            table.insert(toks, def.tok)
        end
    end
    if #toks == 0 then return "none" end
    if #toks == #BOUNTY_AFFIXES then return "all" end
    return table.concat(toks, ",")
end

local function ApplyAffixPoolMask(newMask)
    newMask = math.floor(tonumber(newMask) or 0)
    if newMask < 0 then newMask = 0 end
    if newMask > 255 then newMask = 255 end
    OBJ.cfg.affixPoolMask = newMask
    SendServerCmd(".gsobj set affixpool " .. BuildAffixPoolTokenString(newMask))
    if RefreshPanelUI then RefreshPanelUI() end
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

local function ParseInputFloat(editBox, minVal, maxVal)
    local raw = (editBox and editBox:GetText()) or ""
    raw = string.gsub(raw, ",", ".")
    raw = string.gsub(raw, "^%s*(.-)%s*$", "%1")
    local num = tonumber(raw)
    if not num then return nil end
    if minVal and num < minVal then num = minVal end
    if maxVal and num > maxVal then num = maxVal end
    return math.floor(num * 10 + 0.5) / 10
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
local RefreshBountyArrow
local RefreshBlizzOptionsPanel
local ShowCompletionToast
local UpdateMinimapPosition
local SelectTab
local UpdateSecureTargetMacro
local ToggleMainPanel
local ToggleTrackerHUD
local OpenQuickMenu
local OpenBountySpawnMenu
local RefreshPresetBrowser
local RequestPresetCatalog

local function NormalizeBestiaryKey(presetId, name)
    local k = presetId
    if not k or k == "" then k = name or "" end
    k = string.lower(tostring(k))
    k = string.gsub(k, "^%s*(.-)%s*$", "%1")
    return k
end

local function EnsureBestiaryDB()
    if type(GlobalScalingObjectivesUIDB) ~= "table" then return nil end
    if type(GlobalScalingObjectivesUIDB.bestiary) ~= "table" then
        GlobalScalingObjectivesUIDB.bestiary = {}
    end
    return GlobalScalingObjectivesUIDB.bestiary
end

local function RecordBestiaryKill(presetId, tier, name)
    local db = EnsureBestiaryDB()
    if not db then return end
    local key = NormalizeBestiaryKey(presetId, name)
    if key == "" then return end
    local rec = db[key]
    if type(rec) ~= "table" then
        rec = {
            id    = presetId or "",
            name  = name or presetId or key,
            tier  = tonumber(tier) or 1,
            kills = 0,
        }
        db[key] = rec
    end
    rec.kills = (tonumber(rec.kills) or 0) + 1
    if name and name ~= "" then rec.name = name end
    if presetId and presetId ~= "" then rec.id = presetId end
    if tier and tonumber(tier) then rec.tier = tonumber(tier) end
    rec.last = date("%Y-%m-%d")
end

local function GetPresetBestiaryRecord(presetId, name)
    local db = EnsureBestiaryDB()
    if not db then return nil end
    if presetId and presetId ~= "" then
        local r = db[NormalizeBestiaryKey(presetId, "")]
        if r then return r end
    end
    if name and name ~= "" then
        local r = db[NormalizeBestiaryKey("", name)]
        if r then return r end
    end
    return nil
end

local function GetBestiaryTotals()
    local db = EnsureBestiaryDB()
    if not db then return 0, 0 end
    local uniqueCnt, totalKills = 0, 0
    for _, rec in pairs(db) do
        if type(rec) == "table" and (tonumber(rec.kills) or 0) > 0 then
            uniqueCnt = uniqueCnt + 1
            totalKills = totalKills + (tonumber(rec.kills) or 0)
        end
    end
    return uniqueCnt, totalKills
end

local COMPASS_TO_DEG = {
    N = 0, NW = 45, W = 90, SW = 135, S = 180, SE = 225, E = 270, NE = 315,
}

-- Smooth Cold-to-Hot color gradient as player approaches the bounty:
-- >=180yd Cold Blue -> 120yd Cyan -> 75yd Green -> 40yd Yellow -> 20yd Orange -> <=10yd Hot Red
local DIST_COLOR_STOPS = {
    { d = 10,  r = 1.00, g = 0.15, b = 0.15 },
    { d = 20,  r = 1.00, g = 0.48, b = 0.10 },
    { d = 40,  r = 1.00, g = 0.88, b = 0.15 },
    { d = 75,  r = 0.25, g = 1.00, b = 0.45 },
    { d = 120, r = 0.15, g = 0.90, b = 1.00 },
    { d = 180, r = 0.20, g = 0.52, b = 1.00 },
}

local function GetDistanceColor(dist)
    dist = tonumber(dist) or 180
    if dist <= DIST_COLOR_STOPS[1].d then
        local s = DIST_COLOR_STOPS[1]
        return s.r, s.g, s.b
    end
    local last = DIST_COLOR_STOPS[#DIST_COLOR_STOPS]
    if dist >= last.d then
        return last.r, last.g, last.b
    end
    for i = 1, #DIST_COLOR_STOPS - 1 do
        local a = DIST_COLOR_STOPS[i]
        local b = DIST_COLOR_STOPS[i + 1]
        if dist >= a.d and dist <= b.d then
            local t = (dist - a.d) / (b.d - a.d)
            return a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t
        end
    end
    return 0.20, 0.52, 1.00
end

local function RgbToHex(r, g, b)
    return string.format("|cff%02x%02x%02x",
        math.floor(math.max(0, math.min(1, r)) * 255 + 0.5),
        math.floor(math.max(0, math.min(1, g)) * 255 + 0.5),
        math.floor(math.max(0, math.min(1, b)) * 255 + 0.5))
end

-- WoW 3.3.5a native 2D UV texture rotation (CCW radians from UP)
local function SetTextureRotationCCW(tex, theta)
    local c = math.cos(theta)
    local s = math.sin(theta)
    -- Screen corners (xs, ys) -> inverse rotate into texture UV space around (0.5, 0.5)
    local ulx = 0.5 + (-0.5) * c - (-0.5) * s
    local uly = 0.5 + (-0.5) * s + (-0.5) * c
    local llx = 0.5 + (-0.5) * c - ( 0.5) * s
    local lly = 0.5 + (-0.5) * s + ( 0.5) * c
    local urx = 0.5 + ( 0.5) * c - (-0.5) * s
    local ury = 0.5 + ( 0.5) * s + (-0.5) * c
    local lrx = 0.5 + ( 0.5) * c - ( 0.5) * s
    local lry = 0.5 + ( 0.5) * s + ( 0.5) * c
    tex:SetTexCoord(ulx, uly, llx, lly, urx, ury, lrx, lry)
end

--------------------------------------------------------------------------------
-- 0. Smooth Damped WorldFrame Camera Shake Engine (pcall-safe, auto-restores)
--------------------------------------------------------------------------------

local shakeFrame = CreateFrame("Frame", "GSO_CameraShakeDriver", UIParent)
shakeFrame:Hide()
local shakeState = { active = false, startAt = 0, duration = 1.2, amp = 10, freq = 28, seed = 0 }

local function ResetWorldFrameShake()
    shakeState.active = false
    shakeFrame:Hide()
    pcall(function()
        WorldFrame:SetUserPlaced(false)
        WorldFrame:ClearAllPoints()
        WorldFrame:SetAllPoints()
    end)
end

local function StartClientCameraShake(ampPx, durationMs, freqHz)
    local db = GlobalScalingObjectivesUIDB
    if db and db.enableScreenShake == false then
        return
    end
    local mult = ((db and tonumber(db.shakeStrengthPct)) or 100) / 100.0
    if mult <= 0.05 then return end
    local effAmp = math.min(40, math.max(2.0, (tonumber(ampPx) or 12) * mult))
    local effDur = math.min(5.0, math.max(0.25, (tonumber(durationMs) or 1200) / 1000.0))
    local effFreq = math.min(60, math.max(12, tonumber(freqHz) or 30))
    shakeState.active   = true
    shakeState.startAt  = GetTime()
    shakeState.duration = effDur
    shakeState.amp      = effAmp
    shakeState.freq     = effFreq
    shakeState.seed     = math.random() * 6.28318
    pcall(function() WorldFrame:SetUserPlaced(false) end)
    shakeFrame:Show()
end

shakeFrame:SetScript("OnUpdate", function()
    if not shakeState.active then
        ResetWorldFrameShake()
        return
    end
    local elapsed = GetTime() - shakeState.startAt
    if elapsed >= shakeState.duration then
        ResetWorldFrameShake()
        return
    end
    local progress = elapsed / shakeState.duration
    local env = (1.0 - progress) ^ 1.5
    local a = shakeState.amp * env
    local w = shakeState.freq
    local ph = shakeState.seed
    -- Keep all 4 viewport edges strictly inside [0..W, 0..H] with constant (W-2a) x (H-2a) size!
    -- DirectX9 in WoW 3.3.5a clamps any negative/out-of-screen WorldFrame edges back to (0,0,W,H).
    local dx = (math.sin(elapsed * w + ph) * 0.72 + (math.random() * 2 - 1) * 0.28) * a
    local dy = (math.cos(elapsed * w * 1.31 + ph * 1.7) * 0.72 + (math.random() * 2 - 1) * 0.28) * a
    local left   = a + dx    -- [0, 2a] >= 0 (inward right)
    local right  = -a + dx   -- [-2a, 0] <= 0 (inward left)
    local top    = -a + dy   -- [-2a, 0] <= 0 (inward down)
    local bottom = a + dy    -- [0, 2a] >= 0 (inward up)
    local ok = pcall(function()
        WorldFrame:ClearAllPoints()
        WorldFrame:SetPoint("TOPLEFT", left, top)
        WorldFrame:SetPoint("BOTTOMRIGHT", right, bottom)
    end)
    if not ok then
        ResetWorldFrameShake()
    end
end)

--------------------------------------------------------------------------------
-- 1. Movable Compact Floating Objectives Tracker HUD
--------------------------------------------------------------------------------

local trackerHUD = CreateFrame("Frame", "GSO_TrackerHUD", UIParent)
trackerHUD:SetSize(268, 138)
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
    UI.hudPanelBtn:SetSize(56, 18)
    UI.hudPanelBtn:SetPoint("BOTTOMLEFT", 8, 7)
    UI.hudPanelBtn:SetText("Panel")

    UI.hudTargetBtn = CreateFrame("Button", "GSO_HUDTargetBtn", trackerHUD, "UIPanelButtonTemplate,SecureActionButtonTemplate")
    UI.hudTargetBtn:SetSize(60, 18)
    UI.hudTargetBtn:SetPoint("LEFT", UI.hudPanelBtn, "RIGHT", 4, 0)
    UI.hudTargetBtn:SetText("Target")
    UI.hudTargetBtn:SetAttribute("type", "macro")
    UI.hudTargetBtn:SetAttribute("macrotext", "")
    UI.hudTargetBtn:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_TOP")
        if OBJ.bounty.active and OBJ.bounty.name ~= "" then
            GameTooltip:AddLine("Click to target: |cffffaa33" .. OBJ.bounty.name .. "|r")
        else
            GameTooltip:AddLine("No active bounty to target")
        end
        GameTooltip:Show()
    end)
    UI.hudTargetBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

    local hudBountyBtn = CreateFrame("Button", nil, trackerHUD, "UIPanelButtonTemplate")
    hudBountyBtn:SetSize(64, 18)
    hudBountyBtn:SetPoint("LEFT", UI.hudTargetBtn, "RIGHT", 4, 0)
    hudBountyBtn:SetText("Bounty")
    hudBountyBtn:RegisterForClicks("LeftButtonUp", "RightButtonUp")
    hudBountyBtn:SetScript("OnClick", function(self, button)
        if button == "RightButton" then
            SendServerCmd(".gsobj bounty spawn")
        elseif OpenBountySpawnMenu then
            OpenBountySpawnMenu(self)
        else
            SendServerCmd(".gsobj bounty spawn")
        end
    end)
    hudBountyBtn:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_TOP")
        GameTooltip:AddLine("|cff33ccffSpawn Wanted Bounty|r")
        GameTooltip:AddLine("|cff00ff00Left-Click:|r Choose Tier (T1 / T2 / T3 / Random)", 1, 1, 1)
        GameTooltip:AddLine("|cff00ff00Right-Click:|r Quick Random Bounty", 0.85, 0.85, 0.85)
        GameTooltip:Show()
    end)
    hudBountyBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

    UI.hudArrowBtn = CreateFrame("Button", nil, trackerHUD, "UIPanelButtonTemplate")
    UI.hudArrowBtn:SetSize(60, 18)
    UI.hudArrowBtn:SetPoint("LEFT", hudBountyBtn, "RIGHT", 4, 0)
    UI.hudArrowBtn:SetText("Arrow")
    UI.hudArrowBtn:SetScript("OnClick", function()
        if GlobalScalingObjectivesUIDB then
            GlobalScalingObjectivesUIDB.showArrow = not GlobalScalingObjectivesUIDB.showArrow
        end
        if RefreshBountyArrow then RefreshBountyArrow() end
        if RefreshPanelUI then RefreshPanelUI() end
        if RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
    end)
end

local pendingTargetMacro = nil
UpdateSecureTargetMacro = function()
    local macro = ""
    if OBJ.bounty.active and OBJ.bounty.name and OBJ.bounty.name ~= "" then
        macro = "/target " .. OBJ.bounty.name
    end
    if InCombatLockdown() then
        pendingTargetMacro = macro
        return
    end
    pendingTargetMacro = nil
    if UI.hudTargetBtn then
        UI.hudTargetBtn:SetAttribute("macrotext", macro)
    end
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
    local xpRem = math.max(0, math.floor((st.xpBuffEndAt or 0) - GetTime()))
    local xpTag = (OBJ.cfg.xp and (st.xpBuffPct or 0) > 0 and xpRem > 0)
        and string.format(" |cffcc88ff[XP+%d%%]|r", st.xpBuffPct)
        or ""
    UI.hudHeader:SetText("|cff33ccffObjectives|r" .. streakTag .. xpTag .. (OBJ.demoMode and " |cffffd700(Demo)|r" or ""))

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
            elseif inst.isRaid and (inst.trashGoal or 0) == 0 then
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

    if UI.hudArrowBtn then
        local arrowOn = GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.showArrow
        UI.hudArrowBtn:SetText(arrowOn and "|cff40ff80Arrow|r" or "|cff999999Arrow|r")
    end
end

--------------------------------------------------------------------------------
-- 1b. Movable 3D-Style Bounty Direction Arrow (Cold-to-Hot + Auto-Hide in Combat)
--------------------------------------------------------------------------------

local bountyArrow = CreateFrame("Frame", "GSO_BountyArrow", UIParent)
bountyArrow:SetSize(196, 110)
bountyArrow:SetPoint("TOP", UIParent, "TOP", 0, -96)
bountyArrow:SetFrameStrata("MEDIUM")
bountyArrow:SetClampedToScreen(true)
bountyArrow:EnableMouse(true)
bountyArrow:SetMovable(true)
bountyArrow:RegisterForDrag("LeftButton")
bountyArrow:Hide()

bountyArrow:SetScript("OnDragStart", function(self)
    if IsShiftKeyDown() or IsControlKeyDown() then return end
    if GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.lockArrow then return end
    self._dragging = true
    self:StartMoving()
end)

bountyArrow:SetScript("OnDragStop", function(self)
    if not self._dragging then return end
    self._dragging = false
    self:StopMovingOrSizing()
    local pt, _, relPt, x, y = self:GetPoint()
    if GlobalScalingObjectivesUIDB then
        GlobalScalingObjectivesUIDB.arrowPoint = { pt, "UIParent", relPt, math.floor(x + 0.5), math.floor(y + 0.5) }
    end
end)

bountyArrow:SetScript("OnMouseUp", function(self, button)
    if self._dragging then
        self._dragging = false
        self:StopMovingOrSizing()
        return
    end

    if button == "LeftButton" and IsShiftKeyDown() then
        if ToggleMainPanel then ToggleMainPanel() end
    elseif button == "RightButton" and IsShiftKeyDown() then
        if ToggleTrackerHUD then ToggleTrackerHUD() end
    elseif (button == "RightButton" and IsControlKeyDown()) or button == "MiddleButton" then
        if OpenQuickMenu then OpenQuickMenu(self) end
    elseif button == "RightButton" then
        OBJ.demoMode = false
        if GlobalScalingObjectivesUIDB then GlobalScalingObjectivesUIDB.showArrow = false end
        self:Hide()
        PrintMsg("Direction Arrow hidden (re-enable via /gsobj arrow or Options).")
        if RefreshTrackerHUD then RefreshTrackerHUD() end
        if RefreshPanelUI then RefreshPanelUI() end
        if RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
    end
end)

bountyArrow:SetScript("OnEnter", function(self)
    GameTooltip:SetOwner(self, "ANCHOR_BOTTOM")
    GameTooltip:AddLine("|cff33ccffWanted Bounty Direction Arrow|r")
    if OBJ.bounty.active then
        local td = TIER_LABELS[OBJ.bounty.tier] or TIER_LABELS[1]
        GameTooltip:AddLine(string.format("%s[%s]|r %s (%d yd %s)", td.color, td.short, OBJ.bounty.name, OBJ.bounty.dist, OBJ.bounty.dir), 1, 1, 1)
        if OBJ.bounty.affixMask and OBJ.bounty.affixMask > 0 then
            GameTooltip:AddLine("Traits: " .. FormatBountyAffixes(OBJ.bounty.affixMask), 0.9, 0.9, 0.9)
        end
    elseif OBJ.freeBounty.active and GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.trackFreeBounties then
        local fb = OBJ.freeBounty
        local td = TIER_LABELS[fb.tier] or TIER_LABELS[1]
        GameTooltip:AddLine(string.format("|cff33ddcc[Nearby]|r %s[%s]|r %s (%d yd %s)", td.color, td.short, fb.name, fb.dist, fb.dir), 1, 1, 1)
        if fb.affixMask and fb.affixMask > 0 then
            GameTooltip:AddLine("Traits: " .. FormatBountyAffixes(fb.affixMask), 0.9, 0.9, 0.9)
        end
    elseif OBJ.demoMode then
        GameTooltip:AddLine("Preview Mode (spinning cold-to-hot gradient)", 1, 0.85, 0.2)
    end
    GameTooltip:AddLine(" ")
    if GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.lockArrow then
        GameTooltip:AddLine("|cff999999Position locked (unlock in Options)|r")
    else
        GameTooltip:AddLine("|cff00ff00Left-Drag:|r Move arrow anywhere")
    end
    GameTooltip:AddLine("|cff00ff00Shift + Left-Click:|r Open / Close Main Panel")
    GameTooltip:AddLine("|cff00ff00Shift + Right-Click:|r Show / Hide Tracker HUD")
    GameTooltip:AddLine("|cff00ff00Ctrl + Right / Middle:|r Quick Spawn Menu")
    GameTooltip:AddLine("|cff00ff00Right-Click:|r Hide arrow")
    GameTooltip:Show()
end)
bountyArrow:SetScript("OnLeave", function() GameTooltip:Hide() end)

do
    -- Subtle dark circular compass backdrop so the tinted arrow pops over any terrain
    UI.arrowBg = bountyArrow:CreateTexture(nil, "BACKGROUND")
    UI.arrowBg:SetSize(56, 56)
    UI.arrowBg:SetPoint("TOP", bountyArrow, "TOP", 0, -4)
    UI.arrowBg:SetTexture("Interface\\Minimap\\UI-Minimap-Background")
    UI.arrowBg:SetVertexColor(0.04, 0.06, 0.10, 0.58)

    UI.arrowGlow = bountyArrow:CreateTexture(nil, "BORDER")
    UI.arrowGlow:SetSize(74, 74)
    UI.arrowGlow:SetPoint("CENTER", UI.arrowBg, "CENTER", 0, 0)
    UI.arrowGlow:SetTexture("Interface\\Cooldown\\star4")
    UI.arrowGlow:SetBlendMode("ADD")
    UI.arrowGlow:SetAlpha(0.42)

    UI.arrowTex = bountyArrow:CreateTexture(nil, "OVERLAY")
    UI.arrowTex:SetSize(60, 60)
    UI.arrowTex:SetPoint("CENTER", UI.arrowBg, "CENTER", 0, 0)
    -- Load WoW 3.3.5a native 2D rotating arrow (.blp), desaturated so SetVertexColor gives pure cold->hot tint
    local okTex = UI.arrowTex:SetTexture("Interface\\Minimap\\ROTATING-MINIMAPARROW")
    if not okTex then
        okTex = UI.arrowTex:SetTexture("Interface\\Minimap\\MinimapArrow")
    end
    if not okTex then
        UI.arrowTex:SetTexture("Interface\\Minimap\\MiniMap-QuestArrow")
    end
    pcall(UI.arrowTex.SetDesaturated, UI.arrowTex, true)

    UI.arrowTitle = bountyArrow:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    UI.arrowTitle:SetPoint("TOP", UI.arrowBg, "BOTTOM", 0, -3)
    UI.arrowTitle:SetFont(STANDARD_TEXT_FONT, 12, "OUTLINE")
    UI.arrowTitle:SetWidth(200)
    UI.arrowTitle:SetJustifyH("CENTER")

    UI.arrowDist = bountyArrow:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.arrowDist:SetPoint("TOP", UI.arrowTitle, "BOTTOM", 0, -1)
    UI.arrowDist:SetFont(STANDARD_TEXT_FONT, 11, "OUTLINE")
    UI.arrowDist:SetWidth(200)
    UI.arrowDist:SetJustifyH("CENTER")

    UI.arrowAffix = bountyArrow:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.arrowAffix:SetPoint("TOP", UI.arrowDist, "BOTTOM", 0, -1)
    UI.arrowAffix:SetFont(STANDARD_TEXT_FONT, 10, "OUTLINE")
    UI.arrowAffix:SetWidth(210)
    UI.arrowAffix:SetJustifyH("CENTER")
end

local function GetActiveArrowTarget()
    if OBJ.bounty.active then
        return OBJ.bounty, false
    end
    local db = GlobalScalingObjectivesUIDB
    if OBJ.freeBounty.active and ((not db) or (db.trackFreeBounties ~= false)) then
        return OBJ.freeBounty, true
    end
    return nil, false
end

RefreshBountyArrow = function()
    local db = GlobalScalingObjectivesUIDB
    local enabled = (db and db.showArrow) or false
    local hideInCombat = (not db) or (db.hideArrowInCombat ~= false)
    local tgt, isFree = GetActiveArrowTarget()

    if not enabled and not OBJ.demoMode then
        bountyArrow:Hide()
        return
    end

    if not OBJ.cfg.enable and not OBJ.demoMode then
        bountyArrow:Hide()
        return
    end

    if tgt then
        if hideInCombat and (UnitAffectingCombat("player") or tgt.inCombat) then
            bountyArrow:Hide()
            return
        end

        local td = TIER_LABELS[tgt.tier] or TIER_LABELS[1]
        local r, g, bl = GetDistanceColor(tgt.dist)
        local hex = RgbToHex(r, g, bl)
        local prefixTag = isFree and ("|cff33ddcc[Nearby " .. td.short .. "]|r") or (td.color .. "[" .. td.short .. "]|r")
        local timerPart = ""
        if not isFree then
            local timerStr = FormatCountdown(tgt.remSec, tgt.combatGrace)
            if timerStr ~= "" then timerPart = "  |cff888888•|r  " .. timerStr end
        elseif tgt.hpPct and tgt.hpPct < 100 then
            timerPart = string.format("  |cff888888•|r  |cffffcc66%d%% HP|r", tgt.hpPct)
        end

        UI.arrowTitle:SetText(string.format("%s |cffffffff%s|r", prefixTag, tgt.name))
        UI.arrowDist:SetText(string.format("%s%d yd %s|r%s", hex, tgt.dist, tgt.dir, timerPart))
        if tgt.affixMask and tgt.affixMask > 0 then
            UI.arrowAffix:SetText(FormatBountyAffixes(tgt.affixMask))
        else
            UI.arrowAffix:SetText("")
        end

        UI.arrowTex:SetVertexColor(r, g, bl, 1.0)
        UI.arrowGlow:SetVertexColor(r, g, bl, 0.45)
        bountyArrow:Show()
    elseif OBJ.demoMode then
        if hideInCombat and UnitAffectingCombat("player") then
            bountyArrow:Hide()
            return
        end
        UI.arrowTitle:SetText("|cffff4444[T3]|r |cffffffffKhepri-Ra|r |cffffd700(Demo)|r")
        UI.arrowAffix:SetText("|cffff6622Flamebound|r, |cffffd700Thornguard|r")
        bountyArrow:Show()
    else
        bountyArrow:Hide()
    end
end

bountyArrow:SetScript("OnUpdate", function(self, elapsed)
    local tgt = GetActiveArrowTarget()
    local now = GetTime()

    if tgt then
        local hideInCombat = (not GlobalScalingObjectivesUIDB) or (GlobalScalingObjectivesUIDB.hideArrowInCombat ~= false)
        if hideInCombat and (UnitAffectingCombat("player") or tgt.inCombat) then
            self:Hide()
            return
        end

        local deg = tgt.bearingDeg
        if deg == nil then
            deg = COMPASS_TO_DEG[tgt.dir] or 0
        end
        local targetRad = math.rad(deg)
        local facing = (GetPlayerFacing and GetPlayerFacing()) or 0
        local relAngle = targetRad - facing
        SetTextureRotationCCW(UI.arrowTex, relAngle)

        local r, g, bl = GetDistanceColor(tgt.dist)
        if tgt.dist <= 15 then
            local pulse = 0.78 + 0.22 * math.sin(now * 7.5)
            UI.arrowTex:SetVertexColor(r, g, bl, pulse)
            UI.arrowGlow:SetVertexColor(r, g, bl, 0.30 + 0.40 * math.abs(math.sin(now * 7.5)))
        else
            UI.arrowTex:SetVertexColor(r, g, bl, 1.0)
            UI.arrowGlow:SetVertexColor(r, g, bl, 0.38)
        end
    elseif OBJ.demoMode then
        local cycle = (now * 0.45) % 1.0
        local demoDist = math.floor(190 - cycle * 182)
        local r, g, bl = GetDistanceColor(demoDist)
        local hex = RgbToHex(r, g, bl)
        SetTextureRotationCCW(UI.arrowTex, now * 1.4)
        UI.arrowTex:SetVertexColor(r, g, bl, 1.0)
        UI.arrowGlow:SetVertexColor(r, g, bl, 0.42)
        UI.arrowDist:SetText(string.format("%s%d yd NE|r  |cff888888•|r  |cffcccccc14:25|r", hex, demoDist))
    else
        self:Hide()
    end
end)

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

ShowCompletionToast = function(kind, title, gold, emblems, xp, streak, customQty, customName)
    if not GlobalScalingObjectivesUIDB or not GlobalScalingObjectivesUIDB.showToasts then return end
    UI.toastTitle:SetText("|cff33ccff" .. tostring(kind) .. " Complete!|r")
    local rew = {}
    if gold and gold > 0 then table.insert(rew, "|cffffd700+" .. tostring(gold) .. "g|r") end
    if emblems and emblems > 0 then table.insert(rew, "|cff66ccff+" .. tostring(emblems) .. " " .. GetCurrencyNameById(OBJ.cfg.emblemId) .. "|r") end
    if customQty and customQty > 0 then
        local cLbl = (customName and customName ~= "") and customName or ("Item #" .. tostring(OBJ.cfg.customItemId or 0))
        table.insert(rew, "|cffa335ee+" .. tostring(customQty) .. " " .. cLbl .. "|r")
    end
    if xp and xp > 0 then table.insert(rew, "|cffcc88ff+" .. tostring(xp) .. " XP|r") end
    if streak and streak > 0 then table.insert(rew, "|cff40ff80Streak x" .. tostring(streak) .. "|r") end
    UI.toastBody:SetText(tostring(title) .. "  (" .. table.concat(rew, " ") .. ")")

    compToast.hideAt = GetTime() + 6.0
    compToast:SetAlpha(1.0)
    compToast:Show()
    SafePlaySound("igQuestListComplete")
end

--------------------------------------------------------------------------------
-- 3. Main Control Panel (Active | Config | Affixes | Rewards | Stats | Options)
--------------------------------------------------------------------------------

local panel = CreateFrame("Frame", "GSO_MainPanel", UIParent)
panel:SetSize(476, 564)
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
    for i = 1, 7 do
        if tabContents[i] then
            if i == idx then tabContents[i]:Show() else tabContents[i]:Hide() end
        end
        if tabButtons[i] then
            if i == idx then tabButtons[i]:Disable() else tabButtons[i]:Enable() end
        end
    end
    if idx == 2 and not OBJ.presets.loaded and not OBJ.presets.loading and OBJ.synced then
        RequestPresetCatalog()
    end
    if RefreshPanelUI then RefreshPanelUI() end
end

do
    local tabNames = { "Active", "Presets", "Config", "Affixes", "Rewards", "Stats", "Options" }
    for i = 1, 7 do
        local tb = CreateFrame("Button", nil, panel, "UIPanelButtonTemplate")
        tb:SetSize(63, 22)
        tb:SetPoint("TOPLEFT", 9 + (i - 1) * 66, -36)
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

ToggleMainPanel = function()
    if panel:IsShown() then
        panel:Hide()
    else
        RefreshPanelUI()
        SelectTab(activeTab)
        panel:Show()
    end
end

ToggleTrackerHUD = function()
    if GlobalScalingObjectivesUIDB then
        GlobalScalingObjectivesUIDB.showHUD = not GlobalScalingObjectivesUIDB.showHUD
    end
    RefreshTrackerHUD()
    if panel:IsShown() then RefreshPanelUI() end
    if UI.blizzPanel and UI.blizzPanel:IsShown() and RefreshBlizzOptionsPanel then RefreshBlizzOptionsPanel() end
end

UI.hudPanelBtn:SetScript("OnClick", ToggleMainPanel)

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

    -- Direct .ini Preset Spawner by ID or Name
    local preLbl = tab1:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    preLbl:SetPoint("TOPLEFT", 4, -342)
    preLbl:SetText("Spawn Preset (ID/Name):")

    local function SubmitPresetSpawn()
        local raw = (UI.presetSpawnBox and UI.presetSpawnBox:GetText()) or ""
        raw = string.gsub(raw, "^%s*(.-)%s*$", "%1")
        if raw ~= "" then
            SendServerCmd(".gsobj bounty " .. raw)
        end
    end

    UI.presetSpawnBox = CreateFrame("EditBox", "GSO_PresetSpawnBox", tab1, "InputBoxTemplate")
    UI.presetSpawnBox:SetSize(166, 20)
    UI.presetSpawnBox:SetPoint("TOPLEFT", 148, -338)
    UI.presetSpawnBox:SetAutoFocus(false)
    UI.presetSpawnBox:SetMaxLetters(48)
    UI.presetSpawnBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
    UI.presetSpawnBox:SetScript("OnEnterPressed", function(self) self:ClearFocus(); SubmitPresetSpawn() end)

    local bSpawnPreset = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bSpawnPreset:SetSize(88, 21)
    bSpawnPreset:SetPoint("LEFT", UI.presetSpawnBox, "RIGHT", 6, 0)
    bSpawnPreset:SetText("|cff40ff80Spawn|r")
    bSpawnPreset:SetScript("OnClick", SubmitPresetSpawn)

    local bToggleArrow1 = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bToggleArrow1:SetSize(130, 22)
    bToggleArrow1:SetPoint("TOPLEFT", 4, -368)
    bToggleArrow1:SetText("Direction Arrow")
    bToggleArrow1:SetScript("OnClick", function()
        if GlobalScalingObjectivesUIDB then
            GlobalScalingObjectivesUIDB.showArrow = not GlobalScalingObjectivesUIDB.showArrow
        end
        RefreshBountyArrow()
        RefreshTrackerHUD()
        RefreshPanelUI()
    end)
    UI.actArrowBtn = bToggleArrow1

    local bChatStatus = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bChatStatus:SetSize(130, 22)
    bChatStatus:SetPoint("LEFT", bToggleArrow1, "RIGHT", 5, 0)
    bChatStatus:SetText("Print status")
    bChatStatus:SetScript("OnClick", function() SendServerCmd(".gsobj status") end)

    local bReloadCfg = CreateFrame("Button", nil, tab1, "UIPanelButtonTemplate")
    bReloadCfg:SetSize(130, 22)
    bReloadCfg:SetPoint("LEFT", bChatStatus, "RIGHT", 5, 0)
    bReloadCfg:SetText(".reload config")
    bReloadCfg:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end


--- TAB 2: Interactive .ini Preset Browser & Bestiary ---
do
    local tabP = tabContents[2]
    local ROWS_PER_PAGE = 11

    local pHdr = tabP:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    pHdr:SetPoint("TOPLEFT", 4, -2)
    pHdr:SetText("Bounty Preset Browser & Bestiary (1-Click Spawn)")

    local pSyncBtn = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
    pSyncBtn:SetSize(82, 19)
    pSyncBtn:SetPoint("TOPRIGHT", -4, 0)
    pSyncBtn:SetText("Sync List")
    pSyncBtn:SetScript("OnClick", function() RequestPresetCatalog(true) end)

    local pSumBox = CreateFrame("Frame", nil, tabP)
    pSumBox:SetPoint("TOPLEFT", 2, -22)
    pSumBox:SetPoint("TOPRIGHT", -2, -22)
    pSumBox:SetHeight(24)
    ApplyBackdrop(pSumBox, 0.72, 0.25, 0.70, 0.90)

    UI.presetSummaryLine = pSumBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.presetSummaryLine:SetPoint("LEFT", 8, 0)
    UI.presetSummaryLine:SetPoint("RIGHT", -8, 0)
    UI.presetSummaryLine:SetJustifyH("LEFT")
    UI.presetSummaryLine:SetText("Click 'Sync List' to load presets from server.")

    -- Search bar
    local sLbl = tabP:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    sLbl:SetPoint("TOPLEFT", 4, -55)
    sLbl:SetText("Search:")

    UI.presetSearchBox = CreateFrame("EditBox", "GSO_PresetSearchBox", tabP, "InputBoxTemplate")
    UI.presetSearchBox:SetSize(198, 20)
    UI.presetSearchBox:SetPoint("TOPLEFT", 58, -51)
    UI.presetSearchBox:SetAutoFocus(false)
    UI.presetSearchBox:SetMaxLetters(40)
    UI.presetSearchBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
    UI.presetSearchBox:SetScript("OnEnterPressed", function(self) self:ClearFocus() end)
    UI.presetSearchBox:SetScript("OnTextChanged", function(self)
        local txt = string.lower(string.gsub(self:GetText() or "", "^%s*(.-)%s*$", "%1"))
        if OBJ.presets.search ~= txt then
            OBJ.presets.search = txt
            OBJ.presets.offset = 0
            RefreshPresetBrowser()
        end
    end)

    local bClrSearch = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
    bClrSearch:SetSize(24, 20)
    bClrSearch:SetPoint("LEFT", UI.presetSearchBox, "RIGHT", 4, 0)
    bClrSearch:SetText("X")
    bClrSearch:SetScript("OnClick", function()
        UI.presetSearchBox:SetText("")
        UI.presetSearchBox:ClearFocus()
        OBJ.presets.search = ""
        OBJ.presets.offset = 0
        RefreshPresetBrowser()
    end)

    -- Tier filter buttons (All / T1 / T2 / T3) on same row right side
    UI.pTierBtns = {}
    local tDefs = {
        { v = 0, lbl = "All", w = 36 },
        { v = 1, lbl = "T1",  w = 34 },
        { v = 2, lbl = "T2",  w = 34 },
        { v = 3, lbl = "T3",  w = 34 },
    }
    local txOff = 294
    for _, td in ipairs(tDefs) do
        local b = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
        b:SetSize(td.w, 20)
        b:SetPoint("TOPLEFT", txOff, -51)
        b:SetText(td.lbl)
        b:SetScript("OnClick", function()
            OBJ.presets.tierFilter = td.v
            OBJ.presets.offset = 0
            RefreshPresetBrowser()
        end)
        UI.pTierBtns[td.v] = b
        txOff = txOff + td.w + 3
    end

    -- Filter Row 2: Type (All / Solo / Council / Army) + Bestiary Status (All / Unkilled / Defeated)
    UI.pKindBtns = {}
    local kDefs = {
        { v = "A", lbl = "All Types", w = 68 },
        { v = "S", lbl = "Solo",      w = 46 },
        { v = "C", lbl = "Council",   w = 58 },
        { v = "M", lbl = "Army",      w = 48 },
    }
    local kxOff = 4
    for _, kd in ipairs(kDefs) do
        local b = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
        b:SetSize(kd.w, 20)
        b:SetPoint("TOPLEFT", kxOff, -76)
        b:SetText(kd.lbl)
        b:SetScript("OnClick", function()
            OBJ.presets.kindFilter = kd.v
            OBJ.presets.offset = 0
            RefreshPresetBrowser()
        end)
        UI.pKindBtns[kd.v] = b
        kxOff = kxOff + kd.w + 3
    end

    UI.pStatBtns = {}
    local stDefs = {
        { v = 0, lbl = "All",      w = 40 },
        { v = 1, lbl = "Unkilled", w = 64 },
        { v = 2, lbl = "Defeated", w = 68 },
    }
    local sxOff = 264
    for _, sd in ipairs(stDefs) do
        local b = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
        b:SetSize(sd.w, 20)
        b:SetPoint("TOPLEFT", sxOff, -76)
        b:SetText(sd.lbl)
        b:SetScript("OnClick", function()
            OBJ.presets.statusFilter = sd.v
            OBJ.presets.offset = 0
            RefreshPresetBrowser()
        end)
        UI.pStatBtns[sd.v] = b
        sxOff = sxOff + sd.w + 3
    end

    -- Scrollable List Container
    local listFrame = CreateFrame("Frame", nil, tabP)
    listFrame:SetPoint("TOPLEFT", 2, -101)
    listFrame:SetPoint("TOPRIGHT", -2, -101)
    listFrame:SetHeight(296)
    listFrame:EnableMouseWheel(true)
    ApplyBackdrop(listFrame, 0.78, 0.20, 0.55, 0.80)

    listFrame:SetScript("OnMouseWheel", function(self, delta)
        local maxOff = math.max(0, #OBJ.presets.filtered - ROWS_PER_PAGE)
        local nxt = OBJ.presets.offset - delta * 3
        if nxt < 0 then nxt = 0 end
        if nxt > maxOff then nxt = maxOff end
        if nxt ~= OBJ.presets.offset then
            OBJ.presets.offset = nxt
            RefreshPresetBrowser()
        end
    end)

    UI.presetRows = {}
    for i = 1, ROWS_PER_PAGE do
        local row = CreateFrame("Frame", nil, listFrame)
        row:SetPoint("TOPLEFT", 6, -6 - (i - 1) * 26)
        row:SetPoint("TOPRIGHT", -6, -6 - (i - 1) * 26)
        row:SetHeight(24)
        row:EnableMouse(true)

        local bg = row:CreateTexture(nil, "BACKGROUND")
        bg:SetAllPoints()
        if (i % 2) == 0 then
            bg:SetTexture(0.10, 0.14, 0.20, 0.38)
        else
            bg:SetTexture(0.06, 0.09, 0.14, 0.25)
        end

        local hl = row:CreateTexture(nil, "HIGHLIGHT")
        hl:SetAllPoints()
        hl:SetTexture(0.20, 0.55, 0.85, 0.22)

        local lbl = row:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        lbl:SetPoint("LEFT", 4, 0)
        lbl:SetWidth(292)
        lbl:SetJustifyH("LEFT")

        local badge = row:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        badge:SetPoint("LEFT", lbl, "RIGHT", 4, 0)
        badge:SetWidth(58)
        badge:SetJustifyH("RIGHT")

        local spBtn = CreateFrame("Button", nil, row, "UIPanelButtonTemplate")
        spBtn:SetSize(64, 20)
        spBtn:SetPoint("RIGHT", -2, 0)
        spBtn:SetText("Spawn")
        spBtn:SetScript("OnClick", function()
            if row._item and row._item.id then
                SendServerCmd(".gsobj bounty " .. row._item.id)
            end
        end)

        row:SetScript("OnEnter", function(self)
            local it = self._item
            if not it then return end
            local td = TIER_LABELS[it.tier] or TIER_LABELS[1]
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:AddLine(string.format("%s[%s %s]|r |cffffffff%s|r", td.color, td.short, td.name, it.name))
            GameTooltip:AddLine("Preset ID: |cff66eeff" .. it.id .. "|r", 0.85, 0.85, 0.85)
            local kindDesc = "Solo Encounter"
            if it.kind == "C" then
                kindDesc = string.format("Multi-Boss Council (%d bosses)", it.count or 2)
            elseif it.kind == "A" then
                kindDesc = string.format("Army Battle (%d escorts)", it.count or 10)
            elseif (it.count or 0) > 0 then
                kindDesc = string.format("Solo Boss + %d escort(s)", it.count)
            end
            GameTooltip:AddLine("Type: " .. kindDesc, 0.9, 0.9, 0.9)
            local rec = GetPresetBestiaryRecord(it.id, it.name)
            if rec and (rec.kills or 0) > 0 then
                GameTooltip:AddLine(string.format("Bestiary: |cff40ff80Defeated %d time(s)|r (Last: %s)", rec.kills, rec.last or "?"))
            else
                GameTooltip:AddLine("Bestiary: |cffffaa33Not yet defeated|r")
            end
            GameTooltip:AddLine("Click Spawn to summon this encounter nearby.", 0.6, 0.9, 0.6)
            GameTooltip:Show()
        end)
        row:SetScript("OnLeave", function() GameTooltip:Hide() end)

        row.lbl = lbl
        row.badge = badge
        row.spBtn = spBtn
        UI.presetRows[i] = row
    end

    -- Footer navigation + quick actions
    local bPrev = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
    bPrev:SetSize(64, 22)
    bPrev:SetPoint("TOPLEFT", 4, -404)
    bPrev:SetText("< Prev")
    bPrev:SetScript("OnClick", function()
        OBJ.presets.offset = math.max(0, OBJ.presets.offset - ROWS_PER_PAGE)
        RefreshPresetBrowser()
    end)

    UI.presetPageLbl = tabP:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.presetPageLbl:SetPoint("LEFT", bPrev, "RIGHT", 8, 0)
    UI.presetPageLbl:SetWidth(148)
    UI.presetPageLbl:SetJustifyH("CENTER")

    local bNext = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
    bNext:SetSize(64, 22)
    bNext:SetPoint("LEFT", UI.presetPageLbl, "RIGHT", 8, 0)
    bNext:SetText("Next >")
    bNext:SetScript("OnClick", function()
        local maxOff = math.max(0, #OBJ.presets.filtered - ROWS_PER_PAGE)
        OBJ.presets.offset = math.min(maxOff, OBJ.presets.offset + ROWS_PER_PAGE)
        RefreshPresetBrowser()
    end)

    local bClearAct = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
    bClearAct:SetSize(84, 22)
    bClearAct:SetPoint("TOPRIGHT", -4, -404)
    bClearAct:SetText("Clear Boss")
    bClearAct:SetScript("OnClick", function() SendServerCmd(".gsobj bounty clear") end)

    local bRndMatch = CreateFrame("Button", nil, tabP, "UIPanelButtonTemplate")
    bRndMatch:SetSize(84, 22)
    bRndMatch:SetPoint("RIGHT", bClearAct, "LEFT", -4, 0)
    bRndMatch:SetText("Rnd Match")
    bRndMatch:SetScript("OnClick", function()
        local f = OBJ.presets.filtered
        if #f > 0 then
            local pick = f[math.random(1, #f)]
            SendServerCmd(".gsobj bounty " .. pick.id)
        else
            SendServerCmd(".gsobj bounty spawn")
        end
    end)

    RequestPresetCatalog = function(force)
        if OBJ.presets.loading and not force then return end
        OBJ.presets.loading = true
        OBJ.presets.list = {}
        OBJ.presets.filtered = {}
        OBJ.presets.offset = 0
        if UI.presetSummaryLine then
            UI.presetSummaryLine:SetText("|cffffaa00Syncing preset catalog from server...|r")
        end
        SendServerCmd(".gsobj bounty presets")
    end

    RefreshPresetBrowser = function()
        local pr = OBJ.presets
        local totalLoaded = #pr.list
        local uniqueDef, totalKills = GetBestiaryTotals()
        local totalCatalog = math.max(totalLoaded, (OBJ.cfg.pT1Count or 0) + (OBJ.cfg.pT2Count or 0) + (OBJ.cfg.pT3Count or 0))
        local pct = (totalCatalog > 0) and (uniqueDef * 100.0 / totalCatalog) or 0

        if UI.presetSummaryLine then
            if pr.loading then
                UI.presetSummaryLine:SetText(string.format("|cffffaa00Loading presets... (%d / %d)|r", totalLoaded, pr.expectedCnt or 0))
            elseif totalLoaded == 0 then
                UI.presetSummaryLine:SetText("|cffaaaaaaNo presets synced yet — click 'Sync List' to load all " .. tostring(totalCatalog) .. " presets.|r")
            else
                UI.presetSummaryLine:SetText(string.format("Catalog: |cff66eeff%d|r  |  Bestiary: |cff40ff80%d/%d|r (%.1f%%)  |  Kills: |cffffd700%d|r",
                    totalLoaded, uniqueDef, totalCatalog, pct, totalKills))
            end
        end

        -- Highlight active filter buttons
        for v, btn in pairs(UI.pTierBtns) do
            if pr.tierFilter == v then btn:Disable() else btn:Enable() end
        end
        for v, btn in pairs(UI.pKindBtns) do
            if pr.kindFilter == v then btn:Disable() else btn:Enable() end
        end
        for v, btn in pairs(UI.pStatBtns) do
            if pr.statusFilter == v then btn:Disable() else btn:Enable() end
        end

        -- Rebuild filtered list
        local filtered = {}
        local q = pr.search or ""
        for _, it in ipairs(pr.list) do
            local ok = true
            if pr.tierFilter > 0 and it.tier ~= pr.tierFilter then ok = false end
            if ok and pr.kindFilter == "S" and it.kind ~= "S" then ok = false end
            if ok and pr.kindFilter == "C" and it.kind ~= "C" then ok = false end
            if ok and pr.kindFilter == "M" and it.kind ~= "A" then ok = false end
            if ok and pr.statusFilter > 0 then
                local rec = GetPresetBestiaryRecord(it.id, it.name)
                local defeated = (rec ~= nil) and ((rec.kills or 0) > 0)
                if pr.statusFilter == 1 and defeated then ok = false end
                if pr.statusFilter == 2 and not defeated then ok = false end
            end
            if ok and q ~= "" then
                if not string.find(it.searchKey, q, 1, true) then ok = false end
            end
            if ok then
                table.insert(filtered, it)
            end
        end
        pr.filtered = filtered

        local maxOff = math.max(0, #filtered - ROWS_PER_PAGE)
        if pr.offset > maxOff then pr.offset = maxOff end
        if pr.offset < 0 then pr.offset = 0 end

        for i = 1, ROWS_PER_PAGE do
            local row = UI.presetRows[i]
            local it = filtered[pr.offset + i]
            if it then
                row._item = it
                local td = TIER_LABELS[it.tier] or TIER_LABELS[1]
                local kindTag = ""
                if it.kind == "C" then
                    kindTag = string.format(" |cffffd700[C:%d]|r", it.count or 2)
                elseif it.kind == "A" then
                    kindTag = string.format(" |cffff7744[Army:%d]|r", it.count or 10)
                end
                local shortName = it.name
                if string.len(shortName) > 27 then
                    shortName = string.sub(shortName, 1, 25) .. ".."
                end
                row.lbl:SetText(string.format("%s[%s]|r %s%s", td.color, td.short, shortName, kindTag))

                local rec = GetPresetBestiaryRecord(it.id, it.name)
                if rec and (rec.kills or 0) > 0 then
                    row.badge:SetText("|cff40ff80x" .. tostring(rec.kills) .. "|r")
                else
                    row.badge:SetText("|cff666666New|r")
                end
                row:Show()
            else
                row._item = nil
                row:Hide()
            end
        end

        if UI.presetPageLbl then
            if #filtered == 0 then
                UI.presetPageLbl:SetText("|cff8888880 matches|r")
            else
                local sIdx = pr.offset + 1
                local eIdx = math.min(#filtered, pr.offset + ROWS_PER_PAGE)
                UI.presetPageLbl:SetText(string.format("%d–%d / %d", sIdx, eIdx, #filtered))
            end
        end
    end
end

--- TAB 3, TAB 4 & TAB 5: Live RAM Config, Affixes & Rewards ---
do
    local tab2 = tabContents[3]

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
        { uiKey = "cInCities",    label = "In Cities",   cmd = "incities", tip = "Allow spawning Bounties inside Capitals, Cities, Towns & Sanctuaries (OFF = protected)." },
        { uiKey = "cInDungeons",  label = "In Dungeons", cmd = "indungeons", tip = "Allow spawning neutral Intruder Bounties inside 5-man Dungeons." },
        { uiKey = "cInRaids",     label = "In Raids",    cmd = "inraids", tip = "Allow spawning neutral Intruder Bounties inside Raids." },
        { uiKey = "cDungeon",     label = "Dun Obj",     cmd = "dungeon" },
        { uiKey = "cRaid",        label = "Raid Obj",    cmd = "raid" },
        { uiKey = "cDaily",       label = "Dailies",     cmd = "daily" },
        { uiKey = "cXP",          label = "QuestXP",     cmd = "xp" },
        { uiKey = "cStreak",      label = "Streak",      cmd = "streak" },
        { uiKey = "cAutoGen",     label = "AutoGen",     cmd = "autogen", tip = "Automatically generate Zone/Instance Objectives when entering a new zone or dungeon." },
        { uiKey = "cChat",        label = "Chat Msg",    cmd = "chat", tip = "Show server chat announcements for spawns and completions." },
    }

    for idx, def in ipairs(togDefs) do
        local col = (idx - 1) % 3
        local row = math.floor((idx - 1) / 3)
        local b = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
        b:SetSize(144, 21)
        b:SetPoint("TOPLEFT", 4 + col * 148, -20 - row * 24)
        b:SetScript("OnClick", function() SendServerCmd(".gsobj set " .. def.cmd) end)
        if def.tip then
            b:SetScript("OnEnter", function(self)
                GameTooltip:SetOwner(self, "ANCHOR_TOP")
                GameTooltip:AddLine(def.label, 1, 0.85, 0.2)
                GameTooltip:AddLine(def.tip, 1, 1, 1, true)
                GameTooltip:Show()
            end)
            b:SetScript("OnLeave", function() GameTooltip:Hide() end)
        end
        UI[def.uiKey] = b
    end

    local gHdr = tab2:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    gHdr:SetPoint("TOPLEFT", 4, -170)
    gHdr:SetText("Spawn Weights, Timers (sec) & Goals (Dungeon vs Raid)")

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

    AddPair(tab2, -192, "T1 Weight:",    "t1Weight",        "t1weight",         0, 1000,  "T1 Dur (s):",  "t1Dur",           "t1dur",           0, 7200)
    AddPair(tab2, -216, "T2 Weight:",    "t2Weight",        "t2weight",         0, 1000,  "T2 Dur (s):",  "t2Dur",           "t2dur",           0, 7200)
    AddPair(tab2, -240, "T3 Weight:",    "t3Weight",        "t3weight",         0, 1000,  "T3 Dur (s):",  "t3Dur",           "t3dur",           0, 7200)
    AddPair(tab2, -264, "AutoSpn (s):",  "autoSpawnSec",    "autospawnsec",     0, 86400, "AutoSpn %:",   "autoSpawnChance", "autospawnchance", 1, 100)
    AddPair(tab2, -288, "B.Affix Cnt:",  "bountyAffixCnt",  "bountyaffixcount", 0, 2,     "Zone Kills:",  "zoneKills",       "zonekills",       1, 100)
    AddPair(tab2, -312, "Dun Trash:",    "dunTrash",        "duntrash",         0, 150,   "Dun Bosses:",  "dunBoss",         "dunboss",         1, 20)
    AddPair(tab2, -336, "Raid Trash:",   "raidTrash",       "raidtrash",        0, 200,   "Raid Bosses:", "raidBoss",        "raidboss",        1, 20)
    AddPair(tab2, -360, "Zone Elites:",  "zoneElites",      "zoneelites",       1, 50,    "Daily Count:", "dailyCount",      "dailycount",      1, 3)

    local foot = tab2:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    foot:SetPoint("TOPLEFT", 4, -396)
    foot:SetWidth(316)
    foot:SetJustifyH("LEFT")
    foot:SetText("RAM-only tuning. Raid Trash 0 = bosses only. AutoSpn 0 = manual. Dur 0 = unlimited.")

    local bRest = CreateFrame("Button", nil, tab2, "UIPanelButtonTemplate")
    bRest:SetSize(124, 22)
    bRest:SetPoint("TOPRIGHT", -4, -396)
    bRest:SetText("Restore .conf")
    bRest:SetScript("OnClick", function() SendServerCmd(".reload config") end)

    --- TAB 3: Affixes Quick Pool Selector & Live Tester ---
    local tabAfx = tabContents[4]

    local afxHdr = tabAfx:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    afxHdr:SetPoint("TOPLEFT", 4, -2)
    afxHdr:SetText("Bounty Affixes — Quick Pool Selector & Live Tester (8 Traits)")

    local afxBox = CreateFrame("Frame", nil, tabAfx)
    afxBox:SetPoint("TOPLEFT", 2, -20)
    afxBox:SetPoint("TOPRIGHT", -2, -20)
    afxBox:SetHeight(40)
    ApplyBackdrop(afxBox, 0.72, 0.25, 0.65, 0.90)

    UI.afxStatusLine = afxBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.afxStatusLine:SetPoint("TOPLEFT", 8, -6)
    UI.afxStatusLine:SetPoint("TOPRIGHT", -8, -6)
    UI.afxStatusLine:SetJustifyH("LEFT")

    UI.afxPoolLine = afxBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.afxPoolLine:SetPoint("TOPLEFT", 8, -22)
    UI.afxPoolLine:SetPoint("TOPRIGHT", -8, -22)
    UI.afxPoolLine:SetJustifyH("LEFT")

    -- Row 1: Master Controls
    UI.afxMasterBtn = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    UI.afxMasterBtn:SetSize(108, 22)
    UI.afxMasterBtn:SetPoint("TOPLEFT", 4, -66)
    UI.afxMasterBtn:SetScript("OnClick", function() SendServerCmd(".gsobj set bountyaffix") end)

    local bAfxAll = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    bAfxAll:SetSize(68, 22)
    bAfxAll:SetPoint("LEFT", UI.afxMasterBtn, "RIGHT", 4, 0)
    bAfxAll:SetText("|cff40ff80All (8)|r")
    bAfxAll:SetScript("OnClick", function() ApplyAffixPoolMask(255) end)

    local bAfxNone = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    bAfxNone:SetSize(58, 22)
    bAfxNone:SetPoint("LEFT", bAfxAll, "RIGHT", 4, 0)
    bAfxNone:SetText("|cffff6666None|r")
    bAfxNone:SetScript("OnClick", function() ApplyAffixPoolMask(0) end)

    UI.afxCountBtn = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    UI.afxCountBtn:SetSize(82, 22)
    UI.afxCountBtn:SetPoint("LEFT", bAfxNone, "RIGHT", 4, 0)
    UI.afxCountBtn:SetScript("OnClick", function()
        local nxt = ((OBJ.cfg.bountyAffixCnt or 1) + 1) % 3
        OBJ.cfg.bountyAffixCnt = nxt
        SendServerCmd(".gsobj set bountyaffixcount " .. tostring(nxt))
        if RefreshPanelUI then RefreshPanelUI() end
    end)

    local bAfxClear = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    bAfxClear:SetSize(86, 22)
    bAfxClear:SetPoint("LEFT", UI.afxCountBtn, "RIGHT", 4, 0)
    bAfxClear:SetText("Clear Boss")
    bAfxClear:SetScript("OnClick", function() SendServerCmd(".gsobj bounty clear") end)

    -- Row 2: Full Instant Test Spawn Bar (T1 / T2 / T3 / Random)
    local bAfxSpT1 = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    bAfxSpT1:SetSize(101, 22)
    bAfxSpT1:SetPoint("TOPLEFT", 4, -92)
    bAfxSpT1:SetText("|cff66eeffSpawn T1|r")
    bAfxSpT1:SetScript("OnClick", function() SendServerCmd(".gsobj bounty 1") end)

    local bAfxSpT2 = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    bAfxSpT2:SetSize(101, 22)
    bAfxSpT2:SetPoint("LEFT", bAfxSpT1, "RIGHT", 4, 0)
    bAfxSpT2:SetText("|cffffaa33Spawn T2|r")
    bAfxSpT2:SetScript("OnClick", function() SendServerCmd(".gsobj bounty 2") end)

    local bAfxSpT3 = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    bAfxSpT3:SetSize(101, 22)
    bAfxSpT3:SetPoint("LEFT", bAfxSpT2, "RIGHT", 4, 0)
    bAfxSpT3:SetText("|cffff5555Spawn T3|r")
    bAfxSpT3:SetScript("OnClick", function() SendServerCmd(".gsobj bounty 3") end)

    local bAfxSpRnd = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    bAfxSpRnd:SetSize(101, 22)
    bAfxSpRnd:SetPoint("LEFT", bAfxSpT3, "RIGHT", 4, 0)
    bAfxSpRnd:SetText("Spawn Rnd")
    bAfxSpRnd:SetScript("OnClick", function() SendServerCmd(".gsobj bounty spawn") end)

    -- 8 Affix buttons (2 columns x 4 rows: Toggle button + Solo test button + Hover Tooltips)
    local afxGridHdr = tabAfx:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    afxGridHdr:SetPoint("TOPLEFT", 4, -121)
    afxGridHdr:SetText("Hover trait for mechanics  |  Click to Toggle  |  'Solo' forces ONLY that affix")

    UI.afxToggleBtns = {}
    for idx, def in ipairs(BOUNTY_AFFIXES) do
        local col = (idx - 1) % 2
        local row = math.floor((idx - 1) / 2)
        local xOff = 4 + col * 210
        local yOff = -137 - row * 25

        local togBtn = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
        togBtn:SetSize(150, 22)
        togBtn:SetPoint("TOPLEFT", xOff, yOff)
        togBtn:SetScript("OnClick", function()
            local cur = OBJ.cfg.affixPoolMask or 255
            local nextMask = HasBit(cur, def.bit) and (cur - def.bit) or (cur + def.bit)
            ApplyAffixPoolMask(nextMask)
        end)
        togBtn:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:AddLine(def.color .. def.name .. "|r")
            GameTooltip:AddLine(def.desc or "", 1, 1, 1, true)
            GameTooltip:AddLine("Click to toggle in active pool.", 0.6, 0.9, 0.6)
            GameTooltip:Show()
        end)
        togBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)
        UI.afxToggleBtns[def.bit] = togBtn

        local soloBtn = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
        soloBtn:SetSize(52, 22)
        soloBtn:SetPoint("LEFT", togBtn, "RIGHT", 4, 0)
        soloBtn:SetText("Solo")
        soloBtn:SetScript("OnClick", function()
            ApplyAffixPoolMask(def.bit)
            PrintMsg("Affix pool forced SOLO: " .. def.color .. def.name .. "|r (click Spawn T1/T2/T3 to test)")
        end)
        soloBtn:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:AddLine("Force ONLY " .. def.color .. def.name .. "|r")
            GameTooltip:AddLine("Overrides even thematic .ini presets so you can test this affix immediately.", 0.9, 0.9, 0.9, true)
            GameTooltip:Show()
        end)
        soloBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)
    end

    -- Quick Archetype Presets row
    local afxPreHdr = tabAfx:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    afxPreHdr:SetPoint("TOPLEFT", 4, -242)
    afxPreHdr:SetText("Quick Archetype Pools")

    local afxPresets = {
        { lbl = "Anti-Melee",  mask = 4 + 2 + 32,       desc = "Thornguard + Frostborn + Venomous" },
        { lbl = "Anti-Caster", mask = 16 + 64 + 2,      desc = "Shadowveil + Arcanebound + Frostborn" },
        { lbl = "Elements",    mask = 1 + 2 + 8 + 128,  desc = "Flame + Frost + Storm + Tide" },
        { lbl = "New 4 Only",  mask = 8 + 32 + 64 + 128, desc = "Stormcaller + Venomous + Arcanebound + Tidecaller" },
    }
    for i, ap in ipairs(afxPresets) do
        local pb = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
        pb:SetSize(101, 21)
        pb:SetPoint("TOPLEFT", 4 + (i - 1) * 105, -258)
        pb:SetText(ap.lbl)
        pb:SetScript("OnClick", function()
            ApplyAffixPoolMask(ap.mask)
            PrintMsg("Affix preset applied: " .. ap.desc)
        end)
        pb:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_TOP")
            GameTooltip:AddLine(ap.lbl, 1, 0.85, 0.2)
            GameTooltip:AddLine(ap.desc, 1, 1, 1, true)
            GameTooltip:Show()
        end)
        pb:SetScript("OnLeave", function() GameTooltip:Hide() end)
    end

    -- Live RAM Quick-Tuning for key affix parameters
    local afxTuneHdr = tabAfx:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    afxTuneHdr:SetPoint("TOPLEFT", 4, -288)
    afxTuneHdr:SetText("Live Affix Tuning (RAM-Only — full keys via .gsobj set)")

    local function AddFloatPair(parent, yOff, l1, k1, cmd1, min1, max1, isF1, l2, k2, cmd2, min2, max2, isF2)
        local fs1 = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs1:SetPoint("TOPLEFT", 4, yOff)
        fs1:SetText(l1)

        local function Sub1()
            local v = isF1 and ParseInputFloat(UI.cfgBoxes[k1], min1, max1) or ParseInputNumber(UI.cfgBoxes[k1], min1, max1)
            if v ~= nil then
                OBJ.cfg[k1] = v
                SendServerCmd(".gsobj set " .. cmd1 .. " " .. tostring(v))
            end
        end
        local eb1 = CreateNumericBox(parent, "GSO_Cfg_" .. k1, 54, 6, Sub1)
        eb1:SetPoint("TOPLEFT", 106, yOff + 4)
        UI.cfgBoxes[k1] = eb1

        local b1 = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate")
        b1:SetSize(38, 18)
        b1:SetPoint("LEFT", eb1, "RIGHT", 4, 0)
        b1:SetText("Set")
        b1:SetScript("OnClick", Sub1)

        if l2 then
            local fs2 = parent:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
            fs2:SetPoint("TOPLEFT", 218, yOff)
            fs2:SetText(l2)

            local function Sub2()
                local v = isF2 and ParseInputFloat(UI.cfgBoxes[k2], min2, max2) or ParseInputNumber(UI.cfgBoxes[k2], min2, max2)
                if v ~= nil then
                    OBJ.cfg[k2] = v
                    SendServerCmd(".gsobj set " .. cmd2 .. " " .. tostring(v))
                end
            end
            local eb2 = CreateNumericBox(parent, "GSO_Cfg_" .. k2, 54, 6, Sub2)
            eb2:SetPoint("TOPLEFT", 322, yOff + 4)
            UI.cfgBoxes[k2] = eb2

            local b2 = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate")
            b2:SetSize(38, 18)
            b2:SetPoint("LEFT", eb2, "RIGHT", 4, 0)
            b2:SetText("Set")
            b2:SetScript("OnClick", Sub2)
        end
    end

    AddFloatPair(tabAfx, -310, "Thorn Refl%:", "afxThornRefl",  "thornrefl",  0, 100, false, "Shadw Refl%:", "afxShadowRefl", "shadowrefl", 0, 100, false)
    AddFloatPair(tabAfx, -336, "Storm KB yd:", "afxStormKb",    "stormkb",    0, 50,  true,  "Frost Slow%:", "afxFrostSlow",  "frostslow",  0, 90,  false)
    AddFloatPair(tabAfx, -362, "Arcane Mna%:", "afxArcaneMana",    "arcanemana",    0, 500,    false, "Tide Heal%:",  "afxTideHeal",     "tideheal",     0.1, 25,     true)
    AddFloatPair(tabAfx, -388, "Dispel Re(ms):", "afxDispelReapply", "dispelreapply", 0, 120000, false, "Storm Re(ms):", "afxStormReapply", "stormreapply", 0,   120000, false)

    local afxFoot = tabAfx:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    afxFoot:SetPoint("TOPLEFT", 4, -422)
    afxFoot:SetWidth(316)
    afxFoot:SetJustifyH("LEFT")
    afxFoot:SetText("Set Storm KB to 0 to disable knockback, or Dispel/Storm Re(ms) to 0 to prevent buff reapplication.")

    local bRestAfx = CreateFrame("Button", nil, tabAfx, "UIPanelButtonTemplate")
    bRestAfx:SetSize(120, 22)
    bRestAfx:SetPoint("TOPRIGHT", -4, -422)
    bRestAfx:SetText("Restore .conf")
    bRestAfx:SetScript("OnClick", function() SendServerCmd(".reload config") end)

    --- TAB 5: Rewards, Currency Presets, Custom Item & Multipliers ---
    local tab3 = tabContents[5]

    local rHdr = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    rHdr:SetPoint("TOPLEFT", 4, -2)
    rHdr:SetText("Currency Preset (WotLK Emblems & TBC Badge)")

    UI.rewActiveCurr = tab3:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.rewActiveCurr:SetPoint("TOPRIGHT", -4, -3)
    UI.rewActiveCurr:SetJustifyH("RIGHT")

    -- 7 Currency Preset Buttons (Row 1: 4 WotLK Emblems | Row 2: Frost, TBC Badge of Justice, None)
    UI.currPresetBtns = {}
    local row1Specs = {
        { idx = 1, x = 4,   w = 108 },
        { idx = 2, x = 116, w = 108 },
        { idx = 3, x = 228, w = 108 },
        { idx = 4, x = 340, w = 108 },
    }
    local row2Specs = {
        { idx = 5, x = 4,   w = 144 },
        { idx = 6, x = 152, w = 148 },
        { idx = 7, x = 304, w = 144 },
    }

    local function BuildCurrencyBtn(spec, yPos)
        local cp = CURRENCY_PRESETS[spec.idx]
        local pb = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        pb:SetSize(spec.w, 20)
        pb:SetPoint("TOPLEFT", spec.x, yPos)
        pb:SetText(cp.short)
        pb:SetScript("OnClick", function()
            OBJ.cfg.emblemId = cp.id
            SendServerCmd(".gsobj set emblemid " .. tostring(cp.id))
            if RefreshPanelUI then RefreshPanelUI() end
        end)
        pb:SetScript("OnEnter", function(self)
            GameTooltip:SetOwner(self, "ANCHOR_TOP")
            GameTooltip:AddLine(cp.full .. " |cff888888(ID: " .. tostring(cp.id) .. ")|r", 1, 0.85, 0.2)
            GameTooltip:AddLine("Requirement: " .. cp.req, 0.85, 0.85, 0.85)
            GameTooltip:AddLine("Click to set as active objective currency.", 0.6, 0.9, 0.6)
            GameTooltip:Show()
        end)
        pb:SetScript("OnLeave", function() GameTooltip:Hide() end)
        UI.currPresetBtns[cp.id] = pb
    end

    for _, sp in ipairs(row1Specs) do BuildCurrencyBtn(sp, -20) end
    for _, sp in ipairs(row2Specs) do BuildCurrencyBtn(sp, -43) end

    -- Custom Bonus / Replacement Item Section (Replaces old Emblem ID box)
    local itemBox = CreateFrame("Frame", nil, tab3)
    itemBox:SetPoint("TOPLEFT", 2, -68)
    itemBox:SetPoint("TOPRIGHT", -2, -68)
    itemBox:SetHeight(74)
    ApplyBackdrop(itemBox, 0.72, 0.45, 0.35, 0.85)

    local ciHdr = itemBox:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    ciHdr:SetPoint("TOPLEFT", 8, -6)
    ciHdr:SetText("Custom Item Reward (Extra or Replacement)")

    UI.rewCustomItemPreview = itemBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    UI.rewCustomItemPreview:SetPoint("TOPRIGHT", -8, -6)
    UI.rewCustomItemPreview:SetWidth(205)
    UI.rewCustomItemPreview:SetJustifyH("RIGHT")

    -- Custom Item Row 1: Item ID | Quantity | Chance %
    local function AddItemField(xLbl, lblTxt, xBox, boxW, cfgKey, cmdName, minV, maxV, tipTitle, tipDesc)
        local fs = itemBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", xLbl, -25)
        fs:SetText(lblTxt)

        local function Sub()
            local v = ParseInputNumber(UI.cfgBoxes[cfgKey], minV, maxV)
            if v ~= nil then
                OBJ.cfg[cfgKey] = v
                SendServerCmd(".gsobj set " .. cmdName .. " " .. tostring(v))
                if RefreshPanelUI then RefreshPanelUI() end
            end
        end
        local eb = CreateNumericBox(itemBox, "GSO_Cfg_" .. cfgKey, boxW, 6, Sub)
        eb:SetPoint("TOPLEFT", xBox, -21)
        UI.cfgBoxes[cfgKey] = eb

        local btn = CreateFrame("Button", nil, itemBox, "UIPanelButtonTemplate")
        btn:SetSize(34, 18)
        btn:SetPoint("LEFT", eb, "RIGHT", 3, 0)
        btn:SetText("Set")
        btn:SetScript("OnClick", Sub)

        if tipTitle then
            eb:SetScript("OnEnter", function(self)
                GameTooltip:SetOwner(self, "ANCHOR_TOP")
                GameTooltip:AddLine(tipTitle, 1, 0.85, 0.2)
                GameTooltip:AddLine(tipDesc, 1, 1, 1, true)
                GameTooltip:Show()
            end)
            eb:SetScript("OnLeave", function() GameTooltip:Hide() end)
        end
    end

    AddItemField(8,   "Item ID:",  56,  54, "customItemId",     "itemid",     0, 999999,
        "Custom Reward Item ID", "Any valid WoW 3.3.5a Item ID (0 = disabled). Can be given IN ADDITION to or INSTEAD OF the selected Emblem/Badge.")
    AddItemField(158, "Qty:",      186, 36, "customItemCount",  "itemcount",  0, 100,
        "Custom Item Quantity", "Set 1-100 for a fixed quantity, or set 0 to match each objective's Emblems / Badges amount.")
    AddItemField(270, "Chance %:", 332, 36, "customItemChance", "itemchance", 1, 100,
        "Custom Item Drop Chance (%)", "Percentage chance (1-100%) to grant this custom item when a matching objective completes.")

    -- Custom Item Row 2: Mode (+Add vs Replace) | Applies To Scope | Clear
    UI.rewItemModeBtn = CreateFrame("Button", nil, itemBox, "UIPanelButtonTemplate")
    UI.rewItemModeBtn:SetSize(166, 20)
    UI.rewItemModeBtn:SetPoint("TOPLEFT", 8, -47)
    UI.rewItemModeBtn:SetScript("OnClick", function()
        OBJ.cfg.customItemMode = (OBJ.cfg.customItemMode == 0) and 1 or 0
        SendServerCmd(".gsobj set itemmode " .. tostring(OBJ.cfg.customItemMode))
        if RefreshPanelUI then RefreshPanelUI() end
    end)
    UI.rewItemModeBtn:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_TOP")
        GameTooltip:AddLine("Custom Item Mode", 1, 0.85, 0.2)
        GameTooltip:AddLine("|cff40ff80+ Add to Emblem:|r Grants BOTH the selected Emblem/Badge AND this Custom Item.", 1, 1, 1, true)
        GameTooltip:AddLine("|cffffaa33Replace Emblem:|r Grants ONLY this Custom Item instead of Emblems on matching objectives.", 1, 1, 1, true)
        GameTooltip:Show()
    end)
    UI.rewItemModeBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

    UI.rewItemScopeBtn = CreateFrame("Button", nil, itemBox, "UIPanelButtonTemplate")
    UI.rewItemScopeBtn:SetSize(184, 20)
    UI.rewItemScopeBtn:SetPoint("LEFT", UI.rewItemModeBtn, "RIGHT", 6, 0)
    UI.rewItemScopeBtn:SetScript("OnClick", function()
        OBJ.cfg.customItemScope = ((OBJ.cfg.customItemScope or 0) + 1) % 6
        SendServerCmd(".gsobj set itemscope " .. tostring(OBJ.cfg.customItemScope))
        if RefreshPanelUI then RefreshPanelUI() end
    end)
    UI.rewItemScopeBtn:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_TOP")
        GameTooltip:AddLine("Which Objectives Grant This Item", 1, 0.85, 0.2)
        GameTooltip:AddLine("Cycles: All Objectives -> Bounties Only -> Dun/Raid/T3 -> Non-Bounty -> Dungeons Only -> Raids Only.", 1, 1, 1, true)
        GameTooltip:Show()
    end)
    UI.rewItemScopeBtn:SetScript("OnLeave", function() GameTooltip:Hide() end)

    local bClrItem = CreateFrame("Button", nil, itemBox, "UIPanelButtonTemplate")
    bClrItem:SetSize(72, 20)
    bClrItem:SetPoint("LEFT", UI.rewItemScopeBtn, "RIGHT", 6, 0)
    bClrItem:SetText("Disable")
    bClrItem:SetScript("OnClick", function()
        OBJ.cfg.customItemId = 0
        SendServerCmd(".gsobj set itemid 0")
        if RefreshPanelUI then RefreshPanelUI() end
    end)

    -- 4-Column Rewards Table: Objective Type | Gold (Lv 80) | Tokens | XP %
    local colObj = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    colObj:SetPoint("TOPLEFT", 6, -148)
    colObj:SetText("Objective Type")

    local colGold = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    colGold:SetPoint("TOPLEFT", 164, -148)
    colGold:SetText("Gold (Lv80)")

    local colTok = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    colTok:SetPoint("TOPLEFT", 268, -148)
    colTok:SetText("Tokens")

    local colXp = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    colXp:SetPoint("TOPLEFT", 358, -148)
    colXp:SetText("XP % (0-1000)")

    local rewardRows = {
        { lbl = "|cff66eeffTier 1 (Lieutenant)|r", gKey = "t1Gold",    gCmd = "t1gold",    eKey = "t1Emb",    eCmd = "t1emb",    xKey = "t1Xp",    xCmd = "t1xp" },
        { lbl = "|cffffaa33Tier 2 (Champion)|r",   gKey = "t2Gold",    gCmd = "t2gold",    eKey = "t2Emb",    eCmd = "t2emb",    xKey = "t2Xp",    xCmd = "t2xp" },
        { lbl = "|cffff5555Tier 3 (Nemesis)|r",    gKey = "t3Gold",    gCmd = "t3gold",    eKey = "t3Emb",    eCmd = "t3emb",    xKey = "t3Xp",    xCmd = "t3xp" },
        { lbl = "Zone Objective",                  gKey = "zoneGold",  gCmd = "zonegold",  eKey = "zoneEmb",  eCmd = "zoneemb",  xKey = "zoneXp",  xCmd = "zonexp" },
        { lbl = "Dungeon Objective",               gKey = "dunGold",   gCmd = "dungold",   eKey = "dunEmb",   eCmd = "dunemb",   xKey = "dunXp",   xCmd = "dunxp" },
        { lbl = "Raid Objective",                  gKey = "raidGold",  gCmd = "raidgold",  eKey = "raidEmb",  eCmd = "raidemb",  xKey = "raidXp",  xCmd = "raidxp" },
        { lbl = "Daily Contract",                  gKey = "dailyGold", gCmd = "dailygold", eKey = "dailyEmb", eCmd = "dailyemb", xKey = "dailyXp", xCmd = "dailyxp" },
    }

    for idx, rDef in ipairs(rewardRows) do
        local yRow = -165 - (idx - 1) * 22

        local strip = tab3:CreateTexture(nil, "BACKGROUND")
        strip:SetPoint("TOPLEFT", 2, yRow + 3)
        strip:SetPoint("TOPRIGHT", -2, yRow + 3)
        strip:SetHeight(20)
        if (idx % 2) == 0 then
            strip:SetTexture(0.12, 0.16, 0.22, 0.32)
        else
            strip:SetTexture(0.06, 0.09, 0.14, 0.18)
        end

        local lbl = tab3:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        lbl:SetPoint("TOPLEFT", 6, yRow - 2)
        lbl:SetWidth(154)
        lbl:SetJustifyH("LEFT")
        lbl:SetText(rDef.lbl)

        local function SubG()
            local v = ParseInputNumber(UI.cfgBoxes[rDef.gKey], 0, 10000)
            if v ~= nil then
                OBJ.cfg[rDef.gKey] = v
                SendServerCmd(".gsobj set " .. rDef.gCmd .. " " .. tostring(v))
            end
        end
        local ebG = CreateNumericBox(tab3, "GSO_Cfg_" .. rDef.gKey, 44, 5, SubG)
        ebG:SetPoint("TOPLEFT", 166, yRow + 2)
        UI.cfgBoxes[rDef.gKey] = ebG

        local bG = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        bG:SetSize(28, 17)
        bG:SetPoint("LEFT", ebG, "RIGHT", 2, 0)
        bG:SetText("Ok")
        bG:SetScript("OnClick", SubG)

        local function SubE()
            local v = ParseInputNumber(UI.cfgBoxes[rDef.eKey], 0, 100)
            if v ~= nil then
                OBJ.cfg[rDef.eKey] = v
                SendServerCmd(".gsobj set " .. rDef.eCmd .. " " .. tostring(v))
            end
        end
        local ebE = CreateNumericBox(tab3, "GSO_Cfg_" .. rDef.eKey, 36, 3, SubE)
        ebE:SetPoint("TOPLEFT", 268, yRow + 2)
        UI.cfgBoxes[rDef.eKey] = ebE

        local bE = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        bE:SetSize(28, 17)
        bE:SetPoint("LEFT", ebE, "RIGHT", 2, 0)
        bE:SetText("Ok")
        bE:SetScript("OnClick", SubE)

        local function SubX()
            local v = ParseInputNumber(UI.cfgBoxes[rDef.xKey], 0, 1000)
            if v ~= nil then
                OBJ.cfg[rDef.xKey] = v
                SendServerCmd(".gsobj set " .. rDef.xCmd .. " " .. tostring(v))
            end
        end
        local ebX = CreateNumericBox(tab3, "GSO_Cfg_" .. rDef.xKey, 44, 4, SubX)
        ebX:SetPoint("TOPLEFT", 360, yRow + 2)
        UI.cfgBoxes[rDef.xKey] = ebX

        local bX = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        bX:SetSize(28, 17)
        bX:SetPoint("LEFT", ebX, "RIGHT", 2, 0)
        bX:SetText("Ok")
        bX:SetScript("OnClick", SubX)
    end

    -- Affix, Session Streak & Passive Kill/Buff XP Multipliers
    local multHdr = tab3:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    multHdr:SetPoint("TOPLEFT", 4, -326)
    multHdr:SetText("Affix, Streak & Passive Kill / Buff XP Multipliers")

    local function AddBonusPair(yOff, l1, k1, cmd1, min1, max1, tip1, l2, k2, cmd2, min2, max2, tip2)
        local fs1 = tab3:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs1:SetPoint("TOPLEFT", 6, yOff)
        fs1:SetText(l1)

        local function Sub1()
            local v = ParseInputNumber(UI.cfgBoxes[k1], min1, max1)
            if v ~= nil then
                OBJ.cfg[k1] = v
                SendServerCmd(".gsobj set " .. cmd1 .. " " .. tostring(v))
            end
        end
        local eb1 = CreateNumericBox(tab3, "GSO_Cfg_" .. k1, 42, 4, Sub1)
        eb1:SetPoint("TOPLEFT", 128, yOff + 4)
        UI.cfgBoxes[k1] = eb1
        if tip1 then
            eb1:SetScript("OnEnter", function(self)
                GameTooltip:SetOwner(self, "ANCHOR_TOP")
                GameTooltip:AddLine(l1, 1, 0.85, 0.2)
                GameTooltip:AddLine(tip1, 1, 1, 1, true)
                GameTooltip:Show()
            end)
            eb1:SetScript("OnLeave", function() GameTooltip:Hide() end)
        end

        local b1 = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        b1:SetSize(34, 18)
        b1:SetPoint("LEFT", eb1, "RIGHT", 3, 0)
        b1:SetText("Set")
        b1:SetScript("OnClick", Sub1)

        local fs2 = tab3:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs2:SetPoint("TOPLEFT", 224, yOff)
        fs2:SetText(l2)

        local function Sub2()
            local v = ParseInputNumber(UI.cfgBoxes[k2], min2, max2)
            if v ~= nil then
                OBJ.cfg[k2] = v
                SendServerCmd(".gsobj set " .. cmd2 .. " " .. tostring(v))
            end
        end
        local eb2 = CreateNumericBox(tab3, "GSO_Cfg_" .. k2, 42, 4, Sub2)
        eb2:SetPoint("TOPLEFT", 364, yOff + 4)
        UI.cfgBoxes[k2] = eb2
        if tip2 then
            eb2:SetScript("OnEnter", function(self)
                GameTooltip:SetOwner(self, "ANCHOR_TOP")
                GameTooltip:AddLine(l2, 1, 0.85, 0.2)
                GameTooltip:AddLine(tip2, 1, 1, 1, true)
                GameTooltip:Show()
            end)
            eb2:SetScript("OnLeave", function() GameTooltip:Hide() end)
        end

        local b2 = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
        b2:SetSize(34, 18)
        b2:SetPoint("LEFT", eb2, "RIGHT", 3, 0)
        b2:SetText("Set")
        b2:SetScript("OnClick", Sub2)
    end

    AddBonusPair(-346, "Affix Bonus (%):",  "bountyAffixPct", "bountyaffixpct", 0, 200,  nil,
                       "2-Affix Extra Tokens:", "bountyAffixEmb", "bountyaffixemb", 0, 20, nil)
    AddBonusPair(-371, "Streak Bonus (%):", "streakPct",      "streakpct",      0, 100,  nil,
                       "Max Streak Stacks:",    "streakMax",      "streakmax",      1, 20, nil)
    AddBonusPair(-396, "Kill Streak XP%:",  "killStreakXp",   "killstreakxp",   0, 100,
                       "Passive bonus XP % on every creature kill per active Streak stack (0 = OFF).",
                       "Bounty Kill XP%:",      "bountyKillXp",   "bountykillxp",   0, 500,
                       "Bonus kill XP % on Bounties & Escorts (Escort 0.5x, T1 1x, T2 1.5x, T3 2x; 0 = OFF).")
    AddBonusPair(-421, "Obj XP Buff (%):",  "xpBuffPct",      "xpbuffpct",      0, 200,
                       "Temporary bonus XP % on kills & quests granted upon completing any Objective (0 = OFF).",
                       "XP Buff Dur (s):",      "xpBuffDurSec",   "xpbuffdur",      0, 3600,
                       "Duration in seconds of the temporary Objectives XP Buff (refreshed on each completion).")

    local rFoot = tab3:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    rFoot:SetPoint("TOPLEFT", 4, -452)
    rFoot:SetWidth(316)
    rFoot:SetJustifyH("LEFT")
    rFoot:SetText("XP % multiplies QuestXP.dbc (100 = 1.0x). Passive XP bonuses require QuestXP ON & below max level.")

    local bRest3 = CreateFrame("Button", nil, tab3, "UIPanelButtonTemplate")
    bRest3:SetSize(120, 22)
    bRest3:SetPoint("TOPRIGHT", -4, -452)
    bRest3:SetText("Restore .conf")
    bRest3:SetScript("OnClick", function() SendServerCmd(".reload config") end)
end

--- TAB 5: Session Stats & Community Presets ---
do
    local tab4 = tabContents[6]

    local sHdr = tab4:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    sHdr:SetPoint("TOPLEFT", 4, -2)
    sHdr:SetText("Session Statistics & Community Bounty Packs")

    local sBox = CreateFrame("Frame", nil, tab4)
    sBox:SetPoint("TOPLEFT", 2, -20)
    sBox:SetPoint("TOPRIGHT", -2, -20)
    sBox:SetHeight(204)
    ApplyBackdrop(sBox, 0.72, 0.25, 0.65, 0.85)

    UI.statLines = {}
    for i = 1, 10 do
        local fs = sBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", 10, -10 - (i - 1) * 18)
        fs:SetPoint("TOPRIGHT", -10, -10 - (i - 1) * 18)
        fs:SetJustifyH("LEFT")
        UI.statLines[i] = fs
    end

    local bResetStreak = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bResetStreak:SetSize(206, 22)
    bResetStreak:SetPoint("TOPLEFT", 4, -234)
    bResetStreak:SetText("Reset Active Streak")
    bResetStreak:SetScript("OnClick", function() SendServerCmd(".gsobj resetstreak") end)

    local bRefreshStats = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bRefreshStats:SetSize(206, 22)
    bRefreshStats:SetPoint("LEFT", bResetStreak, "RIGHT", 8, 0)
    bRefreshStats:SetText("Refresh Stats")
    bRefreshStats:SetScript("OnClick", function() SendServerCmd(".gsobj sync") end)

    local bReloadPacks = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bReloadPacks:SetSize(206, 22)
    bReloadPacks:SetPoint("TOPLEFT", 4, -262)
    bReloadPacks:SetText("Reload .ini Packs (.gsobj reload)")
    bReloadPacks:SetScript("OnClick", function()
        OBJ.presets.loaded = false
        SendServerCmd(".gsobj reload")
    end)

    local bExportPacks = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bExportPacks:SetSize(206, 22)
    bExportPacks:SetPoint("LEFT", bReloadPacks, "RIGHT", 8, 0)
    bExportPacks:SetText("Export Default .ini Packs")
    bExportPacks:SetScript("OnClick", function() SendServerCmd(".gsobj export") end)

    local bOpenBestiary = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bOpenBestiary:SetSize(206, 22)
    bOpenBestiary:SetPoint("TOPLEFT", 4, -290)
    bOpenBestiary:SetText("|cff40ff80Open Preset Browser / Bestiary|r")
    bOpenBestiary:SetScript("OnClick", function() SelectTab(2) end)

    local bResetBestiary = CreateFrame("Button", nil, tab4, "UIPanelButtonTemplate")
    bResetBestiary:SetSize(206, 22)
    bResetBestiary:SetPoint("LEFT", bOpenBestiary, "RIGHT", 8, 0)
    bResetBestiary:SetText("Shift-Click: Reset Bestiary")
    bResetBestiary:SetScript("OnClick", function()
        if not IsShiftKeyDown() then
            PrintMsg("Hold |cffffd700SHIFT|r and click again to clear your saved Bestiary history.")
            return
        end
        if GlobalScalingObjectivesUIDB then GlobalScalingObjectivesUIDB.bestiary = {} end
        PrintMsg("Bestiary history cleared.")
        RefreshPanelUI()
        if RefreshPresetBrowser then RefreshPresetBrowser() end
    end)

    local packTip = tab4:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    packTip:SetPoint("TOPLEFT", 4, -324)
    packTip:SetWidth(396)
    packTip:SetJustifyH("LEFT")
    packTip:SetText("Community packs: Drop any custom .ini file inside configs/modules/objectives/bounties/community/ and click 'Reload .ini Packs' to load new Nemesis bosses live without restarting!")
end

--- TAB 6: Options ---
do
    local tab5 = tabContents[7]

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
        CreateOptCB(-19,  "Show Floating Objectives Tracker HUD", "showHUD", function() RefreshTrackerHUD() end),
        CreateOptCB(-38,  "Lock Floating Tracker HUD position", "lockHUD"),
        CreateOptCB(-57,  "Show Bounty Direction Arrow (cold-to-hot gradient)", "showArrow", function() RefreshBountyArrow(); RefreshTrackerHUD() end),
        CreateOptCB(-76,  "Auto-hide Bounty Direction Arrow during combat", "hideArrowInCombat", function() RefreshBountyArrow() end),
        CreateOptCB(-95,  "Track nearby free world bounties with Arrow when idle", "trackFreeBounties", function() RefreshBountyArrow() end),
        CreateOptCB(-114, "Lock Bounty Direction Arrow position", "lockArrow"),
        CreateOptCB(-133, "Highlight exact Wanted Bounty GUID on creature tooltips", "showUnitTooltip"),
        CreateOptCB(-152, "Show Objective Complete celebration toasts", "showToasts"),
        CreateOptCB(-171, "Play sound on objective completion", "playSounds"),
        CreateOptCB(-190, "Enable Boss Camera Shake visual effect (Client)", "enableScreenShake", function(val)
            if not val then ResetWorldFrameShake() end
        end),
        CreateOptCB(-209, "Show Minimap button", "showMinimap", function(val)
            if GSO_MinimapButton then
                if val then GSO_MinimapButton:Show() else GSO_MinimapButton:Hide() end
            end
        end),
    }

    -- Client Shake Strength % + Instant Test Buttons
    local csLbl = tab5:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    csLbl:SetPoint("TOPLEFT", 6, -237)
    csLbl:SetText("Client Shake %:")

    local function SubClientShake()
        local v = ParseInputNumber(UI.clientShakeBox, 25, 250)
        if v ~= nil and GlobalScalingObjectivesUIDB then
            GlobalScalingObjectivesUIDB.shakeStrengthPct = v
            PrintMsg("Client Camera Shake strength set to " .. tostring(v) .. "%.")
        end
    end
    UI.clientShakeBox = CreateNumericBox(tab5, "GSO_ClientShakeBox", 42, 3, SubClientShake)
    UI.clientShakeBox:SetPoint("TOPLEFT", 104, -233)

    local bSetCS = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    bSetCS:SetSize(36, 18)
    bSetCS:SetPoint("LEFT", UI.clientShakeBox, "RIGHT", 4, 0)
    bSetCS:SetText("Set")
    bSetCS:SetScript("OnClick", SubClientShake)

    local bTestShake = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    bTestShake:SetSize(96, 20)
    bTestShake:SetPoint("LEFT", bSetCS, "RIGHT", 12, 0)
    bTestShake:SetText("|cffffaa33Test Shake|r")
    bTestShake:SetScript("OnClick", function()
        if OBJ.synced then
            SendServerCmd(".gsobj set testshake")
        else
            StartClientCameraShake(10.5, 1200, 28)
        end
    end)

    local testWeatherCycleIdx = 0
    local testWeatherCycle = { { id = 1, name = "Rain" }, { id = 2, name = "Snow" }, { id = 3, name = "Sandstorm" }, { id = 86, name = "Thunders" }, { id = 0, name = "Fade Out (Clear)" } }
    local bTestWeather = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    bTestWeather:SetSize(142, 20)
    bTestWeather:SetPoint("LEFT", bTestShake, "RIGHT", 6, 0)
    bTestWeather:SetText("|cff66eeffTest Weather|r")
    bTestWeather:SetScript("OnClick", function()
        testWeatherCycleIdx = (testWeatherCycleIdx % #testWeatherCycle) + 1
        local w = testWeatherCycle[testWeatherCycleIdx]
        SendServerCmd(".gsobj set testweather " .. tostring(w.id))
        bTestWeather:SetText("|cff66eeffTest: " .. w.name .. "|r")
    end)
    bTestWeather:SetScript("OnEnter", function(self)
        GameTooltip:SetOwner(self, "ANCHOR_TOP")
        GameTooltip:AddLine("Test Smooth Weather Cycle", 0.4, 0.9, 1.0)
        GameTooltip:AddLine("Cycles Rain -> Snow -> Sandstorm -> Thunders -> Fade Out using your live FadeIn/FadeOut/Steps config.", 1, 1, 1, true)
        GameTooltip:Show()
    end)
    bTestWeather:SetScript("OnLeave", function() GameTooltip:Hide() end)

    -- Atmosphere FX Server Tuning Panel (WeatherVibe-style Smooth Weather & Camera Shake)
    local fxBox = CreateFrame("Frame", nil, tab5)
    fxBox:SetPoint("TOPLEFT", 2, -260)
    fxBox:SetPoint("TOPRIGHT", -2, -260)
    fxBox:SetHeight(128)
    ApplyBackdrop(fxBox, 0.72, 0.25, 0.65, 0.90)

    local fxHdr = fxBox:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    fxHdr:SetPoint("TOPLEFT", 8, -6)
    fxHdr:SetText("Atmosphere FX — Smooth Weather & Camera Shake (Server RAM)")

    UI.fxWeatherBtn = CreateFrame("Button", nil, fxBox, "UIPanelButtonTemplate")
    UI.fxWeatherBtn:SetSize(136, 20)
    UI.fxWeatherBtn:SetPoint("TOPLEFT", 8, -22)
    UI.fxWeatherBtn:SetScript("OnClick", function() SendServerCmd(".gsobj set weather") end)

    UI.fxShakeBtn = CreateFrame("Button", nil, fxBox, "UIPanelButtonTemplate")
    UI.fxShakeBtn:SetSize(142, 20)
    UI.fxShakeBtn:SetPoint("LEFT", UI.fxWeatherBtn, "RIGHT", 6, 0)
    UI.fxShakeBtn:SetScript("OnClick", function() SendServerCmd(".gsobj set shake") end)

    UI.fxAllT3Btn = CreateFrame("Button", nil, fxBox, "UIPanelButtonTemplate")
    UI.fxAllT3Btn:SetSize(142, 20)
    UI.fxAllT3Btn:SetPoint("LEFT", UI.fxShakeBtn, "RIGHT", 6, 0)
    UI.fxAllT3Btn:SetScript("OnClick", function() SendServerCmd(".gsobj set shaket3") end)

    local function AddFxNum(xLbl, yOff, lbl, boxX, boxW, cfgKey, cmd, minV, maxV)
        local fs = fxBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        fs:SetPoint("TOPLEFT", xLbl, yOff)
        fs:SetText(lbl)
        local function Sub()
            local v = ParseInputNumber(UI.cfgBoxes[cfgKey], minV, maxV)
            if v ~= nil then
                OBJ.cfg[cfgKey] = v
                SendServerCmd(".gsobj set " .. cmd .. " " .. tostring(v))
            end
        end
        local eb = CreateNumericBox(fxBox, "GSO_Fx_" .. cfgKey, boxW, 5, Sub)
        eb:SetPoint("TOPLEFT", boxX, yOff + 4)
        UI.cfgBoxes[cfgKey] = eb
        local btn = CreateFrame("Button", nil, fxBox, "UIPanelButtonTemplate")
        btn:SetSize(30, 18)
        btn:SetPoint("LEFT", eb, "RIGHT", 2, 0)
        btn:SetText("Ok")
        btn:SetScript("OnClick", Sub)
    end

    AddFxNum(8,   -50, "In(s):",   46,  32, "weatherInSec",  "weatherin",    0,   30)
    AddFxNum(122, -50, "Out(s):",  168, 32, "weatherOutSec", "weatherout",   0,   30)
    AddFxNum(242, -50, "Steps:",   284, 30, "weatherSteps",  "weathersteps", 1,   12)
    AddFxNum(350, -50, "W%:",      376, 34, "weatherPct",    "weatherpct",   20,  150)

    AddFxNum(8,   -76, "Shk%:",    48,  38, "shakePct",      "shakepct",     10,  300)
    AddFxNum(132, -76, "Dur(ms):", 186, 44, "shakeDurMs",    "shakedur",     300, 5000)
    AddFxNum(278, -76, "Pulses:",  326, 30, "shakePulses",   "shakepulses",  1,   5)

    local evLbl = fxBox:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    evLbl:SetPoint("TOPLEFT", 8, -103)
    evLbl:SetText("Shake On:")

    UI.fxEvBtns = {}
    local evDefs = {
        { bit = 1, lbl = "Spawn", w = 64 },
        { bit = 2, lbl = "Aggro", w = 64 },
        { bit = 4, lbl = "50% HP", w = 68 },
        { bit = 8, lbl = "Death", w = 64 },
    }
    local evX = 76
    for _, ed in ipairs(evDefs) do
        local eb = CreateFrame("Button", nil, fxBox, "UIPanelButtonTemplate")
        eb:SetSize(ed.w, 19)
        eb:SetPoint("TOPLEFT", evX, -99)
        eb:SetScript("OnClick", function()
            local cur = OBJ.cfg.shakeEvents or 7
            local nxt = HasBit(cur, ed.bit) and (cur - ed.bit) or (cur + ed.bit)
            OBJ.cfg.shakeEvents = nxt
            SendServerCmd(".gsobj set shakeevents " .. tostring(nxt))
            if RefreshPanelUI then RefreshPanelUI() end
        end)
        UI.fxEvBtns[ed.bit] = { btn = eb, lbl = ed.lbl }
        evX = evX + ed.w + 4
    end

    local bFxRest = CreateFrame("Button", nil, fxBox, "UIPanelButtonTemplate")
    bFxRest:SetSize(74, 19)
    bFxRest:SetPoint("TOPRIGHT", -8, -99)
    bFxRest:SetText("Reset")
    bFxRest:SetScript("OnClick", function() SendServerCmd(".reload config") end)

    UI.btnDemo = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnDemo:SetSize(214, 21)
    UI.btnDemo:SetPoint("TOPLEFT", 4, -394)
    UI.btnDemo:SetText("Preview HUD, Arrow & Toast")
    UI.btnDemo:SetScript("OnClick", function()
        OBJ.demoMode = not OBJ.demoMode
        RefreshTrackerHUD()
        RefreshBountyArrow()
        if OBJ.demoMode then
            ShowCompletionToast("T3 Nemesis", "Khepri-Ra [Flamebound, Thornguard]", 180, 6, 0, 1)
            StartClientCameraShake(10.5, 1200, 28)
        end
    end)

    UI.btnResetPos = CreateFrame("Button", nil, tab5, "UIPanelButtonTemplate")
    UI.btnResetPos:SetSize(214, 21)
    UI.btnResetPos:SetPoint("LEFT", UI.btnDemo, "RIGHT", 8, 0)
    UI.btnResetPos:SetText("Reset All Window Positions")
    UI.btnResetPos:SetScript("OnClick", function()
        ResetWorldFrameShake()
        trackerHUD:ClearAllPoints()
        trackerHUD:SetPoint("TOPRIGHT", UIParent, "TOPRIGHT", -220, -530)
        bountyArrow:ClearAllPoints()
        bountyArrow:SetPoint("TOP", UIParent, "TOP", 0, -96)
        panel:ClearAllPoints()
        panel:SetPoint("CENTER", UIParent, "CENTER", 0, 0)
        if GlobalScalingObjectivesUIDB then
            GlobalScalingObjectivesUIDB.hudPoint   = { "TOPRIGHT", "UIParent", "TOPRIGHT", -220, -530 }
            GlobalScalingObjectivesUIDB.arrowPoint = { "TOP",      "UIParent", "TOP",      0,    -96  }
            GlobalScalingObjectivesUIDB.panelPoint = { "CENTER",   "UIParent", "CENTER",   0,    0    }
        end
        PrintMsg("HUD, Arrow and Panel positions reset.")
    end)

    local cmdHint = tab5:CreateFontString(nil, "OVERLAY", "GameFontDisableSmall")
    cmdHint:SetPoint("TOPLEFT", 4, -420)
    cmdHint:SetWidth(444)
    cmdHint:SetJustifyH("LEFT")
    cmdHint:SetText("Slash: /gsobj | presets | config | affixes | arrow | rewards | stats | fx | testshake | testweather [1|2|3|86|0] | hud | bounty | demo")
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

    local actXpRem = math.max(0, math.floor((st.xpBuffEndAt or 0) - GetTime()))
    local actXpStr = (c.xp and (st.xpBuffPct or 0) > 0 and actXpRem > 0)
        and string.format(" | |cffcc88ffXP+%d%% (%s)|r", st.xpBuffPct, FormatCountdown(actXpRem, false))
        or ""
    UI.actStreakLine:SetText(string.format("Streak: |cffffd700x%d|r (+%d%%, max x%d)%s | %s",
        st.streak, c.streak and (st.streak * c.streakPct) or 0, c.streakMax,
        actXpStr, c.enable and "|cff40ff80ON|r" or "|cffff4444OFF|r"))

    for i = 1, 3 do
        local d = OBJ.dailies[i]
        if d then
            UI.dailyRows[i]:SetText(string.format("#%d %s  (|cffffd700%d/%d|r)%s",
                i, d.title, d.progress, d.goal, d.completed and " |cff40ff80[DONE]|r" or ""))
        else
            UI.dailyRows[i]:SetText(i == 1 and "|cff888888No daily contracts active.|r" or "")
        end
    end

    if UI.actArrowBtn then
        FormatToggleBtn(UI.actArrowBtn, "Arrow", GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.showArrow)
    end

    -- Tab 2 & 3
    FormatToggleBtn(UI.cZone,        "Zone Obj",   c.zone)
    FormatToggleBtn(UI.cBounty,      "Bounties",   c.bounty)
    FormatToggleBtn(UI.cBountyAffix, "B.Affixes",  c.bountyAffix)
    FormatToggleBtn(UI.cTempSummon,  "NemesisSpn", c.tempsummon)
    FormatToggleBtn(UI.cNeutral,     "Neutral",    c.neutral)
    FormatToggleBtn(UI.cEscorts,     "Escorts",    c.escorts)
    FormatToggleBtn(UI.cInCities,    "In Cities",   c.inCities)
    FormatToggleBtn(UI.cInDungeons,  "In Dungeons", c.inDungeons)
    FormatToggleBtn(UI.cInRaids,     "In Raids",    c.inRaids)
    FormatToggleBtn(UI.cDungeon,     "Dun Obj",    c.dungeon)
    FormatToggleBtn(UI.cRaid,        "Raid Obj",   c.raid)
    FormatToggleBtn(UI.cDaily,       "Dailies",    c.daily)
    FormatToggleBtn(UI.cXP,          "QuestXP",    c.xp)
    FormatToggleBtn(UI.cStreak,      "Streak",     c.streak)
    FormatToggleBtn(UI.cAutoGen,     "AutoGen",    c.autogen)
    FormatToggleBtn(UI.cChat,        "Chat Msg",   c.chat)

    -- Tab 3: Affixes Quick Pool & Tester
    if UI.afxMasterBtn then
        FormatToggleBtn(UI.afxMasterBtn, "Affixes", c.bountyAffix)
    end
    if UI.afxCountBtn then
        UI.afxCountBtn:SetText("Count: |cffffd700" .. tostring(c.bountyAffixCnt or 1) .. "|r")
    end
    local poolMask = c.affixPoolMask
    if poolMask == nil then poolMask = 255 end
    if UI.afxStatusLine then
        local cntOn = 0
        for _, def in ipairs(BOUNTY_AFFIXES) do
            if HasBit(poolMask, def.bit) then cntOn = cntOn + 1 end
        end
        UI.afxStatusLine:SetText(string.format("Affixes: %s  |  Per Boss: |cffffd700%d|r  |  Active in Pool: |cff66eeff%d/8|r",
            c.bountyAffix and "|cff40ff80ON|r" or "|cffff5555OFF|r", c.bountyAffixCnt or 1, cntOn))
    end
    if UI.afxPoolLine then
        if poolMask >= 255 then
            UI.afxPoolLine:SetText("Pool: |cff40ff80All 8 Affixes Active|r")
        elseif poolMask <= 0 then
            UI.afxPoolLine:SetText("Pool: |cffff5555NONE (disabled)|r")
        else
            UI.afxPoolLine:SetText("Pool: " .. FormatBountyAffixes(poolMask))
        end
    end
    if UI.afxToggleBtns then
        for _, def in ipairs(BOUNTY_AFFIXES) do
            local btn = UI.afxToggleBtns[def.bit]
            if btn then
                local isOn = HasBit(poolMask, def.bit)
                if isOn then
                    btn:SetText(def.color .. def.name .. "|r: |cff40ff80ON|r")
                else
                    btn:SetText("|cff888888" .. def.name .. ": OFF|r")
                end
            end
        end
    end

    -- Tab 5: Currency Presets & Custom Item Status
    if UI.rewActiveCurr then
        local curId = tonumber(c.emblemId) or 0
        if curId == 0 then
            UI.rewActiveCurr:SetText("Active: |cff999999None (Off)|r")
        else
            UI.rewActiveCurr:SetText("Active: |cff66ccff" .. GetCurrencyNameById(curId) .. "|r |cff888888(" .. tostring(curId) .. ")|r")
        end
    end
    if UI.currPresetBtns then
        local curId = tonumber(c.emblemId) or 0
        for pid, btn in pairs(UI.currPresetBtns) do
            if pid == curId then btn:Disable() else btn:Enable() end
        end
    end
    if UI.rewCustomItemPreview then
        local cid = tonumber(c.customItemId) or 0
        if cid <= 0 then
            UI.rewCustomItemPreview:SetText("|cff888888Disabled (ID 0)|r")
        else
            local itemName, itemLink = nil, nil
            if GetItemInfo then
                itemName, itemLink = GetItemInfo(cid)
            end
            if itemLink then
                UI.rewCustomItemPreview:SetText(itemLink)
            elseif itemName then
                UI.rewCustomItemPreview:SetText("|cffa335ee[" .. itemName .. "]|r")
            else
                UI.rewCustomItemPreview:SetText("|cff66eeffItem #" .. tostring(cid) .. "|r")
            end
        end
    end
    if UI.rewItemModeBtn then
        if (tonumber(c.customItemMode) or 0) == 1 then
            UI.rewItemModeBtn:SetText("Mode: |cffffaa33Replace Emblem|r")
        else
            UI.rewItemModeBtn:SetText("Mode: |cff40ff80+ Add to Emblem|r")
        end
    end
    if UI.rewItemScopeBtn then
        local sc = tonumber(c.customItemScope) or 0
        if sc == 1 then
            UI.rewItemScopeBtn:SetText("Applies: |cffffaa33Bounties Only|r")
        elseif sc == 2 then
            UI.rewItemScopeBtn:SetText("Applies: |cffff6655Dun / Raid / T3|r")
        elseif sc == 3 then
            UI.rewItemScopeBtn:SetText("Applies: |cff40ff80Non-Bounty Only|r")
        elseif sc == 4 then
            UI.rewItemScopeBtn:SetText("Applies: |cff66ccffDungeons Only|r")
        elseif sc == 5 then
            UI.rewItemScopeBtn:SetText("Applies: |cffff5555Raids Only|r")
        else
            UI.rewItemScopeBtn:SetText("Applies: |cff66eeffAll Objectives|r")
        end
    end

    for k, eb in pairs(UI.cfgBoxes) do
        SyncEditBoxText(eb, tostring(c[k] or 0))
    end

    -- Tab 6: Stats
    UI.statLines[1]:SetText("Active Session Streak: |cffffd700x" .. tostring(st.streak) .. "|r")
    UI.statLines[2]:SetText("Total Objectives Completed: |cff40ff80" .. tostring(st.total) .. "|r")
    UI.statLines[3]:SetText("  Zone Objectives: |cffffffff" .. tostring(st.zones) .. "|r")
    UI.statLines[4]:SetText("  Wanted Bounties Defeated: |cffffffff" .. tostring(st.bounties) .. "|r")
    UI.statLines[5]:SetText("  Dungeon & Raid Objectives: |cffffffff" .. tostring(st.instances) .. "|r")
    UI.statLines[6]:SetText("  Daily Contracts: |cffffffff" .. tostring(st.dailies) .. "|r")
    UI.statLines[7]:SetText("Total Gold Earned: |cffffd700" .. tostring(st.gold) .. "g|r")
    local cExtra = ((tonumber(c.customItemId) or 0) > 0) and ("  |  Custom: |cffa335ee#" .. tostring(c.customItemId) .. "|r") or ""
    UI.statLines[8]:SetText("Total Currency Earned: |cff66ccff" .. tostring(st.emblems) .. "|r  (" .. GetCurrencyNameById(c.emblemId) .. ")" .. cExtra)
    local totalPresetsCfg = c.pT1Count + c.pT2Count + c.pT3Count
    UI.statLines[9]:SetText(string.format("Loaded .ini Presets: |cff66eeffT1: %d|r | |cffffaa33T2: %d|r | |cffff5555T3: %d|r  (Total: %d)",
        c.pT1Count, c.pT2Count, c.pT3Count, totalPresetsCfg))

    local uDef, tKills = GetBestiaryTotals()
    local bDenom = math.max(totalPresetsCfg, #OBJ.presets.list)
    local bPct = (bDenom > 0) and (uDef * 100.0 / bDenom) or 0
    UI.statLines[10]:SetText(string.format("Bestiary Collection: |cff40ff80%d / %d|r unique defeated (%.1f%%)  |  Total Kills: |cffffd700%d|r",
        uDef, bDenom, bPct, tKills))

    if activeTab == 2 and RefreshPresetBrowser then
        RefreshPresetBrowser()
    end

    -- Tab 7: Options & Atmosphere FX
    if GlobalScalingObjectivesUIDB then
        for _, cb in ipairs(UI.optCBs) do
            cb:SetChecked(GlobalScalingObjectivesUIDB[cb.dbKey] and true or false)
        end
        SyncEditBoxText(UI.clientShakeBox, tostring(GlobalScalingObjectivesUIDB.shakeStrengthPct or 100))
    end
    FormatToggleBtn(UI.fxWeatherBtn, "Weather", c.weatherOn)
    FormatToggleBtn(UI.fxShakeBtn,   "CamShake", c.shakeOn)
    FormatToggleBtn(UI.fxAllT3Btn,   "All T3 Shk", c.shakeAllT3)
    if UI.fxEvBtns then
        local evM = c.shakeEvents or 7
        for bitVal, entry in pairs(UI.fxEvBtns) do
            if HasBit(evM, bitVal) then
                entry.btn:SetText("|cff40ff80" .. entry.lbl .. "|r")
            else
                entry.btn:SetText("|cff888888" .. entry.lbl .. "|r")
            end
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
        {
            text = (GlobalScalingObjectivesUIDB and GlobalScalingObjectivesUIDB.showArrow) and "Hide Direction Arrow" or "Show Direction Arrow",
            func = function()
                GlobalScalingObjectivesUIDB.showArrow = not GlobalScalingObjectivesUIDB.showArrow
                RefreshBountyArrow()
                RefreshTrackerHUD()
                if panel:IsShown() then RefreshPanelUI() end
            end,
        },
        { text = "Spawn Random Bounty",                  func = function() SendServerCmd(".gsobj bounty spawn") end },
        { text = "|cff66eeffSpawn Tier 1 (Lieutenant)|r", func = function() SendServerCmd(".gsobj bounty 1") end },
        { text = "|cffffaa33Spawn Tier 2 (Champion)|r",   func = function() SendServerCmd(".gsobj bounty 2") end },
        { text = "|cffff5555Spawn Tier 3 (Nemesis)|r",    func = function() SendServerCmd(".gsobj bounty 3") end },
        { text = "Clear Active Bounty",                  func = function() SendServerCmd(".gsobj bounty clear") end },
        { text = "Reroll Zone Objective",                func = function() SendServerCmd(".gsobj reroll zone") end },
        { text = "|cff40ff80Preset Browser & Bestiary...|r", func = function() RefreshPanelUI(); SelectTab(2); panel:Show() end },
        { text = "|cffcc66ffAffix Pool & Tester...|r",       func = function() RefreshPanelUI(); SelectTab(4); panel:Show() end },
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

OpenQuickMenu = function(anchorFrame)
    ToggleDropDownMenu(1, nil, quickDropdown, anchorFrame or "cursor", 0, 0)
end

local hudBountyDropdown = CreateFrame("Frame", "GSO_HUDBountyDropDown", UIParent, "UIDropDownMenuTemplate")

local function InitHUDBountyDropdown(self, level)
    local info = UIDropDownMenu_CreateInfo()
    info.isTitle = true
    info.notCheckable = true
    info.text = "|cff33ccffSpawn Wanted Bounty|r"
    UIDropDownMenu_AddButton(info, level)

    local items = {
        { text = "|cff66eeffTier 1 - Lieutenant (Solo)|r", func = function() SendServerCmd(".gsobj bounty 1") end },
        { text = "|cffffaa33Tier 2 - Champion (Group)|r",  func = function() SendServerCmd(".gsobj bounty 2") end },
        { text = "|cffff5555Tier 3 - Nemesis (World)|r",  func = function() SendServerCmd(".gsobj bounty 3") end },
        { text = "|cffffffffRandom (T1 / T2 / T3)|r",     func = function() SendServerCmd(".gsobj bounty spawn") end },
        { text = "|cff40ff80Preset Browser...|r",         func = function() RefreshPanelUI(); SelectTab(2); panel:Show() end },
        { text = "|cffccccccClear Active Bounty|r",       func = function() SendServerCmd(".gsobj bounty clear") end },
    }

    for _, def in ipairs(items) do
        local btn = UIDropDownMenu_CreateInfo()
        btn.notCheckable = true
        btn.text = def.text
        btn.func = def.func
        UIDropDownMenu_AddButton(btn, level)
    end
end

UIDropDownMenu_Initialize(hudBountyDropdown, InitHUDBountyDropdown, "MENU")

OpenBountySpawnMenu = function(anchorFrame)
    ToggleDropDownMenu(1, nil, hudBountyDropdown, anchorFrame or "cursor", 0, 0)
end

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
    local uDef, _ = GetBestiaryTotals()
    local totPre = (OBJ.cfg.pT1Count or 0) + (OBJ.cfg.pT2Count or 0) + (OBJ.cfg.pT3Count or 0)
    GameTooltip:AddLine(string.format("Streak: |cffffd700x%d|r  |  Done: %d  |  Bestiary: |cff40ff80%d/%d|r", OBJ.stats.streak, OBJ.stats.total, uDef, totPre), 1, 1, 1)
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
    RefreshBountyArrow()
    UpdateSecureTargetMacro()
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
        OBJ.cfg.inDungeons      = (tonumber(p[18]) == 1)
        OBJ.cfg.autoSpawnSec    = tonumber(p[19]) or 0
        OBJ.cfg.autoSpawnChance = tonumber(p[20]) or 35
        OBJ.isAdmin             = (tonumber(p[21]) == 1)
        OBJ.cfg.bountyAffix     = (tonumber(p[22]) == 1)
        OBJ.cfg.bountyAffixCnt  = tonumber(p[23]) or 1
        if p[24] and p[24] ~= "" then
            OBJ.cfg.affixPoolMask = tonumber(p[24]) or 255
        end
        if p[25] and p[25] ~= "" then
            OBJ.cfg.inCities = (tonumber(p[25]) == 1)
        end
        if p[26] and p[26] ~= "" then
            OBJ.cfg.inRaids = (tonumber(p[26]) == 1)
        else
            OBJ.cfg.inRaids = OBJ.cfg.inDungeons
        end
        RefreshAllViews()

    elseif tag == "CFG2" then
        OBJ.cfg.emblemId       = tonumber(p[2]) or 0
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
        if p[21] and p[21] ~= "" then OBJ.cfg.customItemId     = tonumber(p[21]) or 0 end
        if p[22] and p[22] ~= "" then OBJ.cfg.customItemCount  = tonumber(p[22]) or 1 end
        if p[23] and p[23] ~= "" then OBJ.cfg.customItemChance = tonumber(p[23]) or 100 end
        if p[24] and p[24] ~= "" then OBJ.cfg.customItemMode   = tonumber(p[24]) or 0 end
        if p[25] and p[25] ~= "" then OBJ.cfg.customItemScope  = tonumber(p[25]) or 0 end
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
        if p[15] and p[15] ~= "" then
            OBJ.cfg.raidTrash = tonumber(p[15]) or 0
        end
        RefreshAllViews()

    elseif tag == "CFG4" then
        OBJ.cfg.afxThornRefl  = tonumber(p[2]) or 5
        OBJ.cfg.afxShadowRefl = tonumber(p[3]) or 5
        OBJ.cfg.afxStormKb    = tonumber(p[4]) or 20
        OBJ.cfg.afxFrostSlow  = tonumber(p[5]) or 35
        OBJ.cfg.afxArcaneMana = tonumber(p[6]) or 100
        OBJ.cfg.afxTideHeal   = tonumber(p[7]) or 3
        if p[8] and p[8] ~= "" then OBJ.cfg.afxDispelReapply = tonumber(p[8]) or 0 end
        if p[9] and p[9] ~= "" then OBJ.cfg.afxStormReapply  = tonumber(p[9]) or 0 end
        RefreshAllViews()

    elseif tag == "CFG5" then
        OBJ.cfg.weatherOn     = (tonumber(p[2]) == 1)
        OBJ.cfg.weatherInSec  = tonumber(p[3]) or 6
        OBJ.cfg.weatherOutSec = tonumber(p[4]) or 8
        OBJ.cfg.weatherSteps  = tonumber(p[5]) or 5
        OBJ.cfg.weatherPct    = tonumber(p[6]) or 100
        OBJ.cfg.shakeOn       = (tonumber(p[7]) == 1)
        OBJ.cfg.shakePct      = tonumber(p[8]) or 100
        OBJ.cfg.shakeDurMs    = tonumber(p[9]) or 1200
        OBJ.cfg.shakePulses   = tonumber(p[10]) or 2
        OBJ.cfg.shakeEvents   = tonumber(p[11]) or 7
        OBJ.cfg.shakeAllT3    = (tonumber(p[12]) == 1)
        RefreshAllViews()

    elseif tag == "CFG6" then
        OBJ.cfg.zoneXp       = tonumber(p[2]) or 100
        OBJ.cfg.t1Xp         = tonumber(p[3]) or 100
        OBJ.cfg.t2Xp         = tonumber(p[4]) or 150
        OBJ.cfg.t3Xp         = tonumber(p[5]) or 225
        OBJ.cfg.dunXp        = tonumber(p[6]) or 150
        OBJ.cfg.raidXp       = tonumber(p[7]) or 250
        OBJ.cfg.dailyXp      = tonumber(p[8]) or 125
        OBJ.cfg.killStreakXp = tonumber(p[9]) or 5
        OBJ.cfg.bountyKillXp = tonumber(p[10]) or 50
        OBJ.cfg.xpBuffPct    = tonumber(p[11]) or 15
        OBJ.cfg.xpBuffDurSec = tonumber(p[12]) or 600
        RefreshAllViews()

    elseif tag == "SHAKE" then
        StartClientCameraShake(tonumber(p[2]) or 10, tonumber(p[3]) or 1200, tonumber(p[4]) or 28)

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
        OBJ.bounty.bearingDeg  = (p[15] and p[15] ~= "") and tonumber(p[15]) or nil
        OBJ.bounty.inCombat    = (tonumber(p[16]) == 1)
        RefreshAllViews()

    elseif tag == "RADAR" then
        if OBJ.bounty.active then
            OBJ.bounty.dist        = tonumber(p[2]) or 0
            OBJ.bounty.dir         = p[3] or "-"
            OBJ.bounty.hpPct       = tonumber(p[4]) or 100
            OBJ.bounty.remSec      = tonumber(p[5]) or 0
            OBJ.bounty.combatGrace = (tonumber(p[6]) == 1)
            if p[7] and p[7] ~= "" then
                OBJ.bounty.bearingDeg = tonumber(p[7])
            end
            if p[8] and p[8] ~= "" then
                OBJ.bounty.inCombat = (tonumber(p[8]) == 1)
            end
            if p[9] and p[9] ~= "" then
                OBJ.bounty.name = p[9]
            end
            RefreshAllViews()
        end

    elseif tag == "FREEBOUNTY" then
        if tonumber(p[2]) == 1 then
            OBJ.freeBounty.active     = true
            OBJ.freeBounty.tier       = tonumber(p[3]) or 1
            OBJ.freeBounty.dist       = tonumber(p[4]) or 0
            OBJ.freeBounty.dir        = p[5] or "-"
            OBJ.freeBounty.hpPct      = tonumber(p[6]) or 100
            OBJ.freeBounty.affixMask  = tonumber(p[7]) or 0
            OBJ.freeBounty.bearingDeg = (p[8] and p[8] ~= "") and tonumber(p[8]) or nil
            OBJ.freeBounty.inCombat   = (tonumber(p[9]) == 1)
            OBJ.freeBounty.name       = p[10] or "Wanted Bounty"
        else
            OBJ.freeBounty.active = false
        end
        RefreshBountyArrow()

    elseif tag == "BESTIARY" then
        RecordBestiaryKill(p[2] or "", tonumber(p[3]) or 1, p[4] or "")
        if panel:IsShown() then RefreshPanelUI() end

    elseif tag == "PRESETS" then
        local sub = p[2]
        if sub == "START" then
            OBJ.presets.loading     = true
            OBJ.presets.loaded      = false
            OBJ.presets.expectedCnt = tonumber(p[3]) or 0
            OBJ.presets.list        = {}
            OBJ.presets.offset      = 0
            if RefreshPresetBrowser and panel:IsShown() and activeTab == 2 then RefreshPresetBrowser() end
        elseif sub == "ADD" and p[3] and p[3] ~= "" then
            for _, entryStr in ipairs({ strsplit(";", p[3]) }) do
                if entryStr and entryStr ~= "" then
                    local id, name, tierS, kindS, cntS = strsplit("~", entryStr)
                    if id and id ~= "" then
                        local nm = (name and name ~= "") and name or id
                        table.insert(OBJ.presets.list, {
                            id        = id,
                            name      = nm,
                            tier      = tonumber(tierS) or 1,
                            kind      = kindS or "S",
                            count     = tonumber(cntS) or 0,
                            searchKey = string.lower(id .. " " .. nm),
                        })
                    end
                end
            end
            if RefreshPresetBrowser and panel:IsShown() and activeTab == 2 then RefreshPresetBrowser() end
        elseif sub == "END" then
            OBJ.presets.loading = false
            OBJ.presets.loaded  = true
            if RefreshPresetBrowser and panel:IsShown() and activeTab == 2 then RefreshPresetBrowser() end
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
        if p[10] and p[10] ~= "" then
            OBJ.stats.xpBuffPct = tonumber(p[10]) or 0
            local remS = tonumber(p[11]) or 0
            OBJ.stats.xpBuffEndAt = (remS > 0) and (GetTime() + remS) or 0
        end
        RefreshAllViews()

    elseif tag == "COMPLETE" then
        ShowCompletionToast(p[2], p[3], tonumber(p[4]) or 0, tonumber(p[5]) or 0, tonumber(p[6]) or 0, tonumber(p[7]) or 0, tonumber(p[8]) or 0, p[9] or "")
    end
end

local eventFrame = CreateFrame("Frame")
eventFrame:RegisterEvent("ADDON_LOADED")
eventFrame:RegisterEvent("PLAYER_ENTERING_WORLD")
eventFrame:RegisterEvent("ZONE_CHANGED_NEW_AREA")
eventFrame:RegisterEvent("CHAT_MSG_ADDON")
eventFrame:RegisterEvent("PLAYER_REGEN_DISABLED")
eventFrame:RegisterEvent("PLAYER_REGEN_ENABLED")

local pendingSyncAt = 0

local function InitSavedVariables()
    if type(GlobalScalingObjectivesUIDB) ~= "table" then GlobalScalingObjectivesUIDB = {} end
    for k, v in pairs(DEFAULT_DB) do
        if GlobalScalingObjectivesUIDB[k] == nil then GlobalScalingObjectivesUIDB[k] = v end
    end
    if type(GlobalScalingObjectivesUIDB.bestiary) ~= "table" then GlobalScalingObjectivesUIDB.bestiary = {} end

    if type(GlobalScalingObjectivesUIDB.hudPoint) == "table" then
        local hp = GlobalScalingObjectivesUIDB.hudPoint
        trackerHUD:ClearAllPoints()
        trackerHUD:SetPoint(hp[1] or "TOPRIGHT", UIParent, hp[3] or "TOPRIGHT", hp[4] or -220, hp[5] or -530)
    end
    if type(GlobalScalingObjectivesUIDB.arrowPoint) == "table" then
        local ap = GlobalScalingObjectivesUIDB.arrowPoint
        bountyArrow:ClearAllPoints()
        bountyArrow:SetPoint(ap[1] or "TOP", UIParent, ap[3] or "TOP", ap[4] or 0, ap[5] or -96)
    end
    if type(GlobalScalingObjectivesUIDB.panelPoint) == "table" then
        local pp = GlobalScalingObjectivesUIDB.panelPoint
        panel:ClearAllPoints()
        panel:SetPoint(pp[1] or "CENTER", UIParent, pp[3] or "CENTER", pp[4] or 0, pp[5] or 0)
    end

    UpdateMinimapPosition()
    if GlobalScalingObjectivesUIDB.showMinimap then minimapBtn:Show() else minimapBtn:Hide() end
    RefreshTrackerHUD()
    RefreshBountyArrow()
end

eventFrame:SetScript("OnEvent", function(self, event, arg1, arg2)
    if event == "ADDON_LOADED" and arg1 == ADDON_NAME then
        InitSavedVariables()
        SelectTab(1)
    elseif event == "PLAYER_ENTERING_WORLD" then
        ResetWorldFrameShake()
        pendingSyncAt = GetTime() + 2.4
    elseif event == "ZONE_CHANGED_NEW_AREA" then
        pendingSyncAt = GetTime() + 1.3
    elseif event == "CHAT_MSG_ADDON" and arg1 == ADDON_PREFIX then
        HandleAddonMessage(arg2)
    elseif event == "PLAYER_REGEN_DISABLED" then
        RefreshBountyArrow()
    elseif event == "PLAYER_REGEN_ENABLED" then
        if pendingTargetMacro ~= nil then
            UpdateSecureTargetMacro()
        end
        RefreshBountyArrow()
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
    bpTitle:SetText("|cff33ccffGlobal Scaling Objectives UI|r  |cff888888v2.3.1|r")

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
        { label = "Show Bounty Direction Arrow (cold-to-hot)",        dbKey = "showArrow", isArrow = true },
        { label = "Auto-hide Direction Arrow during combat",          dbKey = "hideArrowInCombat", isArrow = true },
        { label = "Track nearby free world bounties when idle",       dbKey = "trackFreeBounties", isArrow = true },
        { label = "Lock Direction Arrow position",                    dbKey = "lockArrow" },
        { label = "Highlight exact Wanted Bounty GUID on tooltips",   dbKey = "showUnitTooltip" },
        { label = "Show Objective Complete celebration toasts",       dbKey = "showToasts" },
        { label = "Play sound on objective completion",               dbKey = "playSounds" },
        { label = "Enable Boss Camera Shake visual effect",           dbKey = "enableScreenShake", isShake = true },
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
            if def.isArrow then RefreshBountyArrow(); RefreshTrackerHUD() end
            if def.isShake and not val then ResetWorldFrameShake() end
            if panel:IsShown() then RefreshPanelUI() end
        end)
        UI.bpCheckboxes[idx] = cb
    end

    local bpDemoBtn = CreateFrame("Button", nil, blizzPanel, "UIPanelButtonTemplate")
    bpDemoBtn:SetSize(172, 22)
    bpDemoBtn:SetPoint("TOPLEFT", bpOptHdr, "BOTTOMLEFT", 0, -246)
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
    elseif cmd == "presets" or cmd == "preset" or cmd == "bestiary" or cmd == "browse" then
        SelectTab(2); panel:Show()
    elseif cmd == "config" or cmd == "set" then
        SelectTab(3); panel:Show()
    elseif cmd == "affix" or cmd == "affixes" then
        if arg and arg ~= "" then
            SendServerCmd(".gsobj set affixpool " .. arg)
        else
            SelectTab(4); panel:Show()
        end
    elseif cmd == "rewards" then
        SelectTab(5); panel:Show()
    elseif cmd == "stats" or cmd == "packs" then
        SelectTab(6); panel:Show()
    elseif cmd == "fx" or cmd == "options" or cmd == "weather" or cmd == "shake" then
        SelectTab(7); panel:Show()
    elseif cmd == "testshake" then
        if arg and arg ~= "" then SendServerCmd(".gsobj set testshake " .. arg) else SendServerCmd(".gsobj set testshake") end
    elseif cmd == "testweather" then
        if arg and arg ~= "" then SendServerCmd(".gsobj set testweather " .. arg) else SendServerCmd(".gsobj set testweather 1") end
    elseif cmd == "hud" then
        GlobalScalingObjectivesUIDB.showHUD = not GlobalScalingObjectivesUIDB.showHUD
        RefreshTrackerHUD()
        PrintMsg("Floating Objectives Tracker " .. (GlobalScalingObjectivesUIDB.showHUD and "shown." or "hidden."))
    elseif cmd == "arrow" then
        GlobalScalingObjectivesUIDB.showArrow = not GlobalScalingObjectivesUIDB.showArrow
        RefreshBountyArrow()
        RefreshTrackerHUD()
        if panel:IsShown() then RefreshPanelUI() end
        PrintMsg("Bounty Direction Arrow " .. (GlobalScalingObjectivesUIDB.showArrow and "shown." or "hidden."))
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
        PrintMsg("Commands: /gsobj | /gsobj presets (bestiary) | /gsobj config | /gsobj affixes [all|none|name] | /gsobj arrow | /gsobj rewards | /gsobj stats | /gsobj hud | /gsobj bounty [1|2|3|name] | /gsobj reroll | /gsobj reload | /gsobj sync | /gsobj demo | /gsobj minimap")
    end
end
