local StackCounts = {}

local inventoryClass = "/Game/Blueprints/UI/HUD/Inventory/WBP_Inventory.WBP_Inventory_C"
local entryClass = "/Game/Blueprints/UI/HUD/Inventory/WBP_InventoryEntry.WBP_InventoryEntry_C"
local collapsed, hitTestInvisible = 1, 3
local alignRight, alignBottom = 3, 3

local function valid(object)
    return object ~= nil and object:IsValid()
end

local function makeBadge(overlay)
    local textClass = StaticFindObject("/Script/UMG.TextBlock")
    if not valid(textClass) then
        return nil
    end
    local text = StaticConstructObject(textClass, overlay, 0, 0, 0, nil, false, false, nil)
    if not valid(text) then
        return nil
    end

    local slot = overlay:AddChildToOverlay(text)
    if not valid(slot) then
        return nil
    end
    slot:SetHorizontalAlignment(alignRight)
    slot:SetVerticalAlignment(alignBottom)
    slot:SetPadding({ Left = 0, Top = 0, Right = 4, Bottom = 3 })

    local font = text.Font
    font.Size = 15
    text:SetFont(font)
    text:SetShadowOffset({ X = 1, Y = 1 })
    text:SetShadowColorAndOpacity({ R = 0, G = 0, B = 0, A = 1 })
    return text
end

function StackCounts.start(log)
    local slots = {}
    local hooks = {}
    local refreshPending = false
    local stopped = false

    local function track(entry)
        if not valid(entry) then
            return
        end
        local key = entry:GetAddress()
        if slots[key] == nil then
            slots[key] = { entry = entry }
        end
    end

    local function refresh()
        for key, slot in pairs(slots) do
            local entry = slot.entry
            if not valid(entry) then
                slots[key] = nil
            else
                local model = entry.ViewModel
                local count = valid(model) and model.StackSize or 0
                if count > 1 and not valid(slot.badge) then
                    local overlay = entry.RootOverlay
                    if valid(overlay) then
                        slot.badge = makeBadge(overlay)
                        slot.count = nil
                    end
                end
                if valid(slot.badge) and count ~= slot.count then
                    if count > 1 then
                        slot.badge:SetText(FText(tostring(count)))
                        slot.badge:SetVisibility(hitTestInvisible)
                    else
                        slot.badge:SetVisibility(collapsed)
                    end
                    slot.count = count
                end
            end
        end
    end

    local function scheduleRefresh()
        if refreshPending or stopped then
            return
        end
        refreshPending = true
        ExecuteInGameThread(function()
            refreshPending = false
            local ok, reason = pcall(refresh)
            if not ok then
                stopped = true
                log("Stack counts could not update. " .. tostring(reason))
            end
        end)
    end

    local function hookWhenLoaded(path, callback)
        if not hooks[path] and valid(StaticFindObject(path)) then
            RegisterHook(path, callback)
            hooks[path] = true
        end
    end

    local function hookEntry()
        hookWhenLoaded(entryClass .. ":SetViewModel", function(context)
            track(context:get())
            scheduleRefresh()
        end)
    end

    local function hookInventory()
        hookWhenLoaded(inventoryClass .. ":OnStacksChanged", scheduleRefresh)
    end

    hookEntry()
    hookInventory()
    NotifyOnNewObject(entryClass, function(entry)
        track(entry)
        hookEntry()
        scheduleRefresh()
    end)
    NotifyOnNewObject(inventoryClass, hookInventory)

    for _, entry in ipairs(FindAllOf("WBP_InventoryEntry_C") or {}) do
        track(entry)
    end
    scheduleRefresh()
end

return StackCounts
