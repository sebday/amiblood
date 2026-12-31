# Deluxe Galaga handoff

Pass this to the next session. Kickstart 3.1 already fails `disks/deluxe-galaga.adf` with horizontal static / torn bands. Bloodstart work cannot produce a title screen until the AGA/display path works on a known-good ROM.

Do not mix Hardware and Bloodstart into one bug. Do not scan `debug/decompiles/` or write new RE tooling unless a runtime trace already named a PC.

## Goal

`disks/deluxe-galaga.adf` shows a readable Deluxe Galaga screen and accepts fire/joystick.

Order:

1. Kickstart 3.1 (`--wb`) is the hardware reference.
2. Bloodstart (`--bloodstart`) only after that Kickstart row is understood, or for a Bloodstart-only OS bug that Kickstart never reaches.

WHDLoad Deluxe Galaga AGA on `Workbench.hdf` is a different launch path. Do not mix that with this floppy.

## What this disk actually is

- Path: `/home/seb/Projects/amiblood/disks/deluxe-galaga.adf`
- DOS type `DOS\0`, volume `galaga`, standard bootblock (`dos.library` / `expansion.library`)
- `S/Startup-Sequence` is only `GALAGA`
- Root files include `GALAGA`, `GALAGA.GFX`, `ALIENS.GFX`, `GALAGA.MUSIC`, `GALAGA.SFX`, `GALAGA.SFX_SMALL`
- `Libs/` contains `xpkmaster.library`, `powerpacker.library`, and `compressors/xpkSQSH.library`, `compressors/xpkMASH.library`
- `GALAGA.GFX`, `ALIENS.GFX`, and `GALAGA.MUSIC` start with `XPKF`. The game cannot show its real graphics until those files unpack.
- `GALAGA` is a normal hunk executable: hunk 0 CODE, hunk 1 DATA.
- The disk readme says AGA graphics need SetPatch / 32-bit fetch. This Startup-Sequence does **not** run SetPatch. If `FMODE` stays 0, 16-bit fetch is the expected path. If anything writes `FMODE`, pointer advance must follow it.

## Current state

Kickstart 3.1, floppy only:

- Options screen is readable
- Fire on `SAVE PREFERENCES` leaves the options screen, shows the Deluxe Galaga title, and starts play
- Joystick left/right moves the ship, and fire shoots
- The old `Software Failure. Error: 8000 000B` was Paula storing the WORDSYNC match word. HRM read DMA starts with the word after `$4489`. The extra sync made trackdisk decode a wild sector count, `CopyMem` smashed Exec, and the VERTB handler jumped to address 0.
- Gameplay copper enables bitplanes on line 33. The framebuffer used to start at line 44, which sliced 11 lines off the top and garbled the HUD. The framebuffer now starts on that first DMA line.
- Top-left and top-right corners can still show sprite fragments.

A 900-frame dump is too early: the game has not taken the display yet.

Bloodstart at frame 700 also shows the readable options screen. `--trace-calls` shows `OpenLibrary("xpkmaster.library")` returning a base. `--log-unimpl` is empty.

Bloodbench launches are a third failure: screenshots show the desktop or the Demoscene drawer. Do not use Bloodbench clicks as the repro until the direct ADF boot works.

## Stop doing

- Do not drive this from Bloodbench double-clicks.
- Do not debug this disk on Bloodstart before the Kickstart 3.1 dump exists.
- Do not add more unimplemented-LVO stubs unless `--log-unimpl` names a call that the game actually needs next.
- Do not change Copper WAIT, blitter timing, or 68020 cache until the Kickstart picture is explained.
- Do not treat `df0_track=0` as “DOS never read the disk.” Bloodstart DOS reads the ADF image directly.
- Do not read `debug/decompiles/` or the Galaga `.lst` unless `--trace-calls` or a watchpoint already named a PC.

## Repro

Build, then dump Kickstart first:

```bash
cd /home/seb/Projects/amiblood
blood test --release
blood build amiga.main --release -o amiblood
./amiblood --wb --adf disks/deluxe-galaga.adf \
  --script-inline "wait 900; inspect; dump-display /tmp/galaga-ks; shot /tmp/galaga-ks.ppm"
```

Then Bloodstart, only after the Kickstart dump exists:

```bash
./amiblood --bloodstart --adf disks/deluxe-galaga.adf \
  --script-inline "wait 700; inspect; dump-display /tmp/galaga-bs; shot /tmp/galaga-bs.ppm" \
  --trace-calls --log-unimpl
```

`--wb` needs the local Kickstart 3.1 ROM. Keep inspect JSON, dump-display output, trap/call log, and shots together.

Compatibility across the 12 freeware ADFs:

```bash
blood run --release tools/compat_matrix.blood
```

## Diagnostic order

### 1. Kickstart 3.1 display dump

`--dump-display` prints `BPLCON0..4`, `FMODE`, `DDFSTRT/STOP`, `DIWSTRT/STOP`, `BPL1..8PT`, `BPL1..2MOD`, `DMACON`, the decoded copper list at `COP1LC`, and a host PNG of the active planes.

Wait until the options screen is up, then dump. Frame 900 is still the grey Kickstart screen.

`Custom.bitplane_dma_advance` walks 16-bit words and adds 2. `bpl_fetch_words` already counts those words for FMODE 0/1/2/3, so the pointer lands on the same end address. The custom test `AGA FMODE bitplane DMA advances by fetched bytes` locks that. Galaga’s options screen is not an FMODE stride bug.

The next Kickstart bug is the `Software Failure. Error: 8000 000B` after saving preferences.

WinUAE 6.1 and Copperline both treat FMODE pointer advance as a hard requirement. The local copies are:

- `~/Downloads/amiga/WinUAE/custom.cpp`
- `~/Downloads/amiga/Copperline/src/chipset`

Use them as a display reference. Do not copy GPL code into this tree.

### 2. Bloodstart bitmap and `$D000` copper

Only after the Kickstart row is written down.

At frame 700, `--dump-display` should host-decode the bitmap Galaga is drawing into, using the bitmap’s own `BytesPerRow` when Bloodstart has an Intuition screen. If the host decode shows readable text and the emulator frame does not, the bug is display. If the host decode is also garbage, the bug is earlier: unpack, font, or `Text()`.

Bloodstart `MakeVPort` writes the `$D000` list. Check:

- `BPLCON0` matches the opened screen depth and hires bit
- `BPL1PT` / `BPL2PT` equal the bitmap plane pointers
- `BPL1MOD` / `BPL2MOD` equal `BytesPerRow - bytes_fetched_per_line`
- `DDFSTRT` / `DDFSTOP` match the opened width
- `DIWSTRT` / `DIWSTOP` match the visible window

Current `gfx_make_vport` writes both modulos as 0 and picks hires only when `Vp.DWidth > 400`. If Galaga opens a 320-wide screen, or a bitmap whose `BytesPerRow` is not exactly the fetch width, modulo 0 will shear the picture.

### 3. Bloodstart library trace

`--trace-calls` prints each Bloodstart LVO with name, string args, and return `D0`. Confirm:

1. `OpenLibrary("xpkmaster.library")` returns a base
2. `xpkSQSH.library` and `xpkMASH.library` load from `Libs/compressors`
3. `InitResident` / library open run far enough that `xpkmaster` can unpack `GALAGA.GFX`
4. A failed open is a NULL `D0` the game checks

`lowlevel.library` is **not** on this ADF. A NULL return is acceptable if the game continues with keyboard/joystick.

## Done when

- Kickstart 3.1 boot of `disks/deluxe-galaga.adf` is either a readable screen or a written-down display bug with a dump.
- Direct Bloodstart boot shows a readable screen, not two glyph columns and not static.
- `--log-unimpl` is empty, or every remaining miss is proven unused.
- Fire or joystick starts play, and the ship moves.
- Bloodbench can launch the same disk only after the direct boot works.

## Useful local files

- Disk: `disks/deluxe-galaga.adf`
- Bloodstart display copper: `core/src/kick/graphics.blood` (`gfx_make_vport`, `gfx_load_view`)
- Renderer and DMA advance: `core/src/custom.blood`
- Disk libraries: `core/src/kick/disk_libs.blood`
- Display dump / call trace: `native/src/harness.blood`, `native/src/main.blood`
- Compatibility matrix: `tools/compat_matrix.blood`
- Emulator sources for comparison: `~/Downloads/amiga`
