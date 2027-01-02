# Bloodstart 0.1 ROM

`core/src/kick/rom.blood` builds a clean-room 512 KB A1200 Kickstart ROM (`40.68` ABI) mapped at `$F80000..$FFFFFF`. Zero Commodore ROM bytes or disassemblies are used; every LVO offset and struct layout comes from public AmigaOS 3.1 NDK headers, `.fd` files, and RKRM specifications.

## How HLE Trap Dispatch Works

1. The ROM contains standard A1200 reset vectors (`$1114` magic + `JMP $F800D2` enabling 68020 mode), 68020 autovector IRQ handlers (VBlank, CIA-A/B, Paula), and a built-in Copper/bitplane "insert disk" boot screen.
2. Each library base in low Chip RAM (`$80EE..$D200`) has a standard negative-offset 6-byte jump table (`JMP $F81000 + trap_id * 4`).
3. Every trap stub at `$F81000 + trap_id * 4` consists of two 16-bit words: `[$A000 | trap_id, $4E75 (RTS)]`.
4. When the 68020 executes `$Axxx` from ROM, `core/src/kick/rom.blood` (`bloodstart_trap`) dispatches directly into the matching Blood handler (`exec`, `graphics`, `layers`, `devices`, `utility`, `dos`, `intuition`, `libs_extra`, `extras`, `iffparse`, `bcpl`, `whdload`).
5. Any unimplemented trap logs to the `unimpl` diagnostic ring (`--log-unimpl` / `--trace-calls`) and returns `0` cleanly.

## Chip RAM Layout

- `$00002000..$00007FFF`: Safe/idle Copper lists, idle bitplanes, and cold-boot SSP (`$00007FFC`).
- `$000080EE..$0000D146`: Disjoint library, device, and resource jump tables (`ExecBase = $8400`, `GfxBase = $8C00`, `DosBase = $9100`, `UtilBase = $9600`, `IntuiBase = $AA00`, `LayersBase = $B000`, etc.) plus Topaz 8 ROM font (`$C000`).
- `$0000F600..$0000F7FF`: Boot CLI `Process` and `CommandLineInterface` structs.
- `$009FF800`: Bootblock supervisor stack in reserved high Fast RAM so bare-metal Chip RAM trackmos cannot overwrite SSP while decrunching.

## Boot Sequence

- **Bare-metal `DOS\0` bootblock**: Reads tracks 0–1 from `DF0:` to `$10000`, validates checksum, sets `A6 = ExecBase` and `A1 = IOStdReq*` (`trackdisk.device` unit 0), and calls `$1000C`.
- **Standard AmigaDOS disk**: If the bootblock returns `0` (or invokes `dos.library` resident init), Bloodstart mounts `DF0:`–`DF2:` and `DH0:`/`DH1:`, parses `S/Startup-Sequence`, and runs Amiga Hunk executables via `LoadSeg`.
- **WHDLoad ZIP**: Host mounts the extracted directory and boots directly through `core/src/kick/whdload.blood` (or KickEmu 3.1 when a slave requests Kickstart emulation).

## Intentional Differences from Kickstart 3.1

- **Pre-enabled AGA `ChipRevBits0` (`0x1F`)**: Real Kickstart 3.1 boots with `0x13` until `C:SetPatch` calls `SetChipRev(SETCHIPREV_BEST)`. Bloodstart initializes `0x1F` (`GFXF_AA_MLISA | GFXF_AA_LISA | GFXF_AA_ALICE | HR_DENISE | HR_AGNUS`) at cold boot so AGA floppies without `SetPatch` detect AGA immediately.
- **No `C:SetPatch` or disk `ramlib` delay**: Built-in ROM libraries (`mathffp`, `mathieeesingbas`, `mathtrans`, `gadtools`, `icon`, `diskfont`, `iffparse`, `asl`, `workbench`, `rexxsyslib`) are immediately openable via `OpenLibrary`.
