# intuition.library & gadtools.library

Implemented across `core/src/kick/intuition.blood`, `intuition_idcmp.blood`, `intuition_menus.blood`, and `libs_extra.blood` (GadTools, ASL, Workbench, Icon).

## Implemented Subsystems

- **Screens & Windows (`intuition.blood`)**:
  - `OpenScreen`, `OpenScreenTagList`, `CloseScreen`, `MoveScreen`, `ScreenToFront`, `ScreenToBack`, `WBenchToFront`, `LockPubScreen`, `UnlockPubScreen`, `GetDefaultPubScreen`, `OpenWorkBench`, `CloseWorkBench`, `GetScreenData`, `MakeScreen`, `RethinkDisplay`, `ShowTitle`, `ViewAddress`.
  - `OpenWindow`, `OpenWindowTagList`, `CloseWindow`, `WindowToFront`, `WindowToBack`, `MoveWindow`, `SizeWindow`, `ChangeWindowBox`, `SetWindowTitles`, `ActivateWindow`, `RefreshWindowFrame`, `BeginRefresh`, `EndRefresh`, `SetPointer`.
- **Gadgets, Rendering & Menus (`intuition.blood`, `intuition_menus.blood`)**:
  - `AddGadget`, `RemoveGadget`, `RemoveGList`, `RefreshGadgets`, `RefreshGList`, `DrawBorder`, `DrawImage`, `PrintIText`, `IntuiTextLength`, `SetMenuStrip`, `ClearMenuStrip`, `ResetMenuStrip`, `ItemAddress`, `OffMenu`, `OnMenu`, `EasyRequestArgs`, `AutoRequest`, `DisplayAlert`.
  - Interactive pull-down menu rendering and hit testing directly in the live framebuffer (`intui_draw_menu_overlay`).
- **Memory & Timing Helpers (`intuition.blood`)**:
  - `AllocRemember` (`-396`) and `FreeRemember` (`-408`) using standard 12-byte linked `Remember` nodes (`NextRemember`, `RememberSize`, `Memory`), zeroing `*rememberKey` on free.
  - `CurrentTime`, `GetScreenDrawInfo`/`FreeScreenDrawInfo`, `NewObjectA`/`DisposeObject`/`SetGadgetAttrsA`.
- **IDCMP Input Routing (`intuition_idcmp.blood`)**:
  - Synthesizes `IDCMP_MOUSEBUTTONS`, `IDCMP_MOUSEMOVE`, `IDCMP_RAWKEY`, `IDCMP_VANILLAKEY`, `IDCMP_MENUPICK`, `IDCMP_GADGETUP`/`DOWN`, `IDCMP_CLOSEWINDOW`, and `IDCMP_INTUITICKS` from live CIA/Denise input state.
  - Direct pointer coordinates (`intui_mouse_x`/`y`) enable exact 1:1 browser pointer lock on Bloodstart apps (*DeluxePaint V*, *OctaMED*) without drift.

## Known Differences from Kickstart 3.1

- Cold-boot default font for `IntuiText` with `ITextFont == NULL`: Kickstart 3.1 defaults to 60-column Topaz 9 (`10×9`) until Preferences loads 80-column Topaz 8; Bloodstart defaults directly to Topaz 8 (`8×8`). When an explicit `TextAttr` is passed in `ITextFont`, both match identically.

## Tests

- Unit tests: `core/src/kick/intuition_tests.blood`.
- Kickstart 3.1 differential probe: `layers and intuition` suite in `native/src/kick_diff.blood`.
- App regressions: `tools/test_apps.sh` (DeluxePaint V menus, brush drawing, ASL file requester, OctaMED GUI).
