# dos.library

Implemented across `core/src/kick/dos.blood`, `dos_fs.blood`, `dos_hunk.blood`, and `bcpl.blood`.

## Implemented Subsystems

- **Filesystems (`dos_fs.blood`, `core/src/ofs.blood`)**:
  - Read/write Amiga OFS (`DOS\0`) and FFS (`DOS\1`, `DOS\3`) floppy images across `DF0:`, `DF1:`, and `DF2:`.
  - Host-backed directory volumes (`DH0:`, `DH1:`) and `RAM:` disk support.
  - `NIL:` null device and `CON:`/`RAW:` console handles.
- **Volume & Assign Routing (`dos.blood`, `disk_libs.blood`)**:
  - Assign resolution (`SYS:`, `C:`, `L:`, `S:`, `LIBS:`, `DEVS:`, `FONTS:`, `ENV:`, `PROGDIR:`).
  - `OpenLibrary` checks resident/RAM libraries first, then `LIBS:<name>`, then `PROGDIR:<name>` (allowing apps like *Directory Opus 4* and *DeluxePaint* to load bundled libraries from their own directory).
- **Hunk Loader & Execution (`dos_hunk.blood`, `dos.blood`)**:
  - `LoadSeg`, `NewLoadSeg`, `UnLoadSeg`, `CreateNewProc`, `Execute`, `SystemTagList`, and `S/Startup-Sequence` script parsing.
  - Full relocation support (`HUNK_CODE`, `HUNK_DATA`, `HUNK_BSS`, `HUNK_RELOC32`, `HUNK_DREL32`, `HUNK_OVERLAY`, `HUNK_SYMBOL`/`HUNK_DEBUG` skipping).
- **File, Lock & Pattern APIs (`dos.blood`)**:
  - `Open`, `Close`, `Read`, `Write`, `Seek`, `DeleteFile`, `CreateDir`, `Lock`, `UnLock`, `DupLock`, `ParentDir`, `CurrentDir`, `Examine`, `ExNext`, `Info`, `NameFromLock`, `NameFromFH`, `FilePart`, `PathPart`, `AddPart`, `ParsePattern`/`ParsePatternNoCase`, `MatchPattern`/`MatchPatternNoCase`, `ReadArgs`/`FreeArgs`, `GetVar`/`SetVar`, `IoErr`/`SetIoErr`, `Delay`, `DateStamp`.
- **BCPL Compatibility (`bcpl.blood`)**: Global vector table and BCPL calling-convention trampolines for legacy 1.3/2.0 utilities.
- **Save Overlays (`native/src/main.blood`)**: Writes to bundled `.adf` disks flush transparently to per-disk overlay files so game preferences and high scores persist without modifying bundled assets.

## Tests

- Unit tests: `core/src/kick/dos_tests.blood`.
- Integration tests: `native/src/harness_tests.blood` (Deluxe Galaga prefs/save overlay, OctaMED 3-disk `DF0:`–`DF2:`, DeluxePaint V picture load/save).
