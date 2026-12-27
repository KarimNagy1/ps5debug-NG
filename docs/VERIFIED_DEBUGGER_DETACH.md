# ps5debug-NG verified-detach protocol contract

Status: **server-owned process-stop release fix and expanded host contract tests are implemented on `feature/verified-debugger-detach-v1`. CI and controlled PS5 hardware acceptance for this revision are pending.**

This extension is required before ModestDresser's 01.003.001 stopped-process four-site transaction may report that the title was safely resumed and detached. The legacy `CMD_DEBUG_DETACH` acknowledgement remains unverified.

## Confirmed v1.3.4 failure mode

The audited server path cleared `g_debug_attached`, `curdbgctx`, `curdbgcli`, and the owning service's `debugging` flag before attempting application resume and kernel `PT_DETACH`. It ignored both results and sent `CMD_SUCCESS` unconditionally. Once the connection closed, `free_client()` could therefore skip cleanup or discard the only recovery context.

## Versioned command

- Opcode: `CMD_DEBUG_DETACH_VERIFIED = 0xBDBB0014`.
- Request body: empty.
- First response word: the normal bit-swapped `CMD_SUCCESS` status means only that the versioned record follows. It is **not** proof that teardown completed.
- Follow the status word with exactly 32 raw little-endian bytes of `struct cmd_debug_detach_result`.
- An unauthorized caller receives `CMD_ERROR` and no record.

The packed record layout is:

| Offset | Size | Field |
|---:|---:|---|
| 0x00 | 4 | magic `0x31564447` (`GVD1`) |
| 0x04 | 2 | protocol version (1) |
| 0x06 | 2 | record size (32) |
| 0x08 | 4 | result flags |
| 0x0C | 4 | target PID |
| 0x10 | 4 | process resume/release return code |
| 0x14 | 4 | process resume/release errno captured immediately |
| 0x18 | 4 | kernel `PT_DETACH` return code |
| 0x1C | 4 | kernel `PT_DETACH` errno captured immediately |

## Result flags and acceptance

| Bit | Name | Meaning |
|---:|---|---|
| 0 | `RESUME_ATTEMPTED` | The operation that releases the stopped title was attempted. |
| 1 | `RESUME_OK` | The title was successfully released/resumed. |
| 2 | `PTRACE_ATTEMPTED` | Kernel `PT_DETACH` was attempted. |
| 3 | `PTRACE_OK` | Kernel `PT_DETACH` returned success. |
| 4 | `TARGET_GONE` | Target PID was confirmed gone (`ESRCH`); diagnostic/terminal only. |

Bits outside `0x1F` are invalid. The client must reject a truncated record, wrong magic/version/size/PID, reserved bits, or any nonzero syscall return code. Verified live detach requires bits 0–3 all set, bit 4 clear, and both return codes equal to zero.

`TARGET_GONE` is a terminal server-cleanup outcome, not proof that a live title resumed. ModestDresser must reject it as a successful live-title detach.

Cleanup has no separate wire flag in v1. The server enforces the ordering invariant: it does not attempt or record application resume or `PT_DETACH` until breakpoint, watchpoint/page-guard and per-thread debug-register cleanup has completed. A cleanup failure returns a partial result without all bits 0–3, so the client cannot accept it.

## Retry and ownership semantics

The teardown engine tracks completed stages and the server-owned stop PID for the single active debugger session:

1. Restore saved software-breakpoint bytes and verify them by reading them back.
2. Sweep and stop the target, then fail closed if breakpoint-related thread state cannot be verified. Execution-watchpoint saved-byte state is retained until this entire cleanup stage commits, so a failed LWP sweep can safely retry the same address.
3. Restore software page guards and hardware debug registers, checking failures rather than clearing state unconditionally. The existing remote-`mprotect` path is allowed only for the attached PID during this cleanup window; it borrows the teardown thread's already-held debugger-arbiter ownership instead of recursively locking the non-recursive mutex, and after each RPC the debugger phase returns to `DETACHING`.
4. Select the release method from the active session state:
   - For a PID explicitly stopped by this server's `CMD_DEBUG_PROCESS_STOP` and still held in its matching ptrace wait-stop, do **not** call `sceApplicationContinue()`. That API can return `EBUSY` because this is a ptrace stop, not an application-suspend state. After cleanup and stop verification, call `PT_DETACH` directly; that single operation releases/resumes the ptrace-stopped process and detaches it. The result records both logical resume and ptrace stages as attempted, copies the same syscall return code/errno into both result pairs, and marks both successful only when `PT_DETACH` returns zero.
   - For ordinary debugger sessions that were not stopped through the server-owned process-stop command, retain the existing sequence: application resume, then stop the target again, then `PT_DETACH`.
5. Keep the server-owned stop PID marker with the debugger session across partial failures. A retry must use the same direct `PT_DETACH` release path rather than re-attempting `sceApplicationContinue()`. Clear the marker only after the target is independently resumed, verified detached, or confirmed gone.

Successful stages are retained across retries. If cleanup fails, resume and detach are not attempted. If resume fails, `PT_DETACH` is not attempted. If resume succeeds but `PT_DETACH` fails, the next attempt does not repeat resume. The server does not clear `g_debug_attached`, owner pointers, callback socket, breakpoint/watchpoint state, or the owner client slot on partial failure. It marks the session broken and suspends normal debug-event polling.

If the owner connection closes while teardown is incomplete, its client slot and debugger context remain quarantined. Another connected client can issue the verified command to retry; the slot is released only after the session reaches a terminal server-cleanup outcome. The per-slot `g_client_free_active` guard prevents a recovery request from clearing or reusing a slot while its original `free_client()` thread is still unwinding. The failed-disconnect path rechecks slot state while clearing that guard, so a recovery that completes in the unlock-to-return window does not leave a permanently occupied slot. Completed results are cached until the next attach, allowing a lost response to be retrieved without redoing the operation.

## Legacy compatibility

`CMD_DEBUG_DETACH = 0xBDBB0002` retains its historical status-word framing and acknowledgement semantics for existing clients. Its `CMD_SUCCESS` must **never** be interpreted as verified teardown. New clients must use `CMD_DEBUG_DETACH_VERIFIED`; they must not fall back to the legacy command when the new opcode is unsupported.

## Validation scope and latest CI

The latest server-source revision was built by both the push and draft-PR workflows on Ubuntu 22.04 with Clang/LLD 18.1.8:

- Draft PR workflow: [run 52038473159](https://github.com/KarimNagy1/ps5debug-NG/actions/runs/52038473159) — **passed**.
- The expanded contract runner is expected to report `verified detach contract: 6 groups passed` under AddressSanitizer and UndefinedBehaviorSanitizer after this revision's CI succeeds.
- Debugger and installer PS5 ELF compiled and passed `file` / `readelf` validation: **4,076,024 bytes**.
- ELF SHA-256: `992c63c4cbed76626b9297e9a1a38562ccafc0e269d4297ffff986854430bab2`.
- Test-stage artifact: [artifact 17947183906](https://github.com/KarimNagy1/ps5debug-NG/actions/runs/52038473159/artifacts/17947183906); ZIP SHA-256 `0f661df39b7637c68508bbfe8512a13098a8eae4b1d83114cd9a97e6f73867e6`; expiry 2027-01-10.

These results prove source-level contract tests and payload compilation only. **No live PS5 debugger attach/detach, application-resume, retry/disconnect-recovery, or GTA VI gameplay acceptance has been performed.** The artifact is test-stage, not a validated debugger release.
