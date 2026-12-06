# Subnautica 2 Multiplayer Quickstack Mod

Independent UE4SS Lua mod project. This project starts as a clean-room implementation and does not copy code or assets from Circe Stacks.

## Planned first milestone
- Read a configurable maximum locker distance.
- Find loaded lockers containing matching items.
- Move a small test item using the game's normal inventory operations.
- Verify host and client state in a backed-up co-op save.

No inventory-moving code is active yet. Do not use this prototype on a valuable save.

## Layout
- `mods/LockerQuickstack` is the mod scaffold.
- `tools/UE4SS-DEV` is an isolated developer loader copy. It has not been installed into the game.
- `tools/zDEV-UE4SS.zip` is the source archive.

## Next setup steps
1. Launch the game with the UE4SS DEV loader using a temporary test setup.
2. Generate Lua type files from UE4SS Dumpers and copy `Mods/shared` to this project's `mods` folder.
3. Inspect and test inventory APIs before implementing transfers.
