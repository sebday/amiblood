# Architecture

AmiBlood is a five-package Blood workspace (`workspace.blood`) targeting both native Linux (`SDL2` + `OpenGL 3.3`) and `wasm32-unknown-unknown` (`WebGL2` + `WebAudio`, zero user JS).

## Packages

| Package | Path | Capabilities | Role |
|---|---|---|---|
| `bloodhard` | `hardware/` | Pure (`caps: []`) | Pure A1200 hardware: 68EC020 CPU, OCS/ECS/AGA chipset, Paula, CIA-A/B, floppy/IDE (zero ROM coupling) |
| `bloodstart` | `rom/` | Pure (`caps: []`) | Bloodstart 0.2 clean-room Kickstart 3.1 HLE ROM, WHDLoad runtime, and assembled `Amiga` machine |
| `bloodos` | `os/` | Pure (`caps: []`) | Bloodbench 0.2 desktop OS (640×256 PAL HiRes, Intuition chrome, VFS, `.info` decoder, shell) |
| `amiblood` | `native/` | Host SDL2/GL/FS/Ctl | Native desktop app (`./amiblood`), headless testbench, MP4+AAC recorder, Kickstart diff harness |
| `amiblood_web` | `web/` | Pure WASM (`caps: []`) | `amiblood.dev` WebAssembly island + SSG (`web/site/`) |

## Hardware Timing & Chipset Model

- **CPU (`hardware/src/cpu.blood`)**: Motorola 68EC020 core running at 4× chipset clock speed in A1200 mode, with scanline cycle-debt carryover (`rom/src/machine.blood`) to keep CIA E-clock timing accurate.
- **Memory map (`hardware/src/bus.blood`)**: 2 MB Chip RAM (`$000000..$1FFFFF`), 8 MB Zorro II/trapdoor Fast RAM (`$200000..$9FFFFF`), 512 KB Kickstart ROM (`$F80000..$FFFFFF`) with OVL boot alias at `$000000`.
- **Display (`hardware/src/denise.blood`, `hardware/src/copper.blood`, `hardware/src/blitter.blood`)**:
  - Sub-scanline Copper `WAIT`/`SKIP`/`MOVE` replay per scanline.
  - AGA `FMODE` 32-/64-bit bitplane fetches obeying the real Alice `$D8` hardware hard-stop (`Custom.bpl_fetch_words`).
  - Lisa unaligned `DDFSTRT` shifter phase handling, `HAM6`/`HAM8`, Dual Playfield (`DBLPF`) with `BPLCON2` priority, `BPLCON4` palette banks & `BPLAM`, 16-/32-/64-bit sprites with DMA-chained mid-line multiplexing, PAL overscan up to 273+ lines, and `LACE` interlace field weaving.
  - Hardware Sprite 0 framebuffer position latching (`spr0_valid`, `spr0_x/y/w/h`) so web frontends can lock hardware cursors 1:1 with a 3-frame in-flight FIFO (deadbeat across 0-, 1-, and 2-frame VBlank delays).
- **Audio & I/O (`hardware/src/paula.blood`, `hardware/src/cia.blood`, `hardware/src/floppy.blood`, `hardware/src/ide.blood`)**:
  - Per-scanline Paula 4-channel DMA mixing + CIA-A LED low-pass filter (`PRA` bit 1).
  - Level-sensitive CIA-A/B timers, keyboard serial shift register (`SP` IRQ + `INT_PORTS`), and 3 floppy drives (`DF0:`–`DF2:`) plus Gayle IDE/RDB hard disk support.
