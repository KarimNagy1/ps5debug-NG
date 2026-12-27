// SPDX-License-Identifier: GPL-3.0-only

#ifndef PS5DEBUG_VERIFIED_DETACH_H
#define PS5DEBUG_VERIFIED_DETACH_H

#include "protocol.h"

static inline void debug_detach_result_init(
    struct cmd_debug_detach_result *result, uint32_t pid) {
    if (!result) return;
    result->magic = CMD_DEBUG_DETACH_RESULT_MAGIC;
    result->version = CMD_DEBUG_DETACH_RESULT_VERSION;
    result->size = CMD_DEBUG_DETACH_RESULT_SIZE;
    result->flags = 0;
    result->pid = pid;
    result->resume_rc = -1;
    result->resume_errno = 0;
    result->ptrace_rc = -1;
    result->ptrace_errno = 0;
}

static inline int debug_detach_result_is_valid(
    const struct cmd_debug_detach_result *result) {
    if (!result
        || result->magic != CMD_DEBUG_DETACH_RESULT_MAGIC
        || result->version != CMD_DEBUG_DETACH_RESULT_VERSION
        || result->size != CMD_DEBUG_DETACH_RESULT_SIZE
        || (result->flags & ~DBG_DETACH_F_KNOWN_MASK) != 0)
        return 0;

    if ((result->flags & DBG_DETACH_F_RESUME_OK)
        && !(result->flags & DBG_DETACH_F_RESUME_ATTEMPTED))
        return 0;
    if ((result->flags & DBG_DETACH_F_PTRACE_OK)
        && (!(result->flags & DBG_DETACH_F_PTRACE_ATTEMPTED)
            || result->ptrace_rc != 0))
        return 0;
    if ((result->flags & DBG_DETACH_F_RESUME_OK)
        && result->resume_rc != 0)
        return 0;
    return 1;
}

static inline int debug_detach_result_is_complete(
    const struct cmd_debug_detach_result *result) {
    if (!debug_detach_result_is_valid(result))
        return 0;
    if (result->flags & DBG_DETACH_F_TARGET_GONE)
        return 1;
    return (result->flags
            & (DBG_DETACH_F_RESUME_ATTEMPTED | DBG_DETACH_F_RESUME_OK
               | DBG_DETACH_F_PTRACE_ATTEMPTED | DBG_DETACH_F_PTRACE_OK))
        == (DBG_DETACH_F_RESUME_ATTEMPTED | DBG_DETACH_F_RESUME_OK
            | DBG_DETACH_F_PTRACE_ATTEMPTED | DBG_DETACH_F_PTRACE_OK)
        && result->resume_rc == 0
        && result->ptrace_rc == 0;
}

#endif
