local Quickstack = {}

local function isEligibleLocker(Inventory, locker, player, maxDistance)
    return Inventory.isValid(locker.actor)
        and locker.actor:HasAuthority()
        and Inventory.isValid(locker.inventory)
        and locker.inventory.InventoryId == locker.id
        and not locker.inventory.bDespawned
        and Inventory.isValid(locker.interaction)
        and locker.interaction.InventoryInteractionEnabled
        and (maxDistance == 0 or player:GetDistanceTo(locker.actor) <= maxDistance)
end

local function nearbyLockers(Inventory, player, sourceId, maxDistance)
    local world = player:GetWorld()
    if not Inventory.isValid(world) then
        return {}
    end
    local worldAddress = world:GetAddress()
    local lockers = {}
    local seen = { [sourceId] = true }
    for _, class in ipairs(Inventory.lockerClasses) do
        for _, actor in ipairs(FindAllOf(class.name) or {}) do
            if Inventory.isValid(actor) then
                local actorWorld = actor:GetWorld()
                local inventory = actor[class.inventory]
                if Inventory.isValid(actorWorld) and actorWorld:GetAddress() == worldAddress and Inventory.isValid(inventory) then
                    local locker = {
                        actor = actor,
                        inventory = inventory,
                        id = inventory.InventoryId,
                        interaction = actor[class.interaction],
                    }
                    if not seen[locker.id] and isEligibleLocker(Inventory, locker, player, maxDistance) then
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

function Quickstack.run(Inventory, maxDistanceMeters)
    local player = Inventory.localPlayer()
    if not player or not player:HasAuthority() then
        return 0, "Quickstack requires the local solo player or session host."
    end
    local inventory = player.InventoryComponent
    local sourceId = inventory.InventoryId
    local subsystem = inventory:GetInventorySubsystem()
    if not Inventory.isValid(subsystem) then
        return 0, "The player's inventory is unavailable."
    end
    local source = Inventory.read(subsystem, sourceId)
    if not source then
        return 0, "The player's inventory is unavailable."
    end

    local maxDistance = maxDistanceMeters * 100
    local lockers = nearbyLockers(Inventory, player, sourceId, maxDistance)
    local moved = 0
    for _, original in ipairs(source.entries) do
        for _, locker in ipairs(lockers) do
            local item = source.byId[original.key]
            if not item or item.typeKey ~= original.typeKey then
                break
            end
            if isEligibleLocker(Inventory, locker, player, maxDistance)
                and not locker.inventory:ItemIsFiltered(item.itemType)
                and (locker.inventory.bAllowMultipleUnique or not (item.itemType.bUnique or item.itemType.bUniquePerCategory))
                and not (item.hasAttributes and item.itemType.bNonSingleton) then
                local destination = Inventory.read(subsystem, locker.id)
                local typeKey = item.typeKey
                local usesStackSlots = Inventory.occupiedStackSlots(locker.inventory) ~= nil
                while item and destination and (destination.countByType[typeKey] or 0) > 0
                    and (usesStackSlots or not subsystem:IsInventoryFull(locker.id)) do
                    local sourceCount = source.countByType[typeKey]
                    local destinationCount = destination.countByType[typeKey]
                    local accepted = subsystem:MoveInventoryItem(item.id, sourceId, locker.id)
                    source = Inventory.read(subsystem, sourceId)
                    destination = Inventory.read(subsystem, locker.id)
                    if not source or not destination then
                        return moved, "Stopped because an inventory became unavailable after a move."
                    end

                    local debit = sourceCount - (source.countByType[typeKey] or 0)
                    local credit = (destination.countByType[typeKey] or 0) - destinationCount
                    if debit == 0 and credit == 0 and (usesStackSlots or accepted == false) then
                        break
                    end
                    if debit < 1 or debit > item.count or debit ~= credit then
                        return moved, "Stopped after an unexpected inventory change."
                    end
                    moved = moved + debit
                    item = source.byId[original.key]
                    if not isEligibleLocker(Inventory, locker, player, maxDistance) or (item and item.typeKey ~= typeKey) then
                        break
                    end
                end
            end
        end
    end
    return moved
end

return Quickstack
