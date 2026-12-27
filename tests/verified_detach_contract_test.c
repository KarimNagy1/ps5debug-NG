// SPDX-License-Identifier: GPL-3.0-only

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "verified_detach.h"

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

    result.flags = DBG_DETACH_F_CLEANUP_OK;
    CHECK(!debug_detach_result_is_complete(&result));

    result.flags |= DBG_DETACH_F_RESUME_ATTEMPTED;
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
    return 0;
}

static int test_target_gone_is_terminal_but_not_live_success(void) {
    struct cmd_debug_detach_result result;
    debug_detach_result_init(&result, 4242);

    result.flags = DBG_DETACH_F_TARGET_GONE;
    CHECK(!debug_detach_result_is_valid(&result));
    CHECK(!debug_detach_result_is_complete(&result));

    result.flags |= DBG_DETACH_F_CLEANUP_OK;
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

int main(void) {
    if (test_wire_layout()
        || test_live_detach_requires_all_stages()
        || test_target_gone_is_terminal_but_not_live_success()
        || test_malformed_results_are_rejected())
        return 1;

    puts("verified detach contract: 4 groups passed");
    return 0;
}
