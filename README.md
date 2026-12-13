# LockerQuickstack for Subnautica 2

LockerQuickstack adds configurable stacks, stack-based backpack and locker capacity, and nearby locker transfers to Subnautica 2. The Windows Steam build `0.2.0.1-141370` was tested in solo with wall and floating lockers, fish and Coral Mash, full lockers, and save and reload. Co-op is ready for testing in a disposable world.

## Install on Windows Steam

1. Close the game. In Steam, open Subnautica 2's **Properties**, select **Installed Files**, and choose **Browse**. From there, open `Subnautica2\Binaries\Win64`.
2. Download the pinned developer archive, `zDEV-UE4SS_v4.0.0.zip` (build `30afe5ff`), from the [UE4SS v4.0.0 release](https://github.com/UE4SS-RE/RE-UE4SS/releases/tag/v4.0.0). Extract it into `Win64` so `dwmapi.dll` is next to `Subnautica2-Win64-Shipping.exe` and `UE4SS.dll` is inside `ue4ss`.
3. In `Win64\ue4ss\UE4SS-settings.ini`, set `bUseUObjectArrayCache = false`.
4. Extract the `LockerQuickstack` folder from the mod release ZIP into `Win64\ue4ss\Mods`. The entry script should be at `Win64\ue4ss\Mods\LockerQuickstack\Scripts\main.lua`.
5. Add `LockerQuickstack : 1` to `Win64\ue4ss\Mods\mods.txt`, then start the game. In `Win64\ue4ss\UE4SS.log`, check for `[LockerQuickstack] Stacking enabled`.

The release ZIP enables the stacking options with a limit of **2** per eligible stack. Use the same release and settings on both PCs when testing co-op.

## Quickstack

Press **Z** during play. The mod looks for loaded wall and floating lockers that already contain the same item type, starting with the closest. It uses the game's inventory move operation and fills compatible stacks or free slots as capacity allows. Items that cannot fit stay in your backpack. Floating lockers use their cargo inventory.

In solo play and on the co-op host, quickstack moves items immediately. A co-op guest sends one normal transfer request at a time and waits for both inventories to update before sending another. If the inventories stop updating during a move, check both counts before pressing the hotkey again. Guest quickstack needs a live co-op test.

## Stacking

Stacking supports the project’s UE4SS `4.0.0-DEV` build `30afe5ff` and Steam game builds `0.2.0.1-141370` and `0.2.0.2-142521`. The native module checks the game build and the inventory functions before activating. It covers the player backpack and supported locker cargo inventories. It groups eligible plain inventory items. Enable inventory-usable stacking for matching foods, fish, and other eligible usable items. Tools, unique items, and items with captured attributes retain their native handling.

A lower limit applies to new additions. Existing above-limit stacks retain their contents and stop growing under the new limit. With stack slots enabled for an inventory, each stored stack or single item uses one slot. A locker with every slot occupied can still accept items into a compatible stack that has room.

Inventory and locker slots show a number when the entry holds more than one unit. The inventory header shows used capacity and the limit, measured in slots for lockers and the backpack when their respective options are enabled. Other inventories count individual items.

With stacking enabled, use the normal backpack–locker transfer click to move one item. Hold **Shift** during that click to move as much of the selected stack as fits. Any remaining units stay in their original stack. Shift transfer currently requires the local solo player or session host.

## Settings

Edit [`mods/LockerQuickstack/config/settings.ini`](mods/LockerQuickstack/config/settings.ini) in the source checkout or `Win64\ue4ss\Mods\LockerQuickstack\config\settings.ini` in an installed copy. Edit while the game is closed. The table shows fallback values for settings omitted from the file.

| Option | Default | Effect |
| --- | --- | --- |
| `QuickStackEnabled` | `true` | Enables the quickstack hotkey. Set to `false` to disable it. |
| `MaxLockerDistanceMeters` | `15` | Maximum distance to a matching locker. Set to `0` to include all eligible loaded lockers. |
| `StackingEnabled` | `false` | Enables the stacking module when set to `true`. |
| `LockerStackSlotsEnabled` | `false` | Counts stored stacks as slots in supported lockers when stacking is enabled. |
| `BackpackStackSlotsEnabled` | `false` | Counts stored stacks as slots in the backpack when stacking is enabled. |
| `StackInventoryUsables` | `false` | Lets eligible items usable from inventory join matching stacks. |
| `MaxStackSize` | `2` | Sets the default number of units per eligible slot while stacking is enabled. |

For example, you can set quickstack's range to 8 meters and configure a stack limit of 999:

```ini
[Settings]
QuickStackEnabled = true
MaxLockerDistanceMeters = 8
StackingEnabled = true
MaxStackSize = 999
```

Set `QuickStackEnabled = false` or `StackingEnabled = false` to disable the corresponding feature. See [configuration details](CONFIGURATION.md) for per-item entries and accepted values.
