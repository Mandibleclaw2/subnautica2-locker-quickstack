# Subnautica 2 Multiplayer Inventory Mod

Independent UE4SS Lua mod project. Clean-room implementation with no copied code or assets from other mods.

## Planned features
- Toggle configurable item stacking, with an adjustable per-slot limit (target 99 or 999).
- Toggle locker quickstack and configure its maximum range.
- Load player-editable settings from `mods/LockerQuickstack/config/settings.ini`.
- Keep shared inventory changes multiplayer-safe and host-authoritative.

See [CONFIGURATION.md](CONFIGURATION.md) for the planned settings format. These settings are documentation and placeholders only until implemented.

## Development status
Scaffold only. It does not yet change stack sizes, read configuration, or move items. First inspect game inventory classes and network behavior with UE4SS developer tools. Test only on backed-up saves.

## Layout
- `mods/LockerQuickstack` contains the mod scaffold.
- `tools/UE4SS-DEV` contains an isolated developer build not installed into the game.
- `tools/zDEV-UE4SS.zip` is the downloaded archive.
