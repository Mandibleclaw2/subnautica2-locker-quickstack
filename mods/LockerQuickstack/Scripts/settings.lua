local Settings = {}

local maxInt32 = 2147483647
local defaults = {
    StackingEnabled = false,
    StackInventoryUsables = false,
    MaxStackSize = 99,
    LockerStackSlotsEnabled = false,
    BackpackStackSlotsEnabled = false,
    QuickStackEnabled = true,
    MaxLockerDistanceMeters = 15,
}

local function trim(value)
    return value:match("^%s*(.-)%s*$")
end

local function parseInteger(value, minimum)
    if not value:match("^%d+$") then
        return nil
    end
    local number = tonumber(value)
    if number >= minimum and number <= maxInt32 then
        return number
    end
end

local function parseOption(key, value)
    if type(defaults[key]) == "boolean" then
        return ({ ["true"] = true, ["false"] = false })[value:lower()]
    end
    return parseInteger(value, key == "MaxStackSize" and 1 or 0)
end

function Settings.load(path, warn)
    local settings = { StackLimits = {} }
    for key, value in pairs(defaults) do
        settings[key] = value
    end

    local file, reason = io.open(path, "r")
    if not file then
        warn("Could not read settings.ini. Using defaults. " .. reason)
        return settings
    end

    local section = "Settings"
    local lineNumber = 0
    for rawLine in file:lines() do
        lineNumber = lineNumber + 1
        local line = trim(rawLine:gsub("^\239\187\191", ""):gsub("[;#].*$", ""))
        local header = line:match("^%[([^%]]+)%]$")
        if header then
            section = trim(header)
        elseif line ~= "" then
            local key, value = line:match("^([^=]+)=(.+)$")
            local accepted = false
            if key then
                key = trim(key)
                value = trim(value)
                if section == "Settings" and defaults[key] ~= nil then
                    local parsed = parseOption(key, value)
                    if parsed ~= nil then
                        settings[key] = parsed
                        accepted = true
                    end
                elseif section == "StackLimits" and key:match("^/[^%s]+%.[^%s]+$") then
                    local parsed = parseInteger(value, 1)
                    if parsed then
                        settings.StackLimits[key:lower()] = parsed
                        accepted = true
                    end
                end
            end
            if not accepted then
                warn(("Ignoring invalid or unknown setting on line %d."):format(lineNumber))
            end
        end
    end
    file:close()
    return settings
end

return Settings
