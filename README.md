# Subnautica 2 Multiplayer Inventory Mod

Independent UE4SS Lua mod project. This project is a clean-room implementation and does not copy code or assets from other mods.

## Planned features
- Configurable stack size for selected inventory items, with a target maximum of 99 or 999 per slot.
- Configurable maximum distance for locker quickstack.
- Multiplayer-safe transfers using the game's normal inventory operations, with the host authoritative for shared world state.
- Settings loaded from a plain config file initially. A settings UI or companion app can be considered after core behavior works.

## Development status
This is a scaffold only. It does not yet change stack sizes or move items. The first task is to inspect the current game's inventory classes and network behavior with UE4SS developer tools. Implement one narrow feature at a time and test only on backed-up saves.

## Layout
- `mods/LockerQuickstack` contains the independent mod scaffold.
- `tools/UE4SS-DEV` contains an isolated UE4SS developer build. It is not installed into the game.
- `tools/zDEV-UE4SS.zip` is the downloaded archive.

## Development sequence
1. Generate Lua type files for the installed game build.
2. Find how item stack limits and container transfers are represented.
3. Prototype configurable stack limits in a local solo test save.
4. Identify and use host-authoritative inventory operations.
5. Add range-limited quickstack.
6. Test host and client inventories, full containers, partial transfers, batteries, disconnects, and game updates.
