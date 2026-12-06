local entryClass = "/Game/Blueprints/UI/HUD/Inventory/WBP_InventoryEntry.WBP_InventoryEntry_C"
local inventoryClass = "/Game/Blueprints/UI/HUD/Inventory/WBP_Inventory.WBP_Inventory_C"
local inventoryChanged = "/Script/Subnautica2.SN2InventoryViewModel:OnInventoryChanged"
local hooks, notifications, queued, messages = {}, {}, {}, {}
local nextAddress = 0
local inventoryWidgets = {}

local function object(fields)
    nextAddress = nextAddress + 1
    local address = nextAddress
    local result = fields or {}
    function result:IsValid() return true end
    function result:GetAddress() return address end
    return result
end

local function inventoryPanel()
    local panel = object({ children = {} })
    function panel:GetChildrenCount() return #self.children end
    function panel:GetChildAt(index) return self.children[index + 1] end
    return panel
end

local function entry(panel, inventory, id, count, visibility)
    local overlay = object()
    function overlay:AddChildToOverlay(badge)
        self.badge = badge
        return object({
            SetHorizontalAlignment = function() end,
            SetVerticalAlignment = function() end,
            SetPadding = function() end,
        })
    end
    local item = { InventoryId = inventory, ItemId = { InternalId = { A = id, B = 0, C = 0, D = 0 } }, Count = count }
    local widget = object({
        visibility = visibility or 0,
        RootOverlay = overlay,
        ViewModel = object({ GetInventoryItem = function() return item end }),
        GetParent = function() return panel end,
        GetVisibility = function(self) return self.visibility end,
        SetVisibility = function(self, value) self.visibility = value end,
    })
    panel.children[#panel.children + 1] = widget
    return widget
end

function StaticFindObject()
    return object()
end

function RegisterHook(path, callback, postCallback)
    hooks[path] = postCallback or callback
end

function NotifyOnNewObject(path, callback)
    notifications[path] = callback
end

function FindAllOf(class)
    if class == "WBP_Inventory_C" then
        return inventoryWidgets
    end
    return {}
end

function ExecuteInGameThread(callback)
    queued[#queued + 1] = callback
end

function FText(value)
    return value
end

function StaticConstructObject()
    return object({
        Font = {},
        SetFont = function() end,
        SetShadowOffset = function() end,
        SetShadowColorAndOpacity = function() end,
        SetText = function(self, value) self.text = value end,
        SetVisibility = function(self, value) self.visibility = value end,
    })
end

local function drainRefresh()
    assert(#queued == 1)
    table.remove(queued, 1)()
end

local function showEntries(...)
    for _, widget in ipairs({ ... }) do
        notifications[entryClass](widget)
        hooks[entryClass .. ":SetViewModel"]({ get = function() return widget end })
    end
    drainRefresh()
end

local counts = dofile(arg and arg[1] or "mods/LockerQuickstack/Scripts/stack_counts.lua")
local inventory = { occupiedStackSlots = function() end }
counts.start(inventory, function(message) messages[#messages + 1] = message end)
drainRefresh()

local locker, backpack = inventoryPanel(), inventoryPanel()
local stockHidden = entry(locker, 10, 5, 10, 2)
local head = entry(locker, 10, 5, 10)
local duplicate = entry(locker, 10, 5, 10)
local lastDuplicate = entry(locker, 10, 5, 10)
local otherStack = entry(locker, 10, 6, 2)
local separatePanel = entry(backpack, 13, 5, 2)
showEntries(lastDuplicate, duplicate, otherStack, head, stockHidden, separatePanel)

assert(stockHidden.visibility == 2 and stockHidden.RootOverlay.badge == nil)
assert(head.visibility == 0 and head.RootOverlay.badge.text == "10")
assert(duplicate.visibility == 1 and duplicate.RootOverlay.badge == nil)
assert(lastDuplicate.visibility == 1 and lastDuplicate.RootOverlay.badge == nil)
assert(otherStack.visibility == 0 and otherStack.RootOverlay.badge.text == "2")
assert(separatePanel.visibility == 0 and separatePanel.RootOverlay.badge.text == "2")

table.remove(locker.children, 2)
hooks[inventoryChanged]()
drainRefresh()
assert(duplicate.visibility == 0 and duplicate.RootOverlay.badge.text == "10")
assert(lastDuplicate.visibility == 1)
assert(#messages == 1 and messages[1]:find("Attached an inventory count label", 1, true))
-- Simulate a stock grid update restoring the duplicate before the next game tick.
lastDuplicate.visibility = 0
local lockerView = object({ Items = locker })
local slot = object({ SetPadding = function() end, SetVerticalAlignment = function() end })
local title = object()
function title:AddChildToHorizontalBox(text)
    assert(not self.counter)
    self.counter = text
    return slot
end
lockerView.TitleRoot = title

hooks[inventoryClass .. ":UpdateVisibleItems"]({ get = function() return lockerView end })
assert(lastDuplicate.visibility == 1 and #queued == 0)

local used, available = 35, true
local subsystem = object({
    IsInventoryValid = function(_, id) return id == 10 and available end,
    GetMaxItemsForInventory = function() return 35 end,
    NumItems = function() return used end,
})
lockerView.ViewModel = object({
    InventoryComponent = object({
        InventoryId = 10,
        GetInventorySubsystem = function() return subsystem end,
    }),
})
inventoryWidgets[1] = lockerView
hooks[inventoryClass .. ":SetViewModel"]()
drainRefresh()
assert(title.counter.text == "35 / 35" and title.counter.visibility == 3)

used = 32
hooks[inventoryChanged]()
drainRefresh()
assert(title.counter.text == "32 / 35")

available = false
hooks[inventoryChanged]()
drainRefresh()
assert(title.counter.visibility == 1)

available = true
hooks[inventoryChanged]()
drainRefresh()
assert(title.counter.text == "32 / 35" and title.counter.visibility == 3)

inventory.occupiedStackSlots = function(component)
    assert(component.InventoryId == 10)
    return 3
end
used = 14
hooks[inventoryChanged]()
drainRefresh()
assert(title.counter.text == "3 / 35")
inventory.occupiedStackSlots = function() return 0 end
hooks[inventoryChanged]()
drainRefresh()
assert(title.counter.text == "0 / 35")

return "Stack badges, immediate duplicate suppression, and capacity counters passed."
