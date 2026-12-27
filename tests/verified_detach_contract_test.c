// SPDX-License-Identifier: GPL-3.0-only

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "verified_detach.h"
#include "debug_stopped_session.h"
#include "protocol.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static int test_wire_layout(void) {
    CHECK(sizeof(struct cmd_debug_detach_result) == 32);
    CHECK(offsetof(struct cmd_debug_detach_result, magic) == 0);
    CHECK(offsetof(struct cmd_debug_detach_result, version) == 4);
    CHECK(offsetof(struct cmd_debug_detach_result, size) == 6);
    CHECK(offsetof(struct cmd_debug_detach_result, flags) == 8);
    CHECK(offsetof(struct cmd_debug_detach_result, pid) == 12);
    CHECK(offsetof(struct cmd_debug_detach_result, resume_rc) == 16);
    CHECK(offsetof(struct cmd_debug_detach_result, resume_errno) == 20);
    CHECK(offsetof(struct cmd_debug_detach_result, ptrace_rc) == 24);
    CHECK(offsetof(struct cmd_debug_detach_result, ptrace_errno) == 28);
    return 0;
}

static int test_live_detach_requires_all_stages(void) {
    struct cmd_debug_detach_result result;
    debug_detach_result_init(&result, 4242);

    CHECK(debug_detach_result_is_valid(&result));
    CHECK(!debug_detach_result_is_complete(&result));

    result.flags = DBG_DETACH_F_RESUME_ATTEMPTED;
    result.resume_rc = -1;
    result.resume_errno = 5;
    CHECK(debug_detach_result_is_valid(&result));
    CHECK(!debug_detach_result_is_complete(&result));

    result.flags |= DBG_DETACH_F_RESUME_OK;
    result.resume_rc = 0;
    result.flags |= DBG_DETACH_F_PTRACE_ATTEMPTED;
    result.ptrace_rc = -1;
    result.ptrace_errno = 16;
    CHECK(!debug_detach_result_is_complete(&result));

    /* A retry may complete the failed ptrace stage without re-running resume. */
    result.flags |= DBG_DETACH_F_PTRACE_OK;
    result.ptrace_rc = 0;
    result.ptrace_errno = 0;
    CHECK(debug_detach_result_is_valid(&result));
    CHECK(debug_detach_result_is_complete(&result));

    result.resume_rc = -1;
    CHECK(!debug_detach_result_is_valid(&result));
    result.resume_rc = 0;
    result.ptrace_rc = -1;
    CHECK(!debug_detach_result_is_valid(&result));
    return 0;
}

static int test_target_gone_is_terminal_but_not_live_success(void) {
    struct cmd_debug_detach_result result;
    debug_detach_result_init(&result, 4242);

    result.flags = DBG_DETACH_F_TARGET_GONE;
    CHECK(debug_detach_result_is_valid(&result));
    CHECK(debug_detach_result_is_complete(&result));
    CHECK(!(result.flags & DBG_DETACH_F_RESUME_OK));
    CHECK(!(result.flags & DBG_DETACH_F_PTRACE_OK));
    return 0;
}

static int test_malformed_results_are_rejected(void) {
    struct cmd_debug_detach_result result;
    debug_detach_result_init(&result, 4242);

    result.magic ^= 1u;
    CHECK(!debug_detach_result_is_valid(&result));
    debug_detach_result_init(&result, 4242);

    result.version++;
    CHECK(!debug_detach_result_is_valid(&result));
    debug_detach_result_init(&result, 4242);

    result.size--;
    CHECK(!debug_detach_result_is_valid(&result));
    debug_detach_result_init(&result, 4242);

    result.flags = 0x80000000u;
    CHECK(!debug_detach_result_is_valid(&result));
    debug_detach_result_init(&result, 4242);

    result.flags = DBG_DETACH_F_RESUME_OK;
    CHECK(!debug_detach_result_is_valid(&result));
    debug_detach_result_init(&result, 4242);

    result.flags = DBG_DETACH_F_PTRACE_OK;
    CHECK(!debug_detach_result_is_valid(&result));
    return 0;
}

static int test_stopped_session_commands_require_exact_owner(void) {
    CHECK(sizeof(struct cmd_debug_proc_alloc_stopped_packet) == 12u);
    CHECK(sizeof(struct cmd_debug_proc_read_stopped_packet) == 16u);
    CHECK(CMD_DEBUG_PROC_READ_STOPPED == 0xBDBB0018u);
    CHECK(CMD_DEBUG_PROC_READ_STOPPED_MAX == 0x10000u);
    CHECK(CMD_DEBUG_PROC_WRITE_STOPPED_MAX == 0x40000u);
    CHECK(sizeof(struct cmd_debug_proc_write_stopped_packet) == 16u);
    CHECK(CMD_DEBUG_PROC_ALLOC_STOPPED == 0xBDBB0015u);
    CHECK(CMD_DEBUG_PROC_WRITE_STOPPED == 0xBDBB0016u);
    CHECK(CMD_DEBUG_VALIDATE_STOPPED == 0xBDBB0017u);
    CHECK(sizeof(struct cmd_debug_validate_stopped_packet) == 4u);

    CHECK(debug_stopped_session_is_owned(
        1u, 3u, 3u, 4242u, 4242u, 4242u, 0x11u));
    CHECK(!debug_stopped_session_is_owned(
        0u, 3u, 3u, 4242u, 4242u, 4242u, 0x11u));
    CHECK(!debug_stopped_session_is_owned(
        1u, 2u, 3u, 4242u, 4242u, 4242u, 0x11u));
    CHECK(!debug_stopped_session_is_owned(
        1u, 3u, 3u, 4243u, 4242u, 4242u, 0x11u));
    CHECK(!debug_stopped_session_is_owned(
        1u, 3u, 3u, 4242u, 4242u, 4243u, 0x11u));
    CHECK(!debug_stopped_session_is_owned(
        1u, 3u, 3u, 4242u, 4242u, 4242u, 0x05u));
    return 0;
}

static int test_owned_stop_pid_is_exact(void) {
    CHECK(debug_detach_owned_stop_matches(4242u, 4242u));
    CHECK(!debug_detach_owned_stop_matches(4242u, 4243u));
    CHECK(!debug_detach_owned_stop_matches(4242u, 0u));
    CHECK(!debug_detach_owned_stop_matches(0u, 4242u));
    return 0;
}

static int test_ptrace_detach_atomically_releases_owned_stop(void) {
    struct cmd_debug_detach_result result;
    const uint32_t all_stages =
        DBG_DETACH_F_RESUME_ATTEMPTED | DBG_DETACH_F_RESUME_OK |
        DBG_DETACH_F_PTRACE_ATTEMPTED | DBG_DETACH_F_PTRACE_OK;

    debug_detach_result_init(&result, 4242u);
    debug_detach_result_record_ptrace_release(&result, -1, 16);
    CHECK(debug_detach_result_is_valid(&result));
    CHECK((result.flags & all_stages) ==
          (DBG_DETACH_F_RESUME_ATTEMPTED |
           DBG_DETACH_F_PTRACE_ATTEMPTED));
    CHECK(result.resume_rc == -1 && result.resume_errno == 16);
    CHECK(result.ptrace_rc == -1 && result.ptrace_errno == 16);
    CHECK(!debug_detach_result_is_complete(&result));

    /* A retry repeats the atomic PT_DETACH release and replaces the failure. */
    debug_detach_result_record_ptrace_release(&result, 0, 0);
    CHECK(debug_detach_result_is_valid(&result));
    CHECK((result.flags & all_stages) == all_stages);
    CHECK(result.resume_rc == 0 && result.resume_errno == 0);
    CHECK(result.ptrace_rc == 0 && result.ptrace_errno == 0);
    CHECK(debug_detach_result_is_complete(&result));
    return 0;
}

int main(void) {
    if (test_wire_layout()
        || test_live_detach_requires_all_stages()
        || test_target_gone_is_terminal_but_not_live_success()
        || test_malformed_results_are_rejected()
        || test_owned_stop_pid_is_exact()
        || test_stopped_session_commands_require_exact_owner()
        || test_ptrace_detach_atomically_releases_owned_stop())
        return 1;

    puts("verified debugger contract: 7 groups passed");
    return 0;
}
