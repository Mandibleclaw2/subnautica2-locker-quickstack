local Stacking = {}

local function address(object)
    if object and object:IsValid() then
        return object:GetAddress()
    end
    return 0
end

function Stacking.start(scriptsPath, settings, Inventory, log)
    local library = scriptsPath .. "../native/stacking.dll"
    local configure, failure = package.loadlib(library, "lkq_configure")
    if not configure then
        log("Stacking could not load. " .. tostring(failure))
        return
    end
    local setItemLimit = assert(package.loadlib(library, "lkq_set_item_limit"))
    local resetItemLimits = assert(package.loadlib(library, "lkq_reset_item_limits"))
    local occupiedStackSlots = assert(package.loadlib(library, "lkq_occupied_stack_slots"))
    local status
    local pending = false
    local stopped = false

    local function refresh()
        pending = false
        local playerClass = address(StaticFindObject("/Script/Subnautica2.SN2PlayerCharacter"))
        local lockerClass = address(StaticFindObject("/Script/Subnautica2.SN2Locker"))
        if playerClass == 0 or lockerClass == 0 then
            return
        end

        local floatingClass = address(FindObject("BlueprintGeneratedClass", "BP_FloatingLocker_Carryable_C", 0, 0))
        local lockerSlots = settings.LockerStackSlotsEnabled and 1 or 0
        local backpackSlots = settings.BackpackStackSlotsEnabled and 1 or 0
        local inventoryUsables = settings.StackInventoryUsables and 1 or 0
        status = configure(settings.MaxStackSize, playerClass, lockerClass, floatingClass,
            lockerSlots, backpackSlots, inventoryUsables)
        if status ~= 1 then
            stopped = true
            log("Stacking could not activate for this game or UE4SS build. Status " .. tostring(status))
            return
        end

        if lockerSlots == 1 or backpackSlots == 1 then
            Inventory.readOccupiedStackSlots = occupiedStackSlots
        end

        local itemTypeClass = StaticFindObject("/Script/UWEInventory.UWEItemType")
        if not itemTypeClass or not itemTypeClass:IsValid() then
            return
        end
        resetItemLimits()
        for assetPath, limit in pairs(settings.StackLimits) do
            local asset = StaticFindObject(assetPath)
            if address(asset) ~= 0 and asset:IsA(itemTypeClass) then
                setItemLimit(asset:GetAddress(), limit)
            end
        end
    end

    local announced = false
    local function refreshOnGameThread()
        if stopped or pending then
            return
        end
        pending = true
        ExecuteInGameThread(function()
            local ok, reason = pcall(refresh)
            if not ok then
                pending = false
                stopped = true
                log("Stacking initialization stopped. " .. tostring(reason))
            elseif status == 1 and not announced then
                announced = true
                log(("Stacking enabled. Default limit is %d per eligible slot."):format(settings.MaxStackSize))
                if settings.LockerStackSlotsEnabled then
                    log("Locker capacity counts occupied stack slots.")
                end
                if settings.BackpackStackSlotsEnabled then
                    log("Backpack capacity counts occupied stack slots.")
                end
                if settings.StackInventoryUsables then
                    log("Stacking is enabled for eligible inventory-usable items.")
                end
            end
        end)
    end

    RegisterLoadMapPostHook(refreshOnGameThread)
    NotifyOnNewObject("/Script/UWECarryable.UWECarryableActorPowered", refreshOnGameThread)
    if next(settings.StackLimits) then
        NotifyOnNewObject("/Script/UWEInventory.UWEItemType", refreshOnGameThread)
    end
    refreshOnGameThread()
end

return Stacking
