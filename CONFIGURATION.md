# Configuration

Edit `mods/LockerQuickstack/config/settings.ini` while the game is closed, then start the game for the changes to take effect. The current file documents the planned options. Settings are placeholders until the mod implements them.

## Planned options

- `StackingEnabled = true` enables configurable item stacks. Set to `false` to disable this feature.
- `MaxStackSize = 99` sets the maximum number of compatible items per slot. You can change `99` to `999` after that limit is implemented and tested.
- `QuickStackEnabled = true` enables transfers into matching lockers. Set to `false` to disable quickstack.
- `MaxLockerDistanceMeters = 15` sets the maximum range for eligible lockers. Use `0` for no distance limit among lockers the game has loaded, if supported by the final implementation.

Use `true` or `false` for feature switches and whole numbers for the numeric settings. Keep each setting on its own line. If a setting is missing or invalid, the finished mod should use its documented default.

## Example

```ini
StackingEnabled = true
MaxStackSize = 99
QuickStackEnabled = true
MaxLockerDistanceMeters = 15
```

## Important

These entries describe the intended configuration. The prototype does not currently read them or apply these features. Values above normal game limits may cause inventory or multiplayer problems until verified. Back up saves before trying development builds.
