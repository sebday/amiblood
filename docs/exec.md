# exec.library

Implemented across `core/src/kick/exec.blood`, `exec_mem.blood`, `exec_list.blood`, `exec_signal.blood`, `exec_tasks.blood`, `exec_io.blood`, `exec_irq.blood`, and `rawfmt.blood`.

## Implemented Subsystems

- **Memory (`exec_mem.blood`)**: Free-list allocator across 2 MB Chip RAM and 8 MB Fast RAM (`AllocMem`, `FreeMem`, `AllocAbs`, `AllocVec`, `FreeVec`, `AvailMem`, `TypeOfMem`, `CopyMem`, `CopyMemQuick`, `AllocEntry`, `FreeEntry`, `CreatePool`, `DeletePool`, `AllocPooled`, `FreePooled`). Supports `MEMF_CHIP`, `MEMF_FAST`, `MEMF_CLEAR`, `MEMF_LARGEST`, and 8-byte alignment with coalescing on free.
- **Lists (`exec_list.blood`)**: `NewList`, `Insert`, `AddHead`, `AddTail`, `Remove`, `RemHead`, `RemTail`, `Enqueue` (signed priority ordering), `FindName`.
- **Signals, Ports & Semaphores (`exec_signal.blood`)**: `AllocSignal`, `FreeSignal`, `SetSignal`, `Signal`, `Wait`, `CreateMsgPort`, `DeleteMsgPort`, `AddPort`, `RemPort`, `FindPort`, `PutMsg`, `GetMsg`, `ReplyMsg`, `WaitPort`, `InitSemaphore`, `ObtainSemaphore`, `ReleaseSemaphore`, `FindSemaphore`, `AddSemaphore`, `RemSemaphore`.
- **Tasks & Scheduling (`exec_tasks.blood`)**: `FindTask`, `AddTask`, `RemTask`, `SetTaskPri`, `Disable`/`Enable`, `Forbid`/`Permit`, `Supervisor`, `SuperState`, `UserState`, and preemptive 68020 context switching.
- **Libraries & Devices (`exec.blood`, `exec_io.blood`, `disk_libs.blood`)**: `OpenLibrary`, `OldOpenLibrary`, `CloseLibrary`, `AddLibrary`, `OpenDevice`, `CloseDevice`, `DoIO`, `SendIO`, `CheckIO`, `WaitIO`, `AbortIO`, `CreateIORequest`, `DeleteIORequest`, `SetFunction`, `FindResident`, `InitResident`, `MakeLibrary`, `RawDoFmt`.
- **Interrupts (`exec_irq.blood`)**: `SetIntVector`, `AddIntServer`, `RemIntServer` across VBlank, Copper, Blitter, Paula audio, and CIA-A/B chains.

## Verified Edge Cases

- `AllocMem(0, ...)` returns `0` cleanly.
- `TypeOfMem` reports `MEMF_CHIP` (`0x02`) for Chip RAM allocations.
- `Enqueue` orders nodes strictly by signed `ln_Pri` descending.
- `Disable`/`Enable`/`Forbid`/`Permit` LVOs match exact NDK offsets (`-120/-126/-132/-138`).

## Tests

- Unit tests: `core/src/kick/kick_tests.blood`, `core/src/kick/rawfmt_tests.blood`, `core/src/kick/disk_libs_tests.blood`.
- Kickstart 3.1 differential probe: `Kickstart vs Bloodstart: exec.library differential probe` in `native/src/kick_diff.blood`.
