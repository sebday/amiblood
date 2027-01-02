# Differential Testing (Kickstart 3.1 vs Bloodstart)

Inspired by [OpenKick](https://github.com/lainejones/OpenKick)'s clean-room `*cmp` methodology, AmiBlood includes an in-process side-by-side differential test harness in `native/src/kick_diff.blood`.

## How It Works

Zero Kickstart ROM bytes are read or disassembled. Instead, Kickstart 3.1 acts as a black-box behavioral oracle:

1. `DiffAsm` (a tiny clean-room 68000 emitter in `native/src/kick_diff.blood`) builds a valid checksummed 880 KB `DOS\0` bootblock ADF containing a position-independent 68000 probe.
2. When booted, the probe allocates a 4 KB zeroed Chip RAM trace buffer via `ExecBase->AllocMem`, invokes target AmigaOS library/device LVOs across normal and edge-case inputs, stores every observable output into 32-bit trace slots at `(A5)`, and halts with `D7 = 0x44494646` (`"DIFF"`).
3. `assert_kick_diff` boots the **exact same ADF** on two in-process `Amiga` instances:
   - **Oracle**: local Kickstart 3.1 ROM (`/mnt/internal/Software/Amiga/ksroms/kick40068.A1200` or `kick47102.A1200`).
   - **Under test**: `Amiga.new_bloodstart()`.
4. Every result slot is compared field-by-field. On machines without a local Kickstart ROM (CI or fresh open-source checkouts), the harness still verifies that every probe executes cleanly on Bloodstart and skips the oracle comparison gracefully.

## Running the Suite

```bash
./tools/run_kick_diff.sh
```

## Current Suites

| Suite | Coverage |
|---|---|
| `exec` | `AllocMem(0)`, `TypeOfMem`, `OpenLibrary(missing)`, `CopyMem`, `Enqueue` priority order, `FindName`, `RemHead` (incl. empty), `AllocSignal`/`FreeSignal`, `CreatePool`/`AllocPooled`/`FreePooled`/`DeletePool` |
| `graphics` | `SetChipRev(-1)`, `GfxBase->ChipRevBits0`, `InitRastPort` pens/mask/lineptrn/78-byte tail preservation, `InitBitMap` word rounding, `ScalerDiv` shrinking & growing rounding, `NewRegion`/`OrRectRegion`/`DisposeRegion` bounds |
| `utility` | `UMult32`, `SMult32`, `SDivMod32`, `UDivMod32`, `ToUpper`, `ToLower`, `Stricmp` (equal & signed `< 0`), `Strnicmp`, `GetTagData` (with `TAG_IGNORE`/`TAG_DONE`) |
| `trackdisk` | `TD_CHANGESTATE`, `TD_PROTSTATUS`, `CMD_READ` sector 0 (`"DOS\0"`), `ETD_READ` with stale `iotd_Count = 0` (`TDERR_DiskChanged = 29`) and valid `iotd_Count = 999` (`0`) |
| `layers_intui` | `NewLayerInfo`/`DisposeLayerInfo`, `IntuiTextLength` with explicit Topaz 8 `TextAttr`, `AllocRemember`, `FreeRemember` clearing `*rememberKey` |

## Discrepancies Caught & Fixed by This Harness

Running the very first 5 suites immediately surfaced 7 real Bloodstart gaps against Kickstart 3.1, all now fixed and permanently guarded:

1. **`utility.library`**: `Stricmp` (`-162`), `Strnicmp` (`-168`), `ToUpper` (`-174`), and `ToLower` (`-180`) were missing from `BK_UTIL_BASE`'s LVO table.
2. **`graphics.library` `InitRastPort` tail overwrite**: Bloodstart cleared 100 bytes instead of 78 bytes, clobbering memory behind pre-2.0 `RastPort` structs.
3. **`graphics.library` `InitRastPort` default pens**: Bloodstart initialized `FgPen`/`AOlPen` to `1` instead of Kickstart 3.1's `0xFF` (`-1`).
4. **`graphics.library` `ScalerDiv`**: Missing LVO `-684`; implemented with exact 3.1 rounding.
5. **`graphics.library` Regions**: Missing `NewRegion` (`-516`), `OrRectRegion` (`-510`), `ClearRectRegion` (`-522`), `ClearRegion` (`-528`), and `DisposeRegion` (`-534`).
6. **`trackdisk.device` `ETD_*` change count**: Bloodstart rejected `have != want` instead of Kickstart 3.1's `have > want`.
7. **`intuition.library` `AllocRemember` / `FreeRemember`**: `AllocRemember` (`-396`) was missing and `FreeRemember` (`-408`) was a no-op stub that did not free memory or clear `*rememberKey`.
