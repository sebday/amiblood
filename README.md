# AMIBLOOD

**An Amiga A1200 emulator (`Amiblood 0.1`), clean-room Kickstart ROM (`Bloodstart 0.1`), and desktop OS (`Bloodbench 0.1`) written from scratch in [Blood](https://blood-lang.org).**

Try it live in your browser at **[amiblood.dev](https://amiblood.dev)**, or run it natively on Linux (`SDL2` + `OpenGL 3.3`).

### What is running here?

A real Motorola 68020 & AGA chipset emulator (Amiblood), clean-room Kickstart ROM (Bloodstart 0.1), and Bloodbench 0.1 desktop — written from scratch in [Blood](https://blood-lang.org) and compiled natively or straight to WebAssembly with zero user JavaScript.

### How was Kickstart rebuilt from scratch?

Zero Commodore ROM bytes were copied or disassembled. Bloodstart 0.1 is a clean-room reimplementation of the AmigaOS 3.1 (v40) library jump tables and A1200 custom-chip behavior written purely from the public NDK 3.1 and Hardware Reference Manual, then verified against real games and demos using headless 68020 traces.

*~46k lines of pure Blood · roughly ~1B+ combined tokens (mostly cached context) across Grok and Gemini.*

---

## Architecture

Amiblood is a five-package Blood workspace:

- **`hardware/` (`amiga_hw`)** — 100% pure Blood Amiga A1200 hardware emulation (zero FFI, zero `Fs`/`Stdio`, zero ROM coupling, native + `wasm32`):
  - **CPU**: Motorola 68EC020 instruction core + gated 32-entry PC trace ring.
  - **Chipset (OCS/ECS/AGA)**: 2 MB Chip RAM + 8 MB Fast RAM, sub-scanline horizontal Copper `WAIT`/`SKIP`/`MOVE`, Blitter, `HAM8`, Dual Playfield (`DBLPF`) with `BPLCON2` priority, `BPLCON4` palette banks & `BPLAM`, wide & attached 16-color sprites, `LACE` interlace field weaving.
  - **Audio & I/O**: Paula 4-channel stereo DMA + CIA-A hardware LED low-pass filter, CIA-A/B timers & interrupts, DF0/DF1/DF2 MFM floppy controller, Gayle IDE / RDB hard disk (`Workbench.hdf`).
- **`rom/` (`bloodstart`)** — Clean-room 512 KB A1200 Kickstart ROM (`Bloodstart 0.1`, OS 3.1 / 40.68 ABI), clean-room WHDLoad runtime, and assembled `Amiga` machine implemented in pure Blood from public NDK 3.1 / RKRM documentation — `exec.library` (free-list allocator, pools, lists, signals, MsgPorts, interrupts, preemptive 68020 task switcher), `dos.library` (OFS/FFS reader/writer, Amiga Hunk `LoadSeg`, `S/Startup-Sequence`), `graphics.library` & `layers.library` (Copper `LoadView`, blits, Regions, `ScalerDiv`, Topaz 8/9 ROM fonts), `intuition.library` (Screens, Windows, Gadgets, Menus, IDCMP), `trackdisk.device`, `timer.device`, `scsi.device`, `utility`, `gadtools`, `icon`, `keymap`, `diskfont`, `ciaa`/`ciab`/`disk.resource`, and `math`.
- **`os/` (`amigabos` — Bloodbench 0.1)** — 100% pure Blood 640×256 PAL HiRes desktop OS:
  - Authentic Intuition chrome, Topaz 8 bitmap font, strict right-click-hold menu bar, double-click titlebar maximize, word-wrapped MultiView reader, live AmigaShell, writable `RAM Disk`, and `Prefs` (**MagicWB Light** & **Dark** palettes, **Sharp** / **1084S CRT** / **Smooth HD** shaders, ROM toggle).
- **`native/` (`amiga` -> `amiblood`)** — SDL2 + OpenGL 3.3 Core host with subtle 1084S CRT / Sharp / Smooth HD shaders, live audio, multi-disk swapping, and an autonomous headless testbench.
- **`web/` (`amiblood_web` -> `amiblood-web.wasm`)** — Pure Blood `blood-web` WebAssembly island (WebGL2 + WebAudio PCM, zero user JS) with the Commodore 1084S CRT monitor layout, quick-launch swatches, fullscreen mode, and drag-and-drop `.adf` support.

Subsystem documentation lives in [`docs/`](docs/README.md) ([architecture](docs/architecture.md), [bloodstart](docs/bloodstart.md), [exec](docs/exec.md), [dos](docs/dos.md), [graphics](docs/graphics.md), [intuition](docs/intuition.md), [devices](docs/devices.md), [whdload](docs/whdload.md), [differential testing](docs/differential_testing.md)).

---

## Build & Run

Requires the Blood toolchain (`blood 0.0.30`), SDL2, and OpenGL (plus `ffmpeg` for MP4 capture).

```bash
# Typecheck and run the full test suite
blood check --all-errors
blood test --release

# Fast (~11s) regression gate for OctaMED, DeluxePaint V, Deluxe Galaga, and all 3 demos
./tools/test_apps.sh

# Side-by-side Kickstart 3.1 vs Bloodstart differential API probes
./tools/run_kick_diff.sh

# Build the release native binary
blood build amiga.main --release -o amiblood

# Build the WebAssembly island (.build/amiblood-web.wasm)
./tools/build_wasm.sh
```

### Modes

```bash
# Bloodbench 0.1 desktop + live screen-flip into Bloodstart 0.1
./amiblood

# Boot an Amiga floppy (.adf) directly on Bloodstart 0.1
./amiblood --bloodstart --adf path/to/disk.adf

# Log any unimplemented Bloodstart library traps hit during a run
./amiblood --bloodstart --log-unimpl --adf path/to/disk.adf
./amiblood --bloodstart --trace-calls --adf path/to/disk.adf 700

# Dump display registers, copper list, and a host bitmap decode
./amiblood --wb --adf path/to/disk.adf --dump-display /tmp/display 600

# Classic Kickstart 3.1 + Workbench HDF mode (requires your own local ROM/HDF)
./amiblood --wb --hdf path/to/Workbench.hdf
```

---

## Autonomous Testbench & Control Harness

`amiblood` includes a deterministic headless script runner, synchronized 50 FPS H.264 + Paula AAC MP4 recorder, single-line JSON telemetry, and a live Unix control socket (`/tmp/amiblood.ctl`):

```bash
# Scripted headless run with JSON telemetry, assertions, PNG shot, and 50 FPS MP4 + audio
./amiblood --bloodstart --adf disk.adf \
  --script-inline "wait 300; inspect; assert-nonblack 10; assert-no-unimpl; shot /tmp/out.png; record 100 /tmp/clip.mp4"

# Quick headless MP4 capture or JSON hardware dump
./amiblood --wb --record 100 /tmp/wb.mp4
./amiblood --wb 400 --inspect

# Kickstart 3.1 vs Bloodstart status for the 12 freeware ADFs
blood run --release tools/compat_matrix.blood

# Drive a live running amiblood window over /tmp/amiblood.ctl
tools/amiblood_ctl inspect
tools/amiblood_ctl shot /tmp/live.png
tools/amiblood_ctl record 100 /tmp/live.mp4
tools/amiblood_ctl send dblclick lmb
```

---

## Roadmap

- **Load apps in a window** — run native AmigaOS applications seamlessly inside Bloodbench desktop windows alongside native tools
- **Text web browser** — lightweight terminal/MultiView-style HTTP text browser inside Bloodbench
- **IRC client** — built-in classic Amiga IRC client
- **More demos** — expand AGA/OCS demoscene compatibility and bundled demoscene productions
- **Amiga 4000** — 68030/68040 CPU, Zorro III Fast RAM, and RTG high-resolution graphics support

---

## Clean-Room & Legal

- **Clean-room core, ROM & OS:** `Amiblood 0.1`, `Bloodstart 0.1`, and `Bloodbench 0.1` are clean-room implementations written from publicly documented AmigaOS 3.1 / hardware specifications. No copyrighted Commodore/Cloanto Kickstart ROMs or Workbench system files are included in this repository.
- **Included software (`disks/`):** All disk images bundled for testing and showcasing Bloodbench/Bloodstart are **playable demos, shareware, freeware, or freely distributable demoscene releases** — no full commercial games are included:
  - **Playable Demos:** *DeluxePaint V* (demo), *Skidmarks* (demo), *Worms* (2-disk demo), *The Settlers* (demo), *Zeewolf 2* (demo)
  - **Shareware / Freeware:** *Deluxe Galaga* (shareware by Edgar M. Vigdal), *OctaMED SoundStudio* (RBF Software / Teijo Kinnunen)
  - **Demoscene (Freeware):** *State of the Art* (Spaceballs), *Jesus on E's* (LSD, 2 disks), *Nexus 7* (Andromeda), *Friday at Eight* (Polka Brothers), *Full Moon* (Virtual Dreams / Fairlight), *Roots* (Sanity), *Origin* (Complex, 2 disks)
  - **OctaMED Jungle / DnB Modules (Aminet `mods/jungl`):** *Dope Force*, *ITK*, and *Vertigo* (Sheffra), *Autumn Transitional* (AViD & DJ Frankie Gunns), *Jungle Examples* (Dr. Horgan / *CU Amiga*), and *Vicious Circle* (Vox / Dream Recordings)
  - All copyrights remain with their respective original authors and rights holders. If any rights holder prefers a disk to be linked rather than mirrored, open an issue and it will be removed immediately.
