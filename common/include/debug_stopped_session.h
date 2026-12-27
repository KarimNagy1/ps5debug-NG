// SPDX-License-Identifier: GPL-3.0-only
#ifndef PS5DEBUG_STOPPED_SESSION_H
#define PS5DEBUG_STOPPED_SESSION_H

#include <stdint.h>

/* Authorize stopped-only operations only for the exact live debugger owner,
   attached process, SIGSTOP event and owned-stop PID. */
static inline int debug_stopped_session_is_owned(
    uint32_t attached,
    uint32_t phase,
    uint32_t event_stopped_phase,
    uint32_t context_pid,
    uint32_t request_pid,
    uint32_t owned_stop_pid,
    uint32_t last_signal)
{
    return attached != 0u
        && request_pid != 0u
        && phase == event_stopped_phase
        && context_pid == request_pid
        && owned_stop_pid == request_pid
        && last_signal == 0x11u;
}

#endif
