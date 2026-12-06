local Quickstack = {}

local lockerClasses = {
    { name = "SN2Locker", inventory = "Inventory", interaction = "InventoryInteraction" },
    { name = "BP_FloatingLocker_Carryable_C", inventory = "UWEInventory", interaction = "UWEInventoryInteraction" },
}

local function isValid(object)
    return object ~= nil and object:IsValid()
end

local function localPlayer()
    for _, controller in ipairs(FindAllOf("PlayerController") or {}) do
        if isValid(controller) and controller:IsLocalPlayerController() then
            local pawn = controller.Pawn
            if isValid(pawn) and isValid(pawn.InventoryComponent) then
                return pawn
            end
        end
    end
end

local function guidKey(guid)
    return ("%08x:%08x:%08x:%08x"):format(guid.A, guid.B, guid.C, guid.D)
end

local function readInventory(subsystem, inventoryId)
    if not subsystem:IsInventoryValid(inventoryId) then
        return nil
    end
    local storage = subsystem:FindStorageActorForInventory(inventoryId)
    if not isValid(storage) then
        return nil
    end

    local snapshot = { entries = {}, byId = {}, countByType = {} }
    storage.ItemsContainer.Items:ForEach(function(_, wrapped)
        local entry = wrapped:get()
        if entry.InventoryId ~= inventoryId or entry.Count < 1 or not isValid(entry.ItemType) then
            return
        end
        local guid = entry.ItemId.InternalId
        local key = guidKey(guid)
        local itemType = entry.ItemType
        local typeKey = itemType:GetAddress()
        local item = {
            key = key,
            id = { InternalId = { A = guid.A, B = guid.B, C = guid.C, D = guid.D } },
            itemType = itemType,
            typeKey = typeKey,
            count = entry.Count,
            hasAttributes = entry.Attributes:GetArrayNum() > 0,
        }
        snapshot.entries[#snapshot.entries + 1] = item
        snapshot.byId[key] = item
        snapshot.countByType[typeKey] = (snapshot.countByType[typeKey] or 0) + item.count
    end)
    return snapshot
end

local function isEligibleLocker(locker, player, maxDistance)
    return isValid(locker.actor)
        and locker.actor:HasAuthority()
        and isValid(locker.inventory)
        and locker.inventory.InventoryId == locker.id
        and not locker.inventory.bDespawned
        and isValid(locker.interaction)
        and locker.interaction.InventoryInteractionEnabled
        and (maxDistance == 0 or player:GetDistanceTo(locker.actor) <= maxDistance)
end

local function nearbyLockers(player, sourceId, maxDistance)
    local world = player:GetWorld()
    if not isValid(world) then
        return {}
    end
    local worldAddress = world:GetAddress()
    local lockers = {}
    local seen = { [sourceId] = true }
    for _, class in ipairs(lockerClasses) do
        for _, actor in ipairs(FindAllOf(class.name) or {}) do
            if isValid(actor) then
                local actorWorld = actor:GetWorld()
                local inventory = actor[class.inventory]
                if isValid(actorWorld) and actorWorld:GetAddress() == worldAddress and isValid(inventory) then
                    local locker = {
                        actor = actor,
                        inventory = inventory,
                        id = inventory.InventoryId,
                        interaction = actor[class.interaction],
                    }
                    if not seen[locker.id] and isEligibleLocker(locker, player, maxDistance) then
                        locker.distance = player:GetDistanceTo(actor)
                        lockers[#lockers + 1] = locker
                        seen[locker.id] = true
                    end
                end
            end
        end
    end
    table.sort(lockers, function(a, b)
        if a.distance == b.distance then
            return a.id < b.id
        end
        return a.distance < b.distance
    end)
    return lockers
end

function Quickstack.run(maxDistanceMeters)
    local player = localPlayer()
    if not player or not player:HasAuthority() then
        return 0, "Quickstack requires the local solo player or session host."
    end
    local inventory = player.InventoryComponent
    local sourceId = inventory.InventoryId
    local subsystem = inventory:GetInventorySubsystem()
    if not isValid(subsystem) then
        return 0, "The player's inventory is unavailable."
    end
    local source = readInventory(subsystem, sourceId)
    if not source then
        return 0, "The player's inventory is unavailable."
    end

    local maxDistance = maxDistanceMeters * 100
    local lockers = nearbyLockers(player, sourceId, maxDistance)
    local moved = 0
    for _, original in ipairs(source.entries) do
        for _, locker in ipairs(lockers) do
            local item = source.byId[original.key]
            if not item or item.typeKey ~= original.typeKey then
                break
            end
            if isEligibleLocker(locker, player, maxDistance)
                and not locker.inventory:ItemIsFiltered(item.itemType)
                and (locker.inventory.bAllowMultipleUnique or not (item.itemType.bUnique or item.itemType.bUniquePerCategory))
                and not (item.hasAttributes and item.itemType.bNonSingleton) then
                local destination = readInventory(subsystem, locker.id)
                local typeKey = item.typeKey
                while item and destination and (destination.countByType[typeKey] or 0) > 0
                    and not subsystem:IsInventoryFull(locker.id) do
                    local sourceCount = source.countByType[typeKey]
                    local destinationCount = destination.countByType[typeKey]
                    local accepted = subsystem:MoveInventoryItem(item.id, sourceId, locker.id)
                    source = readInventory(subsystem, sourceId)
                    destination = readInventory(subsystem, locker.id)
                    if not source or not destination then
                        return moved, "Stopped because an inventory became unavailable after a move."
                    end

                    local debit = sourceCount - (source.countByType[typeKey] or 0)
                    local credit = (destination.countByType[typeKey] or 0) - destinationCount
                    if debit == 0 and credit == 0 and accepted == false then
                        break
                    end
                    if debit < 1 or debit > item.count or debit ~= credit then
                        return moved, "Stopped after an unexpected inventory change."
                    end
                    moved = moved + debit
                    item = source.byId[original.key]
                    if not isEligibleLocker(locker, player, maxDistance) or (item and item.typeKey ~= typeKey) then
                        break
                    end
                end
            end
        end
    end
    return moved
end

return Quickstack
