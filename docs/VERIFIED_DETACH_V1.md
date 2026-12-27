# Verified detach protocol v1

Status: source implementation on `feature/verified-debugger-detach-v1`; host contract tests are included. A PS5 payload build and hardware acceptance have **not** yet been completed.

## Purpose

The legacy `CMD_DEBUG_DETACH` (`0xBDBB0002`) used a single status response that could report success even when the debugger's application-resume or kernel `PT_DETACH` operation failed. The server now has an additive, versioned command:

- `CMD_DEBUG_DETACH_VERIFIED`: `0xBDBB0014`
- Request body: empty.
- Response: exactly one 32-byte `cmd_debug_detach_result`, with **no leading status word**.

The legacy command is also fail-closed: it returns `CMD_ERROR` unless the same completion criteria are met.

## Result layout

All fields are little-endian, matching the PS5 x86-64 payload.

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | `magic` = `0x31564447` (`GVD1`) |
| 4 | 2 | `version` = 1 |
| 6 | 2 | `size` = 32 |
| 8 | 4 | `flags` |
| 12 | 4 | `pid` |
| 16 | 4 | `resume_rc` |
| 20 | 4 | `resume_errno` |
| 24 | 4 | `ptrace_rc` |
| 28 | 4 | `ptrace_errno` |

The C definition is guarded by a compile-time 32-byte size assertion in `common/include/protocol.h`.

## Flags

| Bit | Name | Meaning |
|---:|---|---|
| 0 | `RESUME_ATTEMPTED` | The application-resume operation was attempted. |
| 1 | `RESUME_OK` | The application-resume operation returned success. |
| 2 | `PTRACE_ATTEMPTED` | The final kernel `PT_DETACH` was attempted. |
| 3 | `PTRACE_OK` | `PT_DETACH` returned success. |
| 4 | `TARGET_GONE` | `kill(pid, 0)` confirmed that the target PID no longer exists (`ESRCH`). |
| 5 | `CLEANUP_OK` | Target-side debugger state restoration completed, or the target was confirmed gone. |

`resume_rc` reports the return from the app-ID/resume call. `ptrace_rc` reports the most recent ptrace/cleanup failure until the final detach is attempted; when `PTRACE_ATTEMPTED` is set, it reports the final `PT_DETACH` result. The paired errno fields are captured immediately after the reported operation. A zero return is required for each corresponding `*_OK` flag.

## Completion rule

A client may treat the result as a completed detach only when the metadata and flags validate and:

```
CLEANUP_OK &&
(
    TARGET_GONE ||
    (RESUME_OK && PTRACE_OK)
)
```

`TARGET_GONE` is a terminal cleanup condition, **not** evidence that a live game process resumed. A client that needs to continue patching a running game must reject a result containing `TARGET_GONE`.

For a live target, saved software-breakpoint bytes are restored and read back, the INT3/LWP sweep is checked, software page guards are restored with checked PTE/mprotect operations, and hardware debug registers are cleared with an error-checked fallback. `CLEANUP_OK` is not set until this stage succeeds.

## Retry and ownership rules

The server retains successful resume/detach stage flags across retries. If cleanup is incomplete, it repeats only idempotent restoration steps; if resume succeeded but `PT_DETACH` failed, it retries the detach stage; if `PT_DETACH` succeeded but resume failed, it retries the app-resume stage.

The server does not clear `g_debug_attached`, owner pointers, callback socket, breakpoint/watchpoint state, or the owner client slot on an incomplete result. The session moves to `DEBUG_PHASE_BROKEN` and ordinary debugger-event polling stops. The original owner may retry on its connection. If that connection has closed, its client slot remains quarantined and another connected client may issue the verified-detach command to retry. The slot is released only after completion.

A successful result is cached for repeat requests until the next attach, so a lost response can be recovered without repeating an already completed teardown.

## Validation scope

`tests/run_verified_detach_contract_tests.sh` checks the wire layout, malformed-result rejection, target-gone semantics and retry completion policy. These tests validate the protocol contract only. They do not substitute for a PS5 payload build, debugger-source integration tests, or controlled hardware validation.
