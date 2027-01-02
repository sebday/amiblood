# Devices, Resources & Utility Library

Implemented across `core/src/kick/devices.blood`, `input.blood`, `scsi.blood`, `utility.blood`, and `libs_extra.blood`.

## trackdisk.device (`devices.blood`)

- Supports `DF0:`, `DF1:`, and `DF2:` with `CMD_READ`, `CMD_WRITE`, `CMD_UPDATE`, `CMD_CLEAR`, `TD_MOTOR`, `TD_SEEK`, `TD_FORMAT`, `TD_RAWREAD`, `TD_RAWWRITE`, `TD_CHANGENUM`, `TD_CHANGESTATE`, `TD_PROTSTATUS`, `TD_GETDRIVETYPE`, `TD_GETNUMTRACKS`, and `TDF_EXTCOM` (`ETD_*`) extended commands.
- **Verified Kickstart 3.1 `ETD_` quirk**: Extended commands compare `current_changenum > iotd_Count` (returning `TDERR_DiskChanged = 29` only when the drive's change count has advanced *past* `iotd_Count`, succeeding when `iotd_Count >= current_changenum`).

## utility.library (`utility.blood`)

- **TagLists**: `FindTagItem` (`-30`), `GetTagData` (`-36`), `PackBoolTags` (`-42`), `NextTagItem` (`-48`) supporting `TAG_DONE`, `TAG_IGNORE`, `TAG_MORE`, and `TAG_SKIP`.
- **32-bit Math**: `SMult32` (`-138`), `UMult32` (`-144`), `SDivMod32` (`-150`), `UDivMod32` (`-156`) with exact quotient (`D0`), remainder (`D1`), and `INT_MIN / -1` overflow guard.
- **Strings & Case**: `Stricmp` (`-162`), `Strnicmp` (`-168`), `ToUpper` (`-174`), `ToLower` (`-180`) with ISO-8859-1 case folding.

## Other Devices & Resources

- **`timer.device` (`devices.blood`)**: `UNIT_VBLANK`, `UNIT_MICROHZ`, `UNIT_ECLOCK`, `TR_ADDREQUEST`, `TR_GETSYSTIME`, `AddTime`, `SubTime`, `CmpTime`, `ReadEClock`, `GetSysTime`.
- **`input.device`, `keyboard.device`, `gameport.device`, `console.device` (`input.blood`)**: `IND_ADDHANDLER`/`REMHANDLER`, `KBD_READMATRIX`, `RawKeyConvert`, raw key event ring.
- **`audio.device` (`devices.blood`)**: Channel allocation/locking and Paula playback commands.
- **`scsi.device` (`scsi.blood`)**: Gayle IDE / RDB block device access (`HD_SCSICMD`, `CMD_READ`, `CMD_WRITE`).
- **`ciaa.resource`, `ciab.resource`, `disk.resource` (`devices.blood`)**: `AddICRVector`, `RemICRVector`, `AbleICR`, `SetICR`, `AllocUnit`, `FreeUnit`, `GetUnit`, `GiveUnit`, `GetUnitID`, `ReadUnitID`.

## Tests

- Unit tests: `core/src/kick/kick_tests.blood`, `core/src/kick/input_tests.blood`.
- Kickstart 3.1 differential probes: `utility.library` and `trackdisk.device` suites in `native/src/kick_diff.blood`.
