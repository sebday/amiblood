# AmiBlood Documentation

Subsystem reference for **AmiBlood 0.1** (A1200 emulator), **Bloodstart 0.1** (clean-room Kickstart 3.1 HLE ROM), and **Bloodbench 0.1** (desktop OS) — written from scratch in pure [Blood](https://blood-lang.org).

## Index

| Document | Covers |
|---|---|
| [architecture.md](architecture.md) | Workspace packages (`hardware/`, `rom/`, `os/`, `native/`, `web/`), 68EC020 + AGA chipset timing, native & WASM hosts |
| [bloodstart.md](bloodstart.md) | Clean-room 512 KB ROM layout, `$Axxx` trap dispatch, Chip RAM base map, bootblock & DOS boot |
| [exec.md](exec.md) | `exec.library` allocator, pools, lists, signals, MsgPorts, interrupts, preemptive tasks, `SetFunction` |
| [dos.md](dos.md) | `dos.library`, OFS/FFS reader/writer, Hunk `LoadSeg`, `PROGDIR:` / `LIBS:` / `DF0:`–`DF2:`, BCPL, save overlays |
| [graphics.md](graphics.md) | `graphics.library` & `layers.library`: AGA `ChipRevBits0`, `InitRastPort`, `ScalerDiv`, Regions, Copper views, Topaz fonts |
| [intuition.md](intuition.md) | `intuition.library` & `gadtools.library`: Screens, Windows, Gadgets, Menus, IDCMP, `AllocRemember`/`FreeRemember` |
| [devices.md](devices.md) | `trackdisk.device`, `timer.device`, `scsi.device`, `input`/`keyboard`/`audio` devices, `utility.library`, CIA/disk resources |
| [whdload.md](whdload.md) | Clean-room `resload` WHDLoad runtime, KickEmu 3.1 support, ZIP launching, `.info` icon decoding |
| [differential_testing.md](differential_testing.md) | Black-box Kickstart 3.1 vs Bloodstart differential harness (`native/src/kick_diff.blood`, `tools/run_kick_diff.sh`) |

## Naming Convention

All Blood source files, helper scripts in `tools/`, and documentation files in `docs/` use `snake_case` (`build_site.sh`, `run_kick_diff.sh`, `kick_diff.blood`, `differential_testing.md`). Disk images in `disks/` and web static assets in `web/public/` use `kebab-case` URLs.
