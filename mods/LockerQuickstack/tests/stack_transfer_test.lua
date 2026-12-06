local directory = assert(debug.getinfo(1, "S").source:match("^@(.+[/\\])[^/\\]+$"))
local Inventory = dofile(directory .. "../Scripts/inventory.lua")
local StackTransfer = dofile(directory .. "../Scripts/stack_transfer.lua")
local before, after
local queued, actors, messages, shifted
local address = 0

local function object(fields)
    local result = fields or {}
    address = address + 1
    local identity = address
    function result:IsValid() return true end
    function result:GetAddress() return identity end
    return result
end

local function wrapper(value)
    return {
        get = function() return value end,
        set = function(_, newValue) value = newValue end,
    }
end

function FindAllOf(class)
    return actors[class]
end

function StaticFindObject()
    return object({
        GetModifierKeysState = function() return { shift = shifted } end,
        ModifierKeysState_IsShiftDown = function(_, state) return state.shift end,
    })
end

function RegisterHook(_, onBefore, onAfter)
    before, after = onBefore, onAfter
end

function ExecuteInGameThread(callback)
    assert(not queued)
    queued = callback
end

local function fixture(options)
    local itemType = object()
    local source = object({ InventoryId = 1 })
    local destination = object({ InventoryId = 2 })
    function destination:ItemIsFiltered() return false end

    local player = object({
        InventoryComponent = options.toLocker and source or destination,
        HasAuthority = function() return not options.remote end,
    })
    local lockerInventory = options.toLocker and destination or source
    local locker = object({
        Inventory = lockerInventory,
        InventoryInteraction = object({ InventoryInteractionEnabled = true }),
        HasAuthority = function() return true end,
    })
    function lockerInventory:GetOwner() return locker end
    actors = {
        PlayerController = { object({ Pawn = player, IsLocalPlayerController = function() return true end }) },
        SN2Locker = options.unsupported and {} or { locker },
    }

    local function item(id, inventoryId, count)
        return {
            ItemId = { InternalId = { A = id, B = 0, C = 0, D = 0 } },
            InventoryId = inventoryId,
            ItemType = itemType,
            Count = count,
            Attributes = { GetArrayNum = function() return 0 end },
        }
    end
    local selected = item(10, 1, options.selectedCount or 4)
    local sibling = item(11, 1, 3)
    local received = item(12, 2, 1)
    local storage = object({ ItemsContainer = { Items = {} } })
    function storage.ItemsContainer.Items:ForEach(callback)
        for index, entry in ipairs({ selected, sibling, received }) do
            callback(index, wrapper(entry))
        end
    end

    local moves = 0
    local subsystem = object()
    function subsystem:IsInventoryValid() return true end
    function subsystem:FindStorageActorForInventory() return storage end
    function subsystem:IsInventoryFull() return received.Count >= (options.capacity or 20) end
    local function canMove()
        if options.stackSlots then
            return received.Count < options.stackLimit
        end
        return not subsystem:IsInventoryFull()
    end
    if options.stackSlots then
        Inventory.readOccupiedStackSlots = function(address)
            if address == lockerInventory:GetAddress() then
                return 1
            end
        end
    end
    function subsystem:MoveInventoryItem(id, sourceId, destinationId)
        assert(sourceId == 1 and destinationId == 2)
        assert(id.InternalId.A == selected.ItemId.InternalId.A)
        moves = moves + 1
        if canMove() and not options.rejectExtra then
            selected.Count = selected.Count - 1
            received.Count = received.Count + (options.badCredit and 2 or 1)
        end
    end
    function player.InventoryComponent:GetInventorySubsystem() return subsystem end

    local context = wrapper(object({
        Inventory = source,
        OtherInventory = destination,
        GetInventoryItem = function() return selected end,
    }))
    queued, messages, shifted = nil, {}, options.shifted
    StackTransfer.start(Inventory, function(message) messages[#messages + 1] = message end)
    local moveAll = wrapper(options.moveAll or false)
    before(context, moveAll)
    if canMove() and not options.rejectFirst then
        selected.Count = selected.Count - 1
        received.Count = received.Count + 1
        if moveAll:get() then
            sibling.Count = sibling.Count - 1
            received.Count = received.Count + 1
        end
    end
    after(context)
    if queued then
        queued()
    end
    Inventory.readOccupiedStackSlots = nil
    return selected.Count, sibling.Count, received.Count, moves, moveAll:get()
end

local function check(options, expected)
    local actual = table.pack(fixture(options))
    for index, value in ipairs(expected) do
        assert(actual[index] == value, ("result %d: expected %s, got %s"):format(index, tostring(value), tostring(actual[index])))
    end
end

check({}, { 3, 3, 2, 0, false })
check({ moveAll = true }, { 3, 2, 3, 0, true })
check({ shifted = true }, { 0, 3, 5, 3, false })
check({ shifted = true, toLocker = true, moveAll = true }, { 0, 3, 5, 3, false })
check({ shifted = true, selectedCount = 1, moveAll = true }, { 0, 3, 2, 0, false })
check({ shifted = true, capacity = 3 }, { 2, 3, 3, 1, false })
check({ shifted = true, capacity = 1 }, { 4, 3, 1, 0, false })
check({ shifted = true, toLocker = true, stackSlots = true, capacity = 1, stackLimit = 3 }, { 2, 3, 3, 2, false })
check({ shifted = true, rejectFirst = true }, { 4, 3, 1, 0, false })
check({ shifted = true, rejectExtra = true }, { 3, 3, 2, 1, false })
check({ shifted = true, badCredit = true }, { 2, 3, 4, 1, false })
assert(messages[2]:find("unexpected inventory change", 1, true))
check({ shifted = true, remote = true }, { 3, 3, 2, 0, false })
check({ shifted = true, unsupported = true }, { 3, 3, 2, 0, false })
print("Stack transfer tests passed")
