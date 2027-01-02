/*
 * PROJECT:     LiberNT Multimedia Class Scheduler
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Thread ordering group parameter and service-state validation core
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include "tog_core.h"

uint32_t AvrtTogCreateCheck(int ServiceEnabled,
                            const void *Context,
                            const int64_t *Period,
                            const void *ThreadOrderingGuid,
                            const int64_t *Timeout)
{
    if (!ServiceEnabled)
        return AVRT_ERR_SERVICE_DISABLED;

    if (!Context || !Period || !ThreadOrderingGuid)
        return AVRT_ERR_INVALID_PARAMETER;

    if (*Period <= 0)
        return AVRT_ERR_INVALID_PARAMETER;

    if (Timeout && *Timeout != (int64_t)-1 && *Timeout < *Period)
        return AVRT_ERR_INVALID_PARAMETER;

    return AVRT_ERR_SUCCESS;
}

uint32_t AvrtTogJoinCheck(int ServiceEnabled,
                          const void *Context,
                          const void *ThreadOrderingGuid)
{
    if (!ServiceEnabled)
        return AVRT_ERR_SERVICE_DISABLED;

    if (!Context || !ThreadOrderingGuid)
        return AVRT_ERR_INVALID_PARAMETER;

    return AVRT_ERR_SUCCESS;
}

uint32_t AvrtTogHandleCheck(int ServiceEnabled,
                            const void *Context)
{
    if (!ServiceEnabled)
        return AVRT_ERR_SERVICE_DISABLED;

    if (!Context)
        return AVRT_ERR_INVALID_HANDLE;

    return AVRT_ERR_SUCCESS;
}
