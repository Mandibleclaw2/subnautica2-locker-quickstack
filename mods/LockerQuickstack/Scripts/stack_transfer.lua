local StackTransfer = {}

local transferFunction = "/Script/Subnautica2.SN2InventoryItemViewModel:MoveToOtherInventory"
local inputLibrary = "/Script/Engine.Default__KismetInputLibrary"

local function matches(inventory, component)
    return inventory:IsValid() and component ~= nil and component:IsValid()
        and inventory:GetAddress() == component:GetAddress()
end

local function findLocker(Inventory, component)
    local owner = component:GetOwner()
    if not Inventory.isValid(owner) or not owner:HasAuthority() then
        return
    end

    for _, class in ipairs(Inventory.lockerClasses) do
        for _, actor in ipairs(FindAllOf(class.name) or {}) do
            if Inventory.isValid(actor) and actor:GetAddress() == owner:GetAddress()
                and matches(component, actor[class.inventory]) then
                return actor[class.interaction]
            end
        end
    end
end

local function snapshot(Inventory, transfer, source)
    local subsystem = transfer.subsystem
    source = source or Inventory.read(subsystem, transfer.sourceId)
    local destination = Inventory.read(subsystem, transfer.destinationId)
    if not source or not destination then
        return
    end
    local selected = source.byId[transfer.key]
    if selected and selected.typeKey ~= transfer.typeKey then
        return
    end
    return {
        selectedCount = selected and selected.count or 0,
        sourceCount = source.countByType[transfer.typeKey] or 0,
        destinationCount = destination.countByType[transfer.typeKey] or 0,
    }
end

local function movedOne(before, after)
    return after
        and before.selectedCount - after.selectedCount == 1
        and before.sourceCount - after.sourceCount == 1
        and after.destinationCount - before.destinationCount == 1
end

local function countsUnchanged(before, after)
    return after
        and before.selectedCount == after.selectedCount
        and before.sourceCount == after.sourceCount
        and before.destinationCount == after.destinationCount
end

local function capture(Inventory, model)
    if not Inventory.isValid(model) or model.bBusy then
        return
    end
    local source, destination = model.Inventory, model.OtherInventory
    if not Inventory.isValid(source) or not Inventory.isValid(destination)
        or source.bDespawned or destination.bDespawned or source.InventoryId == destination.InventoryId then
        return
    end

    local player = Inventory.localPlayer()
    if not player or not player:HasAuthority() then
        return
    end
    local backpack = player.InventoryComponent
    local interaction
    if matches(source, backpack) then
        interaction = findLocker(Inventory, destination)
    elseif matches(destination, backpack) then
        interaction = findLocker(Inventory, source)
    end
    if not Inventory.isValid(interaction) or not interaction.InventoryInteractionEnabled then
        return
    end

    local item = model:GetInventoryItem()
    local subsystem = backpack:GetInventorySubsystem()
    if item.Count < 1 or item.InventoryId ~= source.InventoryId or not Inventory.isValid(subsystem) then
        return
    end
    local guid = item.ItemId.InternalId
    local key = Inventory.guidKey(guid)
    local sourceItems = Inventory.read(subsystem, source.InventoryId)
    local selected = sourceItems and sourceItems.byId[key]
    if not selected or selected.hasAttributes or selected.itemType.bUnique or selected.itemType.bUniquePerCategory then
        return
    end

    local transfer = {
        model = model,
        source = source,
        destination = destination,
        interaction = interaction,
        sourceId = source.InventoryId,
        destinationId = destination.InventoryId,
        subsystem = subsystem,
        key = key,
        id = selected.id,
        typeKey = selected.typeKey,
        itemType = selected.itemType,
    }
    transfer.before = snapshot(Inventory, transfer, sourceItems)
    if transfer.before and transfer.before.selectedCount > 0 then
        return transfer
    end
end

local function finish(Inventory, transfer, log)
    if not Inventory.isValid(transfer.model)
        or not Inventory.isValid(transfer.source) or not Inventory.isValid(transfer.destination)
        or not matches(transfer.source, transfer.model.Inventory)
        or not matches(transfer.destination, transfer.model.OtherInventory)
        or transfer.source.InventoryId ~= transfer.sourceId or transfer.destination.InventoryId ~= transfer.destinationId
        or not Inventory.isValid(transfer.subsystem) then
        return
    end

    local state = snapshot(Inventory, transfer)
    if not movedOne(transfer.before, state) then
        if not countsUnchanged(transfer.before, state) then
            log("Stack transfer stopped after an unexpected first inventory change.")
        end
        return
    end

    local moved = 1
    local destination = transfer.destination
    local subsystem = transfer.subsystem
    local usesStackSlots = Inventory.occupiedStackSlots(destination) ~= nil
    while state.selectedCount > 0
        and Inventory.isValid(transfer.source) and not transfer.source.bDespawned
        and transfer.source.InventoryId == transfer.sourceId
        and Inventory.isValid(destination) and not destination.bDespawned
        and destination.InventoryId == transfer.destinationId
        and Inventory.isValid(transfer.interaction) and transfer.interaction.InventoryInteractionEnabled
        and not destination:ItemIsFiltered(transfer.itemType)
        and (usesStackSlots or not subsystem:IsInventoryFull(transfer.destinationId)) do
        subsystem:MoveInventoryItem(transfer.id, transfer.sourceId, transfer.destinationId)
        local after = snapshot(Inventory, transfer)
        if not movedOne(state, after) then
            if not countsUnchanged(state, after) then
                log("Stack transfer stopped after an unexpected inventory change.")
            end
            break
        end
        moved = moved + 1
        state = after
    end
    log(("Moved %d of %d item(s) from the selected stack."):format(moved, transfer.before.selectedCount))
end

function StackTransfer.start(Inventory, log)
    local input = StaticFindObject(inputLibrary)
    if not Inventory.isValid(input) or not Inventory.isValid(StaticFindObject(transferFunction)) then
        error("The inventory transfer function or input library is unavailable.")
    end

    local pending
    local function before(context, moveAll)
        if pending then
            return
        end
        local ok, reason = pcall(function()
            if not input:ModifierKeysState_IsShiftDown(input:GetModifierKeysState()) then
                return
            end
            local transfer = capture(Inventory, context:get())
            if not transfer then
                return
            end
            -- A Shift gesture can only use the selected entry, including on a stock move-all action.
            if type(moveAll) == "boolean" then
                if moveAll then
                    return
                end
            elseif moveAll:get() then
                moveAll:set(false)
            end
            if transfer.before.selectedCount > 1 then
                pending = transfer
            end
        end)
        if not ok then
            log("Stack transfer could not start. " .. tostring(reason))
        end
    end

    local function after(context)
        if not pending or pending.queued or not matches(pending.model, context:get()) then
            return
        end
        local transfer = pending
        transfer.queued = true
        ExecuteInGameThread(function()
            local ok, reason = pcall(finish, Inventory, transfer, log)
            pending = nil
            if not ok then
                log("Stack transfer stopped. " .. tostring(reason))
            end
        end)
    end

    RegisterHook(transferFunction, before, after)
    log("Hold Shift during the normal locker transfer action to move the selected stack.")
end

return StackTransfer
