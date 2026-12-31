# Unified Bloodbench on Amiblood / Bloodstart 40.68 — Architecture & Handoff Plan

> **Goal:** Unify **Bloodbench release 3.1.0** (`os/src/*`) directly on top of **`amiga_core` + `Bloodstart 40.68`** (`core/src/*`) so that **Bloodbench *is* Bloodstart's Workbench screen** — running 100% in pure Blood (both native SDL2/OpenGL and `sebday.dev` WASM) while running real 68020 Amiga software, multitasking Paula audio, and windowed 68k apps natively inside Bloodbench.

---

## 1. Current State Snapshot (as of 2026-12-30)

### Repositories & Builds
- **`/home/seb/Projects/amiblood`** (`master`, `140/140` tests passing):
  - Pure-Blood Amiga A1200 emulator (`core/` = `amiga_core`, zero FFI/Fs/Stdio, wasm32-clean): MC68EC020, AGA/ECS video, sub-line Copper, HAM8, DBLPF, Blitter, Paula stereo audio + LED filter, CIA-A/B, floppy DMA, IDE.
  - Clean-room **Bloodstart 40.68** ROM (`core/src/kick/`): `exec`, `dos` (OFS/FFS + Hunk `LoadSeg`), `graphics`, `layers`, `intuition` + IDCMP, `trackdisk`, `disk.resource`, `timer`, `scsi.device`, `gadtools`, `icon`, `keymap`, `diskfont`, `mathffp`/`mathieeesingbas`.
  - **Bloodbench release 3.1.0** (`os/` = `amigabos`, zero FFI/Fs/Stdio, wasm32-clean):
    - `Classic 3.1` (authentic 1993 4-color `#AAAAAA/#000000/#FFFFFF/#6688BB` palette, no modern shortcuts) & `Enhanced` (MagicWB Light / Charcoal Dark following system theme, titlebar double-click maximize, mouse wheel scroll, Shell `Up`/`Down` history).
    - Desktop & drawer rubber-band marquee drag-to-select + multi-icon drag, live window resize, proportional draggable scrollbars, Intuition active titlebar stripes, full 5-column Workbench 3.1 RMB menu bar (`Workbench | Window | Icons | Tools | Display`), `WIN_INFO_REQ`, top-bar status messages (`Last Message`).
    - Clean gridded desktop on boot (no auto-open Prefs): Col 1 (`Ram Disk`, `Bloodbench`, `Shell`, `Prefs`, `ReadMe`), Col 2 (`The Settlers`, `Zeewolf 2`, `Deluxe Galaga`, `Skidmarks`, `Worms`), Col 3 (`DeluxePaint`, `OctaMED`, `Demoscene`).
    - Monitor shaders: `Sharp` (default) & toned-down `1084S CRT` (`Smooth HD` removed).
    - 12 legal Aminet / demoscene `.adf`s in `/home/seb/Projects/amiblood/disks/` (identical to `sebday.dev`).
    - Autonomous LLM test harness (`--script`, `--script-inline`, `--record`, `--inspect`, `--log-unimpl`, `amiblood-ctl`).
    - Native binary at `/home/seb/Projects/amiblood/amiblood` (symlinked `~/.local/bin/amiblood`, desktop entry `~/.local/share/applications/amiblood.desktop`).
    - *Note: Do NOT stage/commit pre-existing dirty file `tools/build_hdf.blood`.*
- **`/home/seb/Projects/sebday`** (`master`, `168/168` tests passing, NOT yet deployed to Cloudflare Pages):
  - Homepage (`/`) boots straight into `Bloodbench release 3.1.0` + `Bloodstart 40.68` WASM (`sebday-amiga.wasm`) with identical desktop grid + `About Seb`, `3D Shed`, `Posts` on the right (`x=530`), live `/disks/<name>.adf` fetching, **drag-and-drop `.adf`**, browser `wheel` forwarding, and live `prefers-color-scheme: dark` auto-theme.
  - `./scripts/build.sh` automatically `rsync`s `/home/seb/Projects/amiblood/{core,os}` into `vendor/amiblood/` and builds `dist/`.
  - Local preview server: `http://127.0.0.1:4322` (`python3 -m http.server 4322 --bind 127.0.0.1 --directory /home/seb/Projects/sebday/dist`).

### Active / Queued Grok 4.7 High Work
Always dispatch Grok via `agy-grok` (`~/.gemini/config/skills/grok-dispatch/SKILL.md`), defaulting to `--model grok-4.7 --reasoning-effort high` in isolated `--worktree`s, and commit each completed milestone cleanly.

1. **No currently running Grok jobs** (all prior worktrees merged/salvaged and cleaned up; salvaged real-time disk DMA, `HUNK_OVERLAY`, `pr_SegList`/`cli_Module`, and real `dos.Execute()` from cancelled `26a5e5ee`).
2. **Queued 3 Parallel Performance Passes** (ready to launch whenever desired in non-overlapping worktrees):
   - `perf-cpu-bus` (`core/src/cpu.blood`, `bus.blood`, `machine.blood`) — `/home/seb/.gemini/antigravity-cli/brain/874ef7e4-8690-46cc-8031-e5e4bc980c02/scratch/perf-cpu-bus-brief.md`
   - `perf-video-blitter` (`core/src/custom.blood`) — `/home/seb/.gemini/antigravity-cli/brain/874ef7e4-8690-46cc-8031-e5e4bc980c02/scratch/perf-video-blitter-brief.md`
   - `perf-os-host` (`core/src/cia.blood`, `floppy.blood`, `ide.blood`, `os/src/*`, `native/src/*`) — `/home/seb/.gemini/antigravity-cli/brain/874ef7e4-8690-46cc-8031-e5e4bc980c02/scratch/perf-os-host-brief.md`

---

## 2. Architecture: Running Bloodbench Directly on `amiga_core` + `Bloodstart 40.68`

### Why Unified Hybrid (Not 68k-Compiled Desktop)
Instead of rewriting Bloodbench in 68020 assembly/C (which would break "100% written in Blood" and tank browser WASM performance), **Bloodbench becomes Bloodstart's native `Workbench` screen**:

```
┌─────────────────────────────────────────────────────────────────────────┐
│ Host (native SDL2/GL in amiblood  OR  blood-web WASM in sebday.dev)     │
├─────────────────────────────────────────────────────────────────────────┤
│ Unified Display & Screen Stack (Screen 0 = Bloodbench, Screen 1+ = 68k) │
│   • Top-right depth gadget / Left Amiga+M / F9 flips active screen      │
│   • Paula audio mixes continuously regardless of which screen is front  │
├──────────────────────────────────┬──────────────────────────────────────┤
│ Bloodbench 3.1.0 (os/src/*)      │ Bloodstart 40.68 + amiga_core         │
│   • Workbench backdrop & icons   │   • MC68EC020 + AGA + Copper/Blitter │
│   • Intuition chrome & menus     │   • Preemptive exec multitasking     │
│   • WIN_68K windows hosting live │   • intuition OpenWindow / OpenScreen│
│     68k RastPort bitmaps + IDCMP │   • dos.library unified VFS + LoadSeg│
└──────────────────────────────────┴──────────────────────────────────────┘
```

### How Each Class of Amiga Software Runs
| Software Type | Examples | Behavior on Unified Bloodbench |
|---|---|---|
| **Windowed 68k Workbench apps** | `Clock`, `Calculator`, `Say`, CLI tools, OS-friendly utilities | Opens a real movable/closable `WIN_68K` window **right on Bloodbench**; `graphics.library` draws into its window bitmap and IDCMP receives mouse/keyboard events. |
| **Full-screen OS / Intuition apps** | `OctaMED`, `DeluxePaint` | Calls `intuition.OpenScreen()`; opens as an Intuition screen behind/in front of Bloodbench. Clicking the **top-right screen depth gadget** flips seamlessly between the app and Bloodbench while **Paula keeps playing music in the background**. |
| **Bare-metal games & demos** | *State of the Art*, *Zeewolf 2*, *Worms*, *Skidmarks*, *Deluxe Galaga*, *Jesus on E's*, *Nexus 7* | Takes over AGA chipset (`DMACON`/`COP1LC`) directly (just like a real A1200). `Esc`/`F9` or top-right depth gadget cleanly flips back to Bloodbench. |

---

## 3. Staged Implementation Plan

### Stage 1 — Always-Live A1200 + True Intuition Screen Depth Flip
**Goal:** Stop pausing/disconnecting the A1200 when Bloodbench is in front; make the top-right screen depth gadget a real Amiga screen switcher with live background Paula audio.

- **Changes (`core/`, `os/`, `native/`, `sebday/amiga/`):**
  1. Keep `amiga_core` ticking when an app/disk is loaded (`emu_running: bool`) even while Bloodbench is the front screen, and mix Paula audio continuously in both native SDL2 (`native/src/main.blood`) and WASM (`sebday/amiga/src/amiga.blood`).
  2. Wire the **top-right screen depth gadget** on Bloodbench's titlebar (and `Left Amiga + M` / `F9`) to emit `OsAction.FlipScreen` when an A1200 screen is active, and show an authentic screen-indicator / live active app name in the top bar (or allow pulling down the front screen to peek behind!).
  3. Add a clean `Stop / Eject` option (e.g. `Icons -> Eject` or `Tools -> Stop A1200` / `Shift+F9`) to halt & silence a background 68k task cleanly when desired.
  4. **Verification:** Launch *OctaMED* (or *State of the Art*), flip back to Bloodbench via depth gadget — music keeps playing smoothly while you open Shell / ReadMe / drag icons on Bloodbench, and flipping forward returns right where the app left off!

### Stage 2 — Bloodstart Intuition Window Bridge (`WIN_68K`)
**Goal:** Real 68k programs calling `intuition.OpenWindow()` on the Workbench screen open as live, draggable, closable windows **inside Bloodbench**.

- **Changes (`core/src/kick/`, `os/src/`):**
  1. **Expose a pure-Blood Window Bridge struct in `core/src/kick/intuition.blood`**:
     - Maintain a table of active Workbench-hosted 68k windows (`KickWinView`: `id`, `x`, `y`, `w`, `h`, `title`, `flags`, `close_gadget`, `depth_gadget`, `size_gadget`, `dirty`, `pixels: Vec<u32>` or pointer into its Chip RAM `RastPort` planar bitmap + screen palette).
     - When `OpenWindow` / `OpenWindowTagList` targets the Workbench screen (no custom `NewWindow.Screen`), register it as a Workbench-hosted window instead of taking over the whole AGA screen!
     - Provide pure-Blood helpers on `Amiga`:
       - `amiga.wb_windows()` -> list of active `WIN_68K` metadata & rendered ARGB client buffers (converting planar `RastPort` + palette to ARGB32 on dirty).
       - `amiga.wb_send_mouse(win_id, rel_x, rel_y, buttons)` -> injects `IDCMP_MOUSEBUTTONS` / `IDCMP_MOUSEMOVE`.
       - `amiga.wb_send_key(win_id, raw_code, qualifier)` -> injects `IDCMP_RAWKEY` / `IDCMP_VANILLAKEY`.
       - `amiga.wb_send_close(win_id)` -> injects `IDCMP_CLOSEWINDOW`.
       - `amiga.wb_send_resize(win_id, w, h)` -> injects `IDCMP_NEWSIZE`.
  2. **Add `WIN_68K` window kind to `os/src/desktop.blood`**:
     - Sync `os.windows` with active `KickWinView`s each frame (create on `OpenWindow`, remove on `CloseWindow`, update title on `SetWindowTitles`).
     - Render each `WIN_68K` with authentic Bloodbench Intuition chrome (respecting Light / Dark / Classic 3.1 palette!) and blit its client ARGB buffer inside the window frame.
     - Route pointer clicks, drags, close gadget clicks, and keyboard input on the focused `WIN_68K` straight back into Bloodstart's IDCMP queue!
  3. **Close top Bloodstart Intuition/Graphics gaps from OS Audit**:
     - `graphics.library` `BltBitMapRastPort`, `AreaEnd`, `Text`, `Draw`, `RectFill`, `SetAPen`/`SetBPen` into window `RastPort`.
     - `intuition.library` `EasyRequestArgs` / `AutoRequest` visual requesters, `ActivateWindow`, `WindowToFront`/`WindowToBack`, `SetWindowTitles`.
     - `exec.library` `FindTask` searching all registered tasks (not just current task).
  4. **Verification:** Write a clean-room 68k test hunk in `core/src/kick/` that calls `OpenLibrary("intuition.library")`, `OpenWindow` on Workbench, draws `"Hello from 68020!"` with `graphics.Text`, responds to a mouse click, and closes cleanly on `IDCMP_CLOSEWINDOW` — verified both in unit tests AND visually inside Bloodbench!

### Stage 3 — Unified DOS / VFS & Shell 68k Execution
**Goal:** Unify Bloodbench's `Vfs` (`RAM:`, `SYS:`, `DF0:`, `Demos:`) with Bloodstart's `dos.library`, so typing a 68k executable name in Bloodbench's `AmigaShell` or double-clicking a 68k tool icon actually `LoadSeg`s and spawns a real 68020 process on Bloodbench!

- **Changes (`core/src/kick/dos.blood`, `os/src/vfs.blood`, `os/src/desktop.blood`):**
  1. Implement `dos.library` `CreateNewProc` / `SystemTagList` / `Execute` + `CD` / `Assign` / `Path` so multiple 68k CLI/WB tools can run concurrently under Bloodstart's preemptive scheduler.
  2. Expose `RAM:` and mounted `DF0:`/`DF1:` volumes bidirectionally between Bloodbench's `Vfs` and Bloodstart's `dos.library` (files written in Bloodbench Shell appear in 68k `dos.Open("RAM:...")` and vice versa!).
  3. Implement real `.info` (`DiskObject`) icon parsing in `icon.library` (`GetDiskObject`) + expose `DF0:`'s files/drawers live as a mounted disk icon on Bloodbench when an OFS/FFS `.adf` is inserted!
  4. In Bloodbench's `AmigaShell`, when a command isn't a shell built-in (`dir`, `list`, `copy`, `avail`, etc.), search `C:` / current dir / `DF0:` for a 68k hunk executable, `LoadSeg` it into `amiga_core`, route its `Output()` handle straight back into the Bloodbench `AmigaShell` window, and let it open `WIN_68K` windows if it calls `OpenWindow`!
  5. **Verification:**
     - Run a real 68k CLI utility from Bloodbench's `AmigaShell` and see its stdout printed right in Bloodbench's Shell.
     - Insert a Workbench/Aminet OFS `.adf` -> see its disk icon appear on Bloodbench, double-click a windowed 68k tool inside its drawer, and run it in a draggable window on Bloodbench!

---

## 4. Non-Negotiable Constraints
1. **100% Clean-Room Only:** Never disassemble, inspect, or copy code/bytes from copyrighted Kickstart or Workbench ROMs/binaries.
2. **100% Pure Blood Core & OS:** `core/` (`amiga_core`) and `os/` (`amigabos`) must have ZERO `extern`, ZERO `std.sys.Fs`/`Stdio`/`Process`, and stay wasm32-clean for `sebday.dev`.
3. **100% Legal Web Distribution:** `/home/seb/Projects/amiblood/disks/` and `/home/seb/Projects/sebday/public/disks/` contain ONLY freely distributable Aminet/demoscene `.adf`s. Do NOT deploy `sebday.dev` (`scripts/deploy.sh`) until Seb signs off on `http://localhost:4322`.
4. **Identical Native + Web Desktop:** Every Bloodbench OS & Bloodstart core improvement must stay synced between `amiblood` and `sebday.dev` (`./scripts/build.sh`).
5. **Naming:** Repo/binary = `amiblood`, ROM = `Bloodstart 40.68`, OS = `Bloodbench release 3.1.0` (no `b`).
6. **Grok Dispatch:** Always use `--model grok-4.7 --reasoning-effort high` (never fast), isolated `--worktree`s with non-overlapping owned files, and commit each verified milestone cleanly.
