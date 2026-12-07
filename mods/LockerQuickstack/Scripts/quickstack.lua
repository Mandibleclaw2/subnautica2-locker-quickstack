local Quickstack = {}

local receiptPollMilliseconds = 75
local receiptPollLimit = 48

local function isEligibleLocker(Inventory, locker, player, maxDistance, requireAuthority)
    return Inventory.isValid(locker.actor)
        and (not requireAuthority or locker.actor:HasAuthority())
        and Inventory.isValid(locker.inventory)
        and locker.inventory.InventoryId == locker.id
        and not locker.inventory.bDespawned
        and Inventory.isValid(locker.interaction)
        and locker.interaction.InventoryInteractionEnabled
        and (maxDistance == 0 or player:GetDistanceTo(locker.actor) <= maxDistance)
end

local function nearbyLockers(Inventory, player, sourceId, maxDistance, requireAuthority)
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
                    if not seen[locker.id] and isEligibleLocker(Inventory, locker, player, maxDistance, requireAuthority) then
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

local function acceptsItem(locker, item)
    return not locker.inventory:ItemIsFiltered(item.itemType)
        and (locker.inventory.bAllowMultipleUnique or not (item.itemType.bUnique or item.itemType.bUniquePerCategory))
        and not (item.hasAttributes and item.itemType.bNonSingleton)
end

local function runGuest(Inventory, player, subsystem, original, lockers, maxDistance, complete)
    local inventory = player.InventoryComponent
    local sourceId = inventory.InventoryId
    local worldAddress = player:GetWorld():GetAddress()
    local entryIndex, lockerIndex = 1, 1
    local moved = 0
    local request

    local function sourceAvailable()
        if not Inventory.isValid(player) or not player:IsLocallyControlled()
            or not Inventory.isValid(inventory) or inventory.bDespawned or inventory.InventoryId ~= sourceId
            or not Inventory.isValid(subsystem) then
            return false
        end
        local world = player:GetWorld()
        local backpack = player.InventoryComponent
        return Inventory.isValid(world) and world:GetAddress() == worldAddress
            and Inventory.isValid(backpack) and backpack:GetAddress() == inventory:GetAddress()
    end

    local function schedule(callback)
        ExecuteInGameThreadWithDelay(receiptPollMilliseconds, function()
            local ok, reason = pcall(callback)
            if not ok then
                complete(moved, "Guest quickstack stopped. " .. tostring(reason))
            end
        end)
    end

    local sendNext
    local function checkReceipt()
        if not sourceAvailable() then
            return complete(moved, "Stopped because the player's inventory changed.")
        end
        local source = Inventory.read(subsystem, sourceId)
        local destination = Inventory.read(subsystem, request.destinationId)
        if not source or not destination then
            return complete(moved, "Stopped because an inventory became unavailable.")
        end

        local current = source.byId[request.key]
        if current and current.typeKey ~= request.typeKey then
            return complete(moved, "Stopped after an unexpected inventory change.")
        end
        local selectedDebit = request.itemCount - (current and current.count or 0)
        local debit = request.sourceCount - (source.countByType[request.typeKey] or 0)
        local credit = (destination.countByType[request.typeKey] or 0) - request.destinationCount
        if debit ~= selectedDebit or debit < 0 or debit > 1 or credit < 0 or credit > 1 then
            return complete(moved, "Stopped after an unexpected inventory change.")
        end
        if debit == 1 and credit == 1 then
            moved = moved + 1
            request = nil
            return sendNext()
        end

        request.polls = request.polls + 1
        if request.polls >= receiptPollLimit then
            return complete(moved, "The host did not confirm the last transfer. Check both inventories before trying again.")
        end
        schedule(checkReceipt)
    end

    function sendNext()
        if not sourceAvailable() then
            return complete(moved, "Stopped because the player's inventory changed.")
        end
        local source = Inventory.read(subsystem, sourceId)
        if not source then
            return complete(moved, "The player's inventory is unavailable.")
        end
        while entryIndex <= #original.entries do
            local entry = original.entries[entryIndex]
            local item = source.byId[entry.key]
            local locker = lockers[lockerIndex]
            if item and item.typeKey == entry.typeKey and locker then
                if isEligibleLocker(Inventory, locker, player, maxDistance, false) and acceptsItem(locker, item) then
                    local destination = Inventory.read(subsystem, locker.id)
                    local existing = destination and (destination.countByType[item.typeKey] or 0)
                    if existing and existing > 0
                        and (not item.hasAttributes or not subsystem:IsInventoryFull(locker.id))
                        and locker.inventory:CanPickupItemTypeWithQuantity(item.itemType, {}, 1) then
                        request = {
                            key = item.key,
                            typeKey = item.typeKey,
                            itemCount = item.count,
                            sourceCount = source.countByType[item.typeKey],
                            destinationId = locker.id,
                            destinationCount = existing,
                            polls = 0,
                        }
                        -- This is the normal inventory screen transfer on the guest's own component.
                        inventory:MoveInventoryItem(locker.inventory, item.id, inventory)
                        schedule(checkReceipt)
                        return
                    end
                end
                lockerIndex = lockerIndex + 1
            else
                entryIndex, lockerIndex = entryIndex + 1, 1
            end
        end
        complete(moved)
    end

    sendNext()
end

function Quickstack.start(Inventory, maxDistanceMeters, complete)
    local player = Inventory.localPlayer()
    if not player then
        return complete(0, "The local player is unavailable.")
    end
    local inventory = player.InventoryComponent
    local sourceId = inventory.InventoryId
    local subsystem = inventory:GetInventorySubsystem()
    if not Inventory.isValid(subsystem) then
        return complete(0, "The player's inventory is unavailable.")
    end
    local source = Inventory.read(subsystem, sourceId)
    if not source then
        return complete(0, "The player's inventory is unavailable.")
    end

    local maxDistance = maxDistanceMeters * 100
    local world = player:GetWorld()
    if not Inventory.isValid(world) then
        return complete(0, "No world is available.")
    end
    local authority = player:HasAuthority()
    local lockers = nearbyLockers(Inventory, player, sourceId, maxDistance, authority)
    if not authority then
        return runGuest(Inventory, player, subsystem, source, lockers, maxDistance, complete)
    end
    local moved = 0
    for _, original in ipairs(source.entries) do
        for _, locker in ipairs(lockers) do
            local item = source.byId[original.key]
            if not item or item.typeKey ~= original.typeKey then
                break
            end
            if isEligibleLocker(Inventory, locker, player, maxDistance, true) and acceptsItem(locker, item) then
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
                        return complete(moved, "Stopped because an inventory became unavailable after a move.")
                    end

                    local debit = sourceCount - (source.countByType[typeKey] or 0)
                    local credit = (destination.countByType[typeKey] or 0) - destinationCount
                    if debit == 0 and credit == 0 and (usesStackSlots or accepted == false) then
                        break
                    end
                    if debit < 1 or debit > item.count or debit ~= credit then
                        return complete(moved, "Stopped after an unexpected inventory change.")
                    end
                    moved = moved + debit
                    item = source.byId[original.key]
                    if not isEligibleLocker(Inventory, locker, player, maxDistance, true) or (item and item.typeKey ~= typeKey) then
                        break
                    end
                end
            end
        end
    end
    complete(moved)
end

return Quickstack
