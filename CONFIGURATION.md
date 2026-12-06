# Configuration reference

Edit [`mods/LockerQuickstack/config/settings.ini`](mods/LockerQuickstack/config/settings.ini) while the game is closed. The mod reads it when UE4SS starts. See the [README](README.md) for the options and examples.

Use `true` or `false` for switches. Distance takes a whole number in meters and accepts zero for unlimited range among loaded lockers. Stack limits take positive whole numbers. Missing settings use defaults. Invalid entries are logged and ignored. Lines starting with `#` or `;` are comments.

`MaxStackSize` is the ceiling for an individual stack. With stacking enabled, set `LockerStackSlotsEnabled = true` to count each stored stack or single item as one locker slot. The original number of slots still applies, and partially filled stacks can accept matching items when every slot is in use. Set `BackpackStackSlotsEnabled = true` to apply the same rule to the backpack.

Set `StackInventoryUsables = true` to stack eligible items usable from inventory, including fish and food. Matching item types join stacks when picked up, crafted, or transferred into an inventory. Existing separate entries keep their quantities and can merge on transfer.

The `[StackLimits]` section contains per-item overrides for the stacking feature. Each key is an exact item asset object path, matched case-insensitively. Replace the illustrative path below with an eligible item's actual asset path. Each entry overrides `MaxStackSize` for that item while stacking is enabled.

```ini
[StackLimits]
/Game/Example/DA_Resource.DA_Resource = 99
```
