local function log(message)
    print("[LockerQuickstack] " .. message)
end

local source = debug.getinfo(1, "S").source
local scriptsPath = assert(source:match("^@(.+[/\\])[^/\\]+$"), "Could not find the LockerQuickstack scripts directory.")
local Settings = dofile(scriptsPath .. "settings.lua")
local settings = Settings.load(scriptsPath .. "../config/settings.ini", log)

local Inventory = dofile(scriptsPath .. "inventory.lua")

if settings.StackingEnabled then
    local ok, reason = pcall(function()
        dofile(scriptsPath .. "stacking.lua").start(scriptsPath, settings, Inventory, log)
    end)
    if not ok then
        log("Stacking could not initialize. " .. tostring(reason))
    end
    local countsOk, countsReason = pcall(function()
        dofile(scriptsPath .. "stack_counts.lua").start(Inventory, log)
    end)
    if not countsOk then
        log("Stack counts could not initialize. " .. tostring(countsReason))
    end
    local transferOk, transferReason = pcall(function()
        dofile(scriptsPath .. "stack_transfer.lua").start(Inventory, log)
    end)
    if not transferOk then
        log("Stack transfer could not initialize. " .. tostring(transferReason))
    end
end

if settings.QuickStackEnabled then
    local Quickstack = dofile(scriptsPath .. "quickstack.lua")
    local pending = false
    RegisterKeyBind(Key.Q, { ModifierKey.CONTROL, ModifierKey.ALT }, function()
        if pending then
            return
        end
        pending = true
        ExecuteInGameThread(function()
            local function complete(moved, reason)
                pending = false
                log(("Moved %d item(s).%s"):format(moved, reason and (" " .. reason) or ""))
            end
            local ok, reason = pcall(Quickstack.start, Inventory, settings.MaxLockerDistanceMeters, complete)
            if not ok then
                pending = false
                log("Quickstack interrupted. " .. tostring(reason))
            end
        end)
    end)
    log("Quickstack hotkey is Ctrl+Alt+Q.")
end
