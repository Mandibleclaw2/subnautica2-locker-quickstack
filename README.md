# LockerQuickstack for Subnautica 2

LockerQuickstack is a clean-room UE4SS mod for moving matching items into nearby lockers and setting stack limits for eligible items. Quickstack and the stored cap of two units per stack were verified in a disposable solo world on Subnautica 2 build `0.2.0.1-141370`.

## Quickstack

Press **Ctrl+Alt+Q** during play. The mod looks for loaded wall and floating lockers that already contain the same item type, starting with the closest. It uses the game's inventory move operation and stops filling a locker when the game reports it is full. Items that cannot fit stay in your backpack. Floating lockers use their cargo inventory.

The current hotkey runs for the local solo player or listen-server host. Co-op host behavior still needs a multiplayer test.

## Stacking

Stacking supports the project’s UE4SS `4.0.0-DEV` build `30afe5ff` and Steam game build `0.2.0.1-141370`. The native module checks the game build and the inventory functions before activating. It covers the player backpack and supported locker cargo inventories. It groups eligible plain inventory items. Tools, unique items, and items with captured attributes retain their native handling.

A lower limit applies to new additions. Existing above-limit stacks retain their contents and stop growing under the new limit. The game's total item limit still applies to each inventory. Grouping items into stacks frees up space in the grid, while the inventory can still be full at its original item total. Stacking starts disabled in the supplied config while live validation is pending.

Inventory and locker slots show a number when the entry holds more than one unit. The inventory header shows total items used and maximum capacity, including all units inside stacks.

With stacking enabled, use the normal backpack–locker transfer click to move one item. Hold **Shift** during that click to move as much of the selected stack as fits. Any remaining units stay in their original stack. Shift transfer currently requires the local solo player or session host.

## Settings

Edit [`mods/LockerQuickstack/config/settings.ini`](mods/LockerQuickstack/config/settings.ini) while the game is closed. Restart the game to apply your changes.

| Option | Default | Effect |
| --- | --- | --- |
| `QuickStackEnabled` | `true` | Enables the quickstack hotkey. Set to `false` to disable it. |
| `MaxLockerDistanceMeters` | `15` | Maximum distance to a matching locker. Set to `0` to include all eligible loaded lockers. |
| `StackingEnabled` | `false` | Enables the stacking module when set to `true`. |
| `MaxStackSize` | `99` | Sets the default number of units per eligible slot while stacking is enabled. |

For example, you can set quickstack's range to 8 meters and configure a stack limit of 999:

```ini
[Settings]
QuickStackEnabled = true
MaxLockerDistanceMeters = 8
StackingEnabled = true
MaxStackSize = 999
```

Set `QuickStackEnabled = false` or `StackingEnabled = false` to disable the corresponding feature. See [configuration details](CONFIGURATION.md) for per-item entries and accepted values.
