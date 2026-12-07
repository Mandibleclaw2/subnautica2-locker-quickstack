local directory = assert(debug.getinfo(1, "S").source:match("^@(.+[/\\])[^/\\]+$"))
local Quickstack = dofile(directory .. "../Scripts/quickstack.lua")
local callbacks, actors
local nextAddress = 0

local function object(fields)
    nextAddress = nextAddress + 1
    local address = nextAddress
    local result = fields or {}
    function result:IsValid() return true end
    function result:GetAddress() return address end
    return result
end

function FindAllOf()
    return actors
end

function ExecuteInGameThreadWithDelay(delay, callback)
    assert(delay > 0 and #callbacks == 0)
    callbacks[1] = callback
end

local function poll()
    assert(#callbacks == 1)
    table.remove(callbacks, 1)()
end

local function fixture(host)
    callbacks, actors = {}, {}
    local state = {
        counts = { [1] = 3, [2] = 1, [3] = 1, [4] = 1 },
        capacity = { [2] = 2, [3] = 3, [4] = 6 },
        requests = {},
        hostMoves = 0,
        connected = true,
    }
    local material = object()
    local typeKey = material:GetAddress()
    local world = object()
    local subsystem = object()
    function subsystem:IsInventoryFull(id)
        return state.counts[id] >= state.capacity[id]
    end
    function subsystem:MoveInventoryItem(id, from, to)
        assert(host and from == 1 and id.InternalId.A == 1)
        state.hostMoves = state.hostMoves + 1
        state.counts[from] = state.counts[from] - 1
        state.counts[to] = state.counts[to] + 1
        return true
    end

    local inventory = object({ InventoryId = 1 })
    function inventory:GetInventorySubsystem() return subsystem end
    function inventory:MoveInventoryItem(to, id, from)
        assert(not host and from == self and id.InternalId.A == 1)
        assert(state.pending == nil)
        state.requests[#state.requests + 1] = to.InventoryId
        state.pending = to.InventoryId
    end
    for _, id in ipairs({ 2, 3, 4 }) do
        local locker = object({
            distance = id == 4 and 1600 or id * 100,
            HasAuthority = function() return host end,
            GetWorld = function() return world end,
            Interaction = object({ InventoryInteractionEnabled = true }),
        })
        locker.Inventory = object({
            InventoryId = id,
            ItemIsFiltered = function() return false end,
            CanPickupItemTypeWithQuantity = function(_, itemType, reason, quantity)
                assert(itemType == material and type(reason) == "table" and quantity == 1)
                return not subsystem:IsInventoryFull(id)
            end,
        })
        actors[#actors + 1] = locker
    end

    local player = object({
        InventoryComponent = inventory,
        HasAuthority = function() return host end,
        IsLocallyControlled = function() return state.connected end,
        GetWorld = function() return world end,
        GetDistanceTo = function(_, actor) return actor.distance end,
    })
    local Inventory = {
        lockerClasses = { { name = "SN2Locker", inventory = "Inventory", interaction = "Interaction" } },
        isValid = function(value) return value and value:IsValid() end,
        localPlayer = function() return player end,
        occupiedStackSlots = function() return nil end,
        read = function(_, id)
            local count = state.counts[id]
            local entries, byId = {}, {}
            if count > 0 then
                local entry = {
                    count = count,
                    itemType = material,
                    typeKey = typeKey,
                    key = "item" .. id,
                    id = { InternalId = { A = id } },
                }
                entries[1], byId[entry.key] = entry, entry
            end
            return { entries = entries, byId = byId, countByType = { [typeKey] = count } }
        end,
    }
    function state:acknowledge()
        assert(self.pending)
        self.counts[1] = self.counts[1] - 1
        self.counts[self.pending] = self.counts[self.pending] + 1
        self.pending = nil
    end
    function state:start()
        Quickstack.start(Inventory, 15, function(moved, reason)
            assert(self.moved == nil)
            self.moved, self.reason = moved, reason
        end)
    end
    return state
end

local host = fixture(true)
host:start()
assert(host.moved == 3 and host.hostMoves == 3 and #host.requests == 0 and #callbacks == 0)
assert(host.counts[2] == 2 and host.counts[3] == 3 and host.counts[4] == 1)

local guest = fixture(false)
guest:start()
assert(#guest.requests == 1 and guest.requests[1] == 2 and guest.counts[1] == 3)
poll()
assert(#guest.requests == 1 and guest.moved == nil)
guest.counts[1] = 2
poll()
assert(#guest.requests == 1 and guest.moved == nil)
guest.counts[2], guest.pending = 2, nil
poll()
assert(#guest.requests == 2 and guest.requests[2] == 3)
guest:acknowledge()
poll()
assert(#guest.requests == 3 and guest.requests[3] == 3)
guest:acknowledge()
poll()
assert(guest.moved == 3 and guest.hostMoves == 0 and #callbacks == 0)
assert(guest.counts[1] == 0 and guest.counts[2] == 2 and guest.counts[3] == 3 and guest.counts[4] == 1)

local noReply = fixture(false)
noReply:start()
for _ = 1, 100 do
    if #callbacks == 0 then break end
    poll()
end
assert(noReply.moved == 0 and noReply.reason:find("did not confirm", 1, true))
assert(#noReply.requests == 1 and #callbacks == 0)

local disconnected = fixture(false)
disconnected:start()
disconnected.connected = false
poll()
assert(disconnected.moved == 0 and #disconnected.requests == 1 and #callbacks == 0)

local unexpected = fixture(false)
unexpected:start()
unexpected.counts[1] = 1
poll()
assert(unexpected.moved == 0 and unexpected.reason:find("unexpected", 1, true))
assert(#unexpected.requests == 1 and #callbacks == 0)

return "Host quickstack and guest transfer ordering, capacity, timeout, disconnect, and quantity checks passed."
