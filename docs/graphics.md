# graphics.library & layers.library

Implemented across `core/src/kick/graphics.blood`, `gfx_draw.blood`, `gfx_topaz.blood`, and `layers.blood`.

## Implemented Subsystems

- **Chipset & Display Database (`graphics.blood`)**:
  - `GfxBase->ChipRevBits0` (`+$EC`) = `0x1F` (`GFXF_AA_MLISA | GFXF_AA_LISA | GFXF_AA_ALICE | HR_DENISE | HR_AGNUS`), and `SetChipRev` (`-888`).
  - `InitView`, `InitVPort`, `MakeVPort`, `MrgCop`, `LoadView`, `WaitTOF`, `WaitBOVP`, `VBeamPos`, `FreeVPortCopLists`.
  - `FindDisplayInfo`, `NextDisplayInfo`, `GetDisplayInfoData`, `GetVPModeID`, `ModeNotAvailable`, `BestModeIDA`, `VideoControl`, `OpenMonitor`, `CloseMonitor`.
  - `GetColorMap`, `FreeColorMap`, `LoadRGB4`, `SetRGB4`, `GetRGB4`, `LoadRGB32`, `SetRGB32`, `GetRGB32`, `ObtainBestPenA`.
- **BitMaps, RastPorts & Drawing (`gfx_draw.blood`, `graphics.blood`)**:
  - `InitBitMap`, `AllocBitMap`, `FreeBitMap`, `GetBitMapAttr`, `AllocRaster`, `FreeRaster`.
  - `InitRastPort`, `SetAPen`, `SetBPen`, `SetDrMd`, `SetABPenDrMd`, `SetOutlinePen`, `SetWriteMask`, `SetMaxPen`, `GetAPen`, `GetDrMd`.
  - `Move`, `Draw`, `RectFill`, `EraseRect`, `SetRast`, `ReadPixel`, `WritePixel`, `AreaMove`/`AreaDraw`/`AreaEnd`, `BltBitMap`, `BltBitMapRastPort`, `ClipBlit`, `BltTemplate`, `BltClear`, `ScrollRaster`, `ScrollRasterBF`, `OwnBlitter`/`DisownBlitter`/`WaitBlit`.
- **Scaling & Regions (`graphics.blood`)**:
  - `ScalerDiv` (`-684`): exact Kickstart 3.1 rounding (`(factor * num + denom - 1 - num/2) / denom` when shrinking, `(factor * num + denom/2) / denom` when growing).
  - `NewRegion` (`-516`), `OrRectRegion` (`-510`), `ClearRectRegion` (`-522`), `ClearRegion` (`-528`), `DisposeRegion` (`-534`).
- **Fonts (`gfx_topaz.blood`)**: Built-in clean-room Topaz 8 (`8×8`) and Topaz 9 (`10×9`) ROM fonts (`OpenFont`, `CloseFont`, `SetFont`, `Text`, `TextLength`, `FontExtent`, `AskSoftStyle`, `SetSoftStyle`).
- **Layers (`layers.blood`)**: `InitLayers`, `NewLayerInfo`, `DisposeLayerInfo`, `CreateUpfrontLayer`, `CreateBehindLayer`, `UpfrontLayer`, `BehindLayer`, `MoveLayer`, `SizeLayer`, `DeleteLayer`, `LockLayer`, `UnlockLayer`, `LockLayers`, `UnlockLayers`, `WhichLayer`.

## Verified Kickstart 3.1 Quirks (via Differential Harness)

- **`InitRastPort` clears only 78 bytes**: Bytes `78..99` behind `RastPort` are left untouched so older 1.2/1.3 programs that allocate a 78-byte `RastPort` are never corrupted.
- **`InitRastPort` default pens**: `Mask = 0xFF`, `FgPen = 0xFF` (`-1`), `BgPen = 0x00`, `AOlPen = 0xFF` (`-1`), `DrawMode = JAM2 (1)`, `LinePtrn = 0xFFFF`.
- **`InitBitMap` row alignment**: `BytesPerRow` rounds up to a 16-bit word boundary (`((width + 15) >> 4) * 2`).

## Tests

- Unit tests: `core/src/kick/gfx_tests.blood`.
- Kickstart 3.1 differential probes: `graphics.library` and `layers and intuition` suites in `native/src/kick_diff.blood`.
