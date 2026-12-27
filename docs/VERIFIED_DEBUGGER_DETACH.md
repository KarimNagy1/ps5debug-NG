# ps5debug-NG verified detach contract

Status: **protocol definition and compatibility dispatch are being developed on the fork branch. The teardown engine is not yet accepted as verified.**

## New additive command

- Opcode: `CMD_DEBUG_DETACH_VERIFIED = 0xBDBB0014`.
- Request body: empty.
- Response: one normal status word followed by exactly 32 raw bytes of `struct cmd_debug_detach_result`. A `CMD_SUCCESS` status means only that the result record follows; the record's flags determine whether teardown actually completed.
- Legacy `CMD_DEBUG_DETACH = 0xBDBB0002` remains unchanged for existing clients.

The 32-byte record is little-endian and packed:

| Offset | Type | Field |
|---:|---|---|
| 0x00 | uint32_t | magic `0x31564447` (`GVD1`) |
| 0x04 | uint16_t | version (1) |
| 0x06 | uint16_t | record size (32) |
| 0x08 | uint32_t | result flags |
| 0x0C | uint32_t | target PID |
| 0x10 | int32_t | application-resume return code |
| 0x14 | int32_t | application-resume errno |
| 0x18 | int32_t | kernel `PT_DETACH` return code |
| 0x1C | int32_t | kernel `PT_DETACH` errno |

Flags: bit 0 resume attempted; bit 1 resume succeeded; bit 2 `PT_DETACH` attempted; bit 3 `PT_DETACH` succeeded; bit 4 target already gone; bit 5 all debugger cleanup succeeded. Reserved bits are invalid.

A consumer must reject malformed, truncated, wrong-PID, wrong-version, wrong-size, or reserved-bit records. Full success requires bits 0,1,2,3,5 and both syscall return codes zero, with bit 4 clear. A dead target is a distinct outcome, not a successful live-title resume/detach.

## Required implementation invariants

1. Do not clear `g_debug_attached`, `curdbgctx`, `curdbgcli`, or the owner's `svc->debugging` flag until all required cleanup and final syscalls succeed.
2. Track per-session progress for cleanup, application resume, and ptrace detach. A successful stage must not be repeated blindly on retry.
3. Capture syscall return and errno immediately.
4. On partial failure, preserve the session and owning client slot. A retry on the same connection must be possible.
5. Disconnect with incomplete teardown must leave the debugger context pinned and prevent the client slot from being reused. It must not call `memset(svc, 0, ...)` while the old debugger context is still active.
6. Breakpoint byte restoration, software-watchpoint byte/page restoration, and per-thread debug-register clearing must be accounted for. Existing helpers currently have void/unchecked paths; the implementation must either make those operations report success or mark cleanup unverified. It must never clear their state records on an unverified restoration.
7. The legacy command may keep its historical best-effort semantics, but it must not be used to claim verified teardown.
8. Host tests must cover resume failure, ptrace failure, each partial-retry path, cleanup failure, client disconnect, target exit, malformed records, and idempotent repeated requests.

This is a wire contract, not a claim that all lifecycle requirements have already been implemented. See the implementation progress in this branch and its tests.
