# Amiblood 0.1

**An Amiga A1200 emulator (`Amiblood 0.1`), clean-room OS 3.1-compatible Kickstart ROM (`Bloodstart 0.1`), and Amiga desktop OS (`Bloodbench 0.1`) written from scratch in [Blood](https://github.com/anomalyco/blood).**

Runs natively on Linux (`amiblood`, SDL2 + OpenGL 3.3) and compiles cleanly to WebAssembly (`wasm32-unknown-unknown`) powering [sebday.dev](https://sebday.dev).

---

## Architecture

Amiblood is a three-package Blood workspace:

- **`core/` (`amiga_core`)** — 100% pure Blood hardware emulation & ROM (zero FFI, zero `Fs`/`Stdio`, native + `wasm32`):
  - **CPU**: Motorola 68EC020 instruction core + gated 32-entry PC trace ring.
  - **Chipset (OCS/ECS/AGA)**: 2 MB Chip RAM + 8 MB Fast RAM, sub-scanline horizontal Copper `WAIT`/`SKIP`/`MOVE`, Blitter, `HAM8`, Dual Playfield (`DBLPF`) with `BPLCON2` priority, `BPLCON4` palette banks & `BPLAM`, wide & attached 16-color sprites, `LACE` interlace field weaving.
  - **Audio & I/O**: Paula 4-channel stereo DMA + CIA-A hardware LED low-pass filter, CIA-A/B timers & interrupts, DF0/DF1 MFM floppy controller, Gayle IDE / RDB hard disk (`Workbench.hdf`).
  - **`Bloodstart 0.1` (`core/src/kick/`)**: Clean-room 512 KB A1200 Kickstart ROM (OS 3.1 / 40.68 ABI) implemented in Blood from public NDK 3.1 / RKRM documentation — `exec.library` (free-list allocator, lists, signals, MsgPorts, interrupts, preemptive 68020 task switcher), `dos.library` (OFS/FFS reader, Amiga Hunk `LoadSeg`, `S/Startup-Sequence`), `graphics.library` & `layers.library` (Copper `LoadView`, blits, Topaz 8 ROM font), `intuition.library` (Screens, Windows, Gadgets, IDCMP), `trackdisk.device`, `timer.device`, `scsi.device`, `utility`, `gadtools`, `icon`, `keymap`, `diskfont`, `ciaa`/`ciab`/`disk.resource`, and `math`.
- **`os/` (`amigabos` — Bloodbench 0.1)** — 100% pure Blood 640×256 PAL HiRes desktop OS:
  - Authentic Intuition chrome, Topaz 8 bitmap font, strict right-click-hold menu bar, double-click titlebar maximize, word-wrapped MultiView reader, live AmigaShell, writable `RAM Disk`, and `Prefs` (**MagicWB Light** & **Dark** palettes, **Sharp** / **1084S CRT** / **Smooth HD** shaders, ROM toggle).
- **`native/` (`amiga` -> `amiblood`)** — SDL2 + OpenGL 3.3 Core host with subtle 1084S CRT / Sharp / Smooth HD shaders, live audio, multi-disk swapping, and an autonomous headless testbench.

---

## Build & Run

Requires the Blood toolchain (`blood 0.0.26`), SDL2, and OpenGL (plus `ffmpeg` for MP4 capture).

```bash
# Typecheck and run the full test suite (225 tests)
blood check --all-errors
blood test --release

# Build the release binary
blood build amiga.main --release -o amiblood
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

### Controls

#### Bloodbench Desktop & App Lifecycle
- **Double-click** any app, game, or demo icon: Boot it on the emulated A1200
- **Right Mouse Button (hold)**: Open the top Workbench menu bar (`Bloodbench`, `Window`, `Icons`, `Tools`, `Display`)
- **Double-click title bar / zoom gadget**: Maximize or restore a window
- **`Esc`** (or top-right screen-depth gadget): Flip between the running A1200 screen and Bloodbench (keeps the app/game running in the background)
- **`Shift + Esc`** (or **`Tools -> Stop App / Game`**): Close/stop the running app or game, flush disk saves, silence audio, and return cleanly to Bloodbench
- **`Tools -> Restart All`** (or `Prefs -> Restart All`): Stop any running A1200 app/game, reset desktop windows, and cold-reboot everything

#### Games & Joystick (Deluxe Galaga, etc.)
- **Arrow keys**: Move (Joystick Port 2)
- **Left / Right `Ctrl`**: Fire (Joystick Port 2)
- **Gamepad (USB / Bluetooth)**: D-pad or left stick + **A / B / X** (fire)
- **`F9`**: Toggle **Autofire** (`AUTO:ON` in HUD) — hold `Ctrl` or gamepad fire for continuous rapid-fire without button-mashing (ideal for *Deluxe Galaga*)

#### Apps (DeluxePaint V & OctaMED)
- **DeluxePaint V**: Boots straight into 64-colour AGA with classic demo art (`BoingBall.lbm`). Press **Right-Alt + `L`** (Amiga `Right-Amiga + L`) to cycle through bundled artworks (`BoingBall`, `Mandelbrot`, `AmigaSunset`, `Trees`).
- **OctaMED SoundStudio**: Auto-loads `Crystalline_Jungle`. Click **Play** / **Stop** in Main Control or press **`Space`** / **`Shift + Space`**, and use `Tools -> Stop App / Game` or **`Shift + Esc`** to exit back to Bloodbench.

#### Emulator & Display Hotkeys
- **`F2`**: Toggle shader (`Sharp` / `1084S CRT`)
- **`F5` / `F6`**: Next / previous floppy disk (multi-disk games)
- **`F7` / `F8`**: Save / load state
- **`F9`**: Toggle joystick **Autofire**
- **`F10`**: Switch between `Bloodstart 0.1` and local `Kickstart 3.1`
- **`F11`**: Toggle fullscreen
- **`F12`**: Toggle live FPS & hotkey HUD overlay
- **`Tab` (hold)**: Fast-forward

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
tools/amiblood-ctl inspect
tools/amiblood-ctl shot /tmp/live.png
tools/amiblood-ctl record 100 /tmp/live.mp4
tools/amiblood-ctl send dblclick lmb
```

---

## Clean-Room & Legal

`Bloodstart 0.1` and `Bloodbench 0.1` are clean-room implementations written from publicly documented AmigaOS 3.1 specifications. No copyrighted Commodore Kickstart ROMs, Workbench files, or commercial games are included in this repository.
