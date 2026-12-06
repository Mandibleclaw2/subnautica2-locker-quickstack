local Inventory = {}

Inventory.lockerClasses = {
    { name = "SN2Locker", inventory = "Inventory", interaction = "InventoryInteraction" },
    { name = "BP_FloatingLocker_Carryable_C", inventory = "UWEInventory", interaction = "UWEInventoryInteraction" },
}

function Inventory.isValid(object)
    return object ~= nil and object:IsValid()
end

function Inventory.localPlayer()
    for _, controller in ipairs(FindAllOf("PlayerController") or {}) do
        if Inventory.isValid(controller) and controller:IsLocalPlayerController() then
            local pawn = controller.Pawn
            if Inventory.isValid(pawn) and Inventory.isValid(pawn.InventoryComponent) then
                return pawn
            end
        end
    end
end

function Inventory.guidKey(guid)
    return ("%08x:%08x:%08x:%08x"):format(guid.A, guid.B, guid.C, guid.D)
end

function Inventory.read(subsystem, inventoryId)
    if not subsystem:IsInventoryValid(inventoryId) then
        return nil
    end
    local storage = subsystem:FindStorageActorForInventory(inventoryId)
    if not Inventory.isValid(storage) then
        return nil
    end

    local snapshot = { entries = {}, byId = {}, countByType = {} }
    storage.ItemsContainer.Items:ForEach(function(_, wrapped)
        local entry = wrapped:get()
        if entry.InventoryId ~= inventoryId or entry.Count < 1 or not Inventory.isValid(entry.ItemType) then
            return
        end
        local guid = entry.ItemId.InternalId
        local key = Inventory.guidKey(guid)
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

function Inventory.occupiedStackSlots(component)
    if Inventory.readOccupiedStackSlots and Inventory.isValid(component) and not component.bDespawned then
        return Inventory.readOccupiedStackSlots(component:GetAddress())
    end
end

return Inventory
