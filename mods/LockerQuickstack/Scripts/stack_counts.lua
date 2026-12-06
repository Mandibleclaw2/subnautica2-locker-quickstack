local StackCounts = {}

local entryClass = "/Game/Blueprints/UI/HUD/Inventory/WBP_InventoryEntry.WBP_InventoryEntry_C"
local inventoryClass = "/Game/Blueprints/UI/HUD/Inventory/WBP_Inventory.WBP_Inventory_C"
local inventoryChanged = "/Script/Subnautica2.SN2InventoryViewModel:OnInventoryChanged"
local collapsed, hidden, hitTestInvisible = 1, 2, 3
local alignRight, alignCenter, alignBottom = 3, 2, 3

local function valid(object)
    return object and object:IsValid()
end

local function itemKey(item)
    local guid = item.ItemId.InternalId
    return ("%d:%d:%d:%d:%d"):format(item.InventoryId, guid.A, guid.B, guid.C, guid.D)
end

local function makeText(parent)
    local textClass = StaticFindObject("/Script/UMG.TextBlock")
    if not valid(textClass) then
        return nil
    end
    local text = StaticConstructObject(textClass, parent, 0, 0, 0, nil, false, false, nil)
    if not valid(text) then
        return nil
    end

    local font = text.Font
    font.Size = 15
    text:SetFont(font)
    text:SetShadowOffset({ X = 1, Y = 1 })
    text:SetShadowColorAndOpacity({ R = 0, G = 0, B = 0, A = 1 })
    return text
end

local function makeBadge(overlay)
    local text = makeText(overlay)
    if not valid(text) then
        return
    end

    local slot = overlay:AddChildToOverlay(text)
    if not valid(slot) then
        return nil
    end
    slot:SetHorizontalAlignment(alignRight)
    slot:SetVerticalAlignment(alignBottom)
    slot:SetPadding({ Left = 0, Top = 0, Right = 4, Bottom = 3 })

    return text
end

function StackCounts.start(Inventory, log)
    local slots = {}
    local capacities = {}
    local capacityStopped = false
    local hooks = {}
    local refreshPending = false
    local stopped = false
    local announced = false

    local function track(entry)
        if not valid(entry) then
            return
        end
        local key = entry:GetAddress()
        if slots[key] == nil then
            slots[key] = { entry = entry }
        end
    end

    local function refreshBadge(slot, count)
        if count > 1 and not valid(slot.badge) then
            local overlay = slot.entry.RootOverlay
            if valid(overlay) then
                slot.badge = makeBadge(overlay)
                slot.count = nil
            end
        end
        if valid(slot.badge) and count ~= slot.count then
            if count > 1 then
                slot.badge:SetText(FText(tostring(count)))
                slot.badge:SetVisibility(hitTestInvisible)
                if not announced then
                    announced = true
                    log(("Attached an inventory count label for a stack of %d."):format(count))
                end
            else
                slot.badge:SetVisibility(collapsed)
            end
            slot.count = count
        end
    end

    local function refreshPanel(panel)
        local shown = {}
        for index = 0, panel:GetChildrenCount() - 1 do
            local entry = panel:GetChildAt(index)
            local slot = valid(entry) and slots[entry:GetAddress()]
            if slot then
                local visibility = entry:GetVisibility()
                if visibility ~= collapsed and visibility ~= hidden then
                    slot.originalVisibility = visibility
                end
                local model = entry.ViewModel
                local item = valid(model) and model:GetInventoryItem()
                local count = item and item.Count or 0
                local key = count > 0 and itemKey(item)
                local stockHidden = visibility == hidden or (visibility == collapsed and not slot.collapsedByMod)
                local duplicate = key and shown[key] and not stockHidden
                if duplicate then
                    if visibility ~= collapsed then
                        entry:SetVisibility(collapsed)
                    end
                    slot.collapsedByMod = true
                elseif not stockHidden then
                    if slot.collapsedByMod then
                        entry:SetVisibility(slot.originalVisibility)
                        slot.collapsedByMod = false
                    end
                    if key then
                        shown[key] = true
                    end
                end
                refreshBadge(slot, (duplicate or stockHidden) and 0 or count)
            end
        end
    end

    local function refreshCapacity(widget)
        local title = widget.TitleRoot
        if not valid(title) then
            return
        end
        local key = widget:GetAddress()
        local counter = capacities[key]
        local model = widget.ViewModel
        local component = valid(model) and model.InventoryComponent
        local subsystem = valid(component) and not component.bDespawned and component:GetInventorySubsystem()
        local id = subsystem and component.InventoryId
        local maximum = valid(subsystem) and subsystem:IsInventoryValid(id)
            and subsystem:GetMaxItemsForInventory(id)
        local value
        if maximum and maximum > 0 then
            local occupied = Inventory.occupiedStackSlots(component) or subsystem:NumItems(id)
            value = ("%d / %d"):format(occupied, maximum)
        end
        if not value then
            if counter and valid(counter.text) and counter.value then
                counter.text:SetVisibility(collapsed)
                counter.value = nil
            end
            return
        end

        if not counter or not valid(counter.text) then
            local text = makeText(title)
            local slot = valid(text) and title:AddChildToHorizontalBox(text)
            if not valid(slot) then
                return
            end
            slot:SetPadding({ Left = 8, Top = 0, Right = 0, Bottom = 0 })
            slot:SetVerticalAlignment(alignCenter)
            counter = { widget = widget, text = text }
            capacities[key] = counter
        end
        if value ~= counter.value then
            counter.text:SetText(FText(value))
            counter.text:SetVisibility(hitTestInvisible)
            counter.value = value
        end
    end

    local function refreshCapacities()
        for key, counter in pairs(capacities) do
            if not valid(counter.widget) then
                capacities[key] = nil
            end
        end
        for _, widget in ipairs(FindAllOf("WBP_Inventory_C") or {}) do
            if valid(widget) then
                refreshCapacity(widget)
            end
        end
    end

    local function refresh()
        local panels = {}
        for key, slot in pairs(slots) do
            if not valid(slot.entry) then
                slots[key] = nil
            else
                local panel = slot.entry:GetParent()
                if valid(panel) then
                    panels[panel:GetAddress()] = panel
                end
            end
        end
        for _, panel in pairs(panels) do
            refreshPanel(panel)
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
            if not capacityStopped then
                local capacityOk, capacityReason = pcall(refreshCapacities)
                if not capacityOk then
                    capacityStopped = true
                    log("Inventory capacity could not update. " .. tostring(capacityReason))
                end
            end
        end)
    end

    local function hookWhenLoaded(path, callback, postCallback)
        if not hooks[path] and valid(StaticFindObject(path)) then
            RegisterHook(path, callback, postCallback)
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
        hookWhenLoaded(inventoryClass .. ":SetViewModel", scheduleRefresh)
        hookWhenLoaded(inventoryClass .. ":UpdateVisibleItems", function(context)
            if stopped then
                return
            end
            local ok, reason = pcall(function()
                local widget = context:get()
                local panel = valid(widget) and widget.Items
                if valid(panel) then
                    refreshPanel(panel)
                end
            end)
            if not ok then
                log("Stack tiles could not update after the inventory redraw. " .. tostring(reason))
            end
        end)
    end

    hookEntry()
    hookInventory()
    NotifyOnNewObject(inventoryClass, function()
        hookInventory()
        scheduleRefresh()
    end)
    hookWhenLoaded(inventoryChanged, function() end, scheduleRefresh)
    NotifyOnNewObject(entryClass, function(entry)
        track(entry)
        hookEntry()
        scheduleRefresh()
    end)
    for _, entry in ipairs(FindAllOf("WBP_InventoryEntry_C") or {}) do
        track(entry)
    end
    scheduleRefresh()
end

return StackCounts
