/*
 * PROJECT:     LiberNT Multimedia Class Scheduler
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Thread ordering group parameter and service-state validation core
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_AVRT_TOG_CORE_H
#define LIBERNT_AVRT_TOG_CORE_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AVRT_ERR_SUCCESS            0U
#define AVRT_ERR_INVALID_HANDLE     6U
#define AVRT_ERR_INVALID_PARAMETER  87U
#define AVRT_ERR_SERVICE_DISABLED   1058U

uint32_t AvrtTogCreateCheck(int ServiceEnabled,
                            const void *Context,
                            const int64_t *Period,
                            const void *ThreadOrderingGuid,
                            const int64_t *Timeout);

uint32_t AvrtTogJoinCheck(int ServiceEnabled,
                          const void *Context,
                          const void *ThreadOrderingGuid);

uint32_t AvrtTogHandleCheck(int ServiceEnabled,
                            const void *Context);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_AVRT_TOG_CORE_H */
