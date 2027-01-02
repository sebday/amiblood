# WHDLoad Runtime

Implemented across `core/src/kick/whdload.blood` and `core/src/kick/whdload_ops.blood`.

## Architecture

AmiBlood supports launching zipped WHDLoad archives directly (drop a `.zip` onto Bloodbench's `Drop ADF` icon or launch from `Games:` / `DH1:`) without needing a proprietary WHDLoad binary:

1. **Archive inspection (`native/src/main.blood`, `native/src/games.blood`)**: Scans the ZIP for the `.slave` file, `.info` icon (decoded by `os/src/info_icon.blood`), and data directory (`data/` or archive root).
2. **Clean-room `resload` table (`whdload.blood`, `whdload_ops.blood`)**:
   - Parses the WHDLoad slave header (`ws_BaseMemSize`, `ws_ExpMem`, `ws_Flags`, `ws_GameLoader`, `ws_CurrentDir`, `ws_KickName`, `ws_KickSize`).
   - Installs a full `resload` jump table (`resload_LoadFile`, `resload_LoadFileDecrunch`, `resload_DiskLoad`, `resload_Patch`, `resload_PatchSeg`, `resload_Decrunch`, `resload_FlushCache`, `resload_SetCACR`, `resload_Control`, `resload_Delay`, `resload_CRC16`, `resload_SaveFile`, `resload_ListFiles`, `resload_Examine`, etc.) backed by Blood HLE traps.
   - Built-in decrunchers (`RNC1`/`RNC2`, `IMP!`, `TPWM`, `PP20`, `ATN!`) for `resload_LoadFileDecrunch` and `resload_Decrunch`.
3. **KickEmu 3.1 (`ws_KickName`)**: For slaves that request Kickstart emulation (e.g. `kick40068.A1200`), loads the local ROM image when available, applies the slave's `RTB` relocation table, and hands control to the slave's KickEmu boot path.

## Tests

- Unit tests: `core/src/kick/whdload_tests.blood`.
- Integration tests: `native/src/harness_tests.blood` (`WHDLoad KickEmu 3.1 DeluxeGalagaAGA.zip boots to live AGA graphics`).
