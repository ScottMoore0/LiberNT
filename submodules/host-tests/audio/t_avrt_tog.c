/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     MMCSS thread ordering group validation tests
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include "dll/win32/avrt/tog_core.c"

int main(void)
{
    int DummyCtx = 0;
    uint8_t DummyGuid[16] = {0};
    int64_t Period = 100000;
    int64_t TimeoutOk = 200000;
    int64_t TimeoutShort = 50000;
    int64_t TimeoutInf = -1;
    int64_t Zero = 0;
    int64_t Neg = -10;

    /* Service disabled (Windows 11 24H2 default): all operations return ERROR_SERVICE_DISABLED */
    HOST_CHECK(AvrtTogCreateCheck(0, NULL, NULL, NULL, NULL) == AVRT_ERR_SERVICE_DISABLED);
    HOST_CHECK(AvrtTogCreateCheck(0, &DummyCtx, &Period, DummyGuid, &TimeoutOk) == AVRT_ERR_SERVICE_DISABLED);
    HOST_CHECK(AvrtTogJoinCheck(0, NULL, NULL) == AVRT_ERR_SERVICE_DISABLED);
    HOST_CHECK(AvrtTogJoinCheck(0, &DummyCtx, DummyGuid) == AVRT_ERR_SERVICE_DISABLED);
    HOST_CHECK(AvrtTogHandleCheck(0, NULL) == AVRT_ERR_SERVICE_DISABLED);
    HOST_CHECK(AvrtTogHandleCheck(0, &DummyCtx) == AVRT_ERR_SERVICE_DISABLED);

    /* Service enabled: strict parameter validation */
    HOST_CHECK(AvrtTogCreateCheck(1, NULL, &Period, DummyGuid, &TimeoutOk) == AVRT_ERR_INVALID_PARAMETER);
    HOST_CHECK(AvrtTogCreateCheck(1, &DummyCtx, NULL, DummyGuid, &TimeoutOk) == AVRT_ERR_INVALID_PARAMETER);
    HOST_CHECK(AvrtTogCreateCheck(1, &DummyCtx, &Period, NULL, &TimeoutOk) == AVRT_ERR_INVALID_PARAMETER);
    HOST_CHECK(AvrtTogCreateCheck(1, &DummyCtx, &Zero, DummyGuid, &TimeoutOk) == AVRT_ERR_INVALID_PARAMETER);
    HOST_CHECK(AvrtTogCreateCheck(1, &DummyCtx, &Neg, DummyGuid, &TimeoutOk) == AVRT_ERR_INVALID_PARAMETER);
    HOST_CHECK(AvrtTogCreateCheck(1, &DummyCtx, &Period, DummyGuid, &TimeoutShort) == AVRT_ERR_INVALID_PARAMETER);
    HOST_CHECK(AvrtTogCreateCheck(1, &DummyCtx, &Period, DummyGuid, &TimeoutOk) == AVRT_ERR_SUCCESS);
    HOST_CHECK(AvrtTogCreateCheck(1, &DummyCtx, &Period, DummyGuid, &TimeoutInf) == AVRT_ERR_SUCCESS);
    HOST_CHECK(AvrtTogCreateCheck(1, &DummyCtx, &Period, DummyGuid, NULL) == AVRT_ERR_SUCCESS);

    HOST_CHECK(AvrtTogJoinCheck(1, NULL, DummyGuid) == AVRT_ERR_INVALID_PARAMETER);
    HOST_CHECK(AvrtTogJoinCheck(1, &DummyCtx, NULL) == AVRT_ERR_INVALID_PARAMETER);
    HOST_CHECK(AvrtTogJoinCheck(1, &DummyCtx, DummyGuid) == AVRT_ERR_SUCCESS);

    HOST_CHECK(AvrtTogHandleCheck(1, NULL) == AVRT_ERR_INVALID_HANDLE);
    HOST_CHECK(AvrtTogHandleCheck(1, &DummyCtx) == AVRT_ERR_SUCCESS);

    return HOST_CHECK_DONE();
}
