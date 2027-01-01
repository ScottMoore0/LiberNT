/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     DeviceTopology IDeviceTopology::GetSignalPath BFS graph traversal tests
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include "dll/win32/mmdevapi/signalpath_core.c"

static void
TestTrivialAndLinearChain(void)
{
    /* Pin 0 -> Subunit 0 -> Subunit 1 -> Pin 1 */
    MMDEVAPI_SP_EDGE Edges[3] = {
        { MMDEVAPI_SP_KSFILTER_NODE, 0U, 0U, 0U },
        { 0U, 1U, 1U, 0U },
        { 1U, 1U, MMDEVAPI_SP_KSFILTER_NODE, 1U },
    };
    uint32_t *Ids = NULL;
    uint32_t Count = 0;
    uint32_t Pin0 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_CONNECTOR, 0U);
    uint32_t Pin1 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_CONNECTOR, 1U);
    uint32_t Sub0 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_SUBUNIT, 0U);
    uint32_t Sub1 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_SUBUNIT, 1U);

    /* NULL out pointers */
    HOST_CHECK(mmdevapi_find_signal_path(2, 2, NULL, Edges, 3, Pin0, Pin1, 0, NULL, &Count) == MMDEVAPI_SP_INVALID_ARG);
    HOST_CHECK(mmdevapi_find_signal_path(2, 2, NULL, Edges, 3, Pin0, Pin1, 0, &Ids, NULL) == MMDEVAPI_SP_INVALID_ARG);

    /* Same part returns 1-element list [part], even on an endpoint topology with 0 connections */
    HOST_CHECK(mmdevapi_find_signal_path(2, 2, NULL, Edges, 3, Pin1, Pin1, 0, &Ids, &Count) == MMDEVAPI_SP_OK);
    HOST_CHECK(Count == 1U && Ids && Ids[0] == Pin1);
    free(Ids);
    HOST_CHECK(mmdevapi_find_signal_path(1, 0, NULL, NULL, 0, Pin0, Pin0, 0, &Ids, &Count) == MMDEVAPI_SP_OK);
    HOST_CHECK(Count == 1U && Ids && Ids[0] == Pin0);
    free(Ids);

    /* Forward path Pin0 -> Pin1 returned in reverse order [Pin1, Sub1, Sub0, Pin0] */
    HOST_CHECK(mmdevapi_find_signal_path(2, 2, NULL, Edges, 3, Pin0, Pin1, 0, &Ids, &Count) == MMDEVAPI_SP_OK);
    HOST_CHECK(Count == 4U && Ids && Ids[0] == Pin1 && Ids[1] == Sub1 && Ids[2] == Sub0 && Ids[3] == Pin0);
    free(Ids);

    /* Reverse traversal Pin1 -> Pin0 also succeeds and returns [Pin0, Sub0, Sub1, Pin1] */
    HOST_CHECK(mmdevapi_find_signal_path(2, 2, NULL, Edges, 3, Pin1, Pin0, 0, &Ids, &Count) == MMDEVAPI_SP_OK);
    HOST_CHECK(Count == 4U && Ids && Ids[0] == Pin0 && Ids[1] == Sub0 && Ids[2] == Sub1 && Ids[3] == Pin1);
    free(Ids);

    /* Out-of-range part IDs return NOT_FOUND */
    HOST_CHECK(mmdevapi_find_signal_path(2, 2, NULL, Edges, 3,
                                         MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_CONNECTOR, 9U), Pin1, 0, &Ids, &Count) == MMDEVAPI_SP_NOT_FOUND);
    HOST_CHECK(mmdevapi_find_signal_path(2, 2, NULL, Edges, 3,
                                         Pin0, MMDEVAPI_SP_MAKE_ID(99U, 0U), 0, &Ids, &Count) == MMDEVAPI_SP_NOT_FOUND);
}

static void
TestMixedRejectionCyclesAndDisconnected(void)
{
    /*
     * Diamond + cycle + disconnected pin 2:
     *   Pin 0 -> Sub 0 (mixed) -> Pin 1             (len 3, crosses mixed)
     *   Pin 0 -> Sub 1 -> Sub 2 -> Pin 1            (len 4, clean bypass)
     *   Sub 1 <-> Sub 1 (self-loop), Sub 2 -> Pin 0 (cycle)
     *   Invalid edge pointing to node 99 (must be skipped safely)
     */
    MMDEVAPI_SP_EDGE Edges[7] = {
        { MMDEVAPI_SP_KSFILTER_NODE, 0U, 0U, 0U },
        { 0U, 1U, MMDEVAPI_SP_KSFILTER_NODE, 1U },
        { MMDEVAPI_SP_KSFILTER_NODE, 0U, 1U, 0U },
        { 1U, 1U, 2U, 0U },
        { 2U, 1U, MMDEVAPI_SP_KSFILTER_NODE, 1U },
        { 1U, 0U, 1U, 0U },
        { 99U, 0U, MMDEVAPI_SP_KSFILTER_NODE, 99U },
    };
    uint8_t Mixed[3] = { 1U, 0U, 0U };
    uint32_t *Ids = NULL;
    uint32_t Count = 0;
    uint32_t Pin0 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_CONNECTOR, 0U);
    uint32_t Pin1 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_CONNECTOR, 1U);
    uint32_t Pin2 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_CONNECTOR, 2U);
    uint32_t Sub0 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_SUBUNIT, 0U);
    uint32_t Sub1 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_SUBUNIT, 1U);
    uint32_t Sub2 = MMDEVAPI_SP_MAKE_ID(MMDEVAPI_SP_PART_SUBUNIT, 2U);

    /* reject_mixed == 0 chooses shortest path through Sub 0 (3 parts) */
    HOST_CHECK(mmdevapi_find_signal_path(3, 3, Mixed, Edges, 7, Pin0, Pin1, 0, &Ids, &Count) == MMDEVAPI_SP_OK);
    HOST_CHECK(Count == 3U && Ids && Ids[0] == Pin1 && Ids[1] == Sub0 && Ids[2] == Pin0);
    free(Ids);

    /* reject_mixed == 1 avoids Sub 0 and takes the clean 4-part bypass [Pin1, Sub2, Sub1, Pin0] */
    HOST_CHECK(mmdevapi_find_signal_path(3, 3, Mixed, Edges, 7, Pin0, Pin1, 1, &Ids, &Count) == MMDEVAPI_SP_OK);
    HOST_CHECK(Count == 4U && Ids && Ids[0] == Pin1 && Ids[1] == Sub2 && Ids[2] == Sub1 && Ids[3] == Pin0);
    free(Ids);

    /* If only mixed path exists and reject_mixed == 1, returns NOT_FOUND */
    HOST_CHECK(mmdevapi_find_signal_path(3, 3, Mixed, Edges, 2, Pin0, Pin1, 1, &Ids, &Count) == MMDEVAPI_SP_NOT_FOUND);
    HOST_CHECK(Ids == NULL && Count == 0U);

    /* Disconnected pin 2 returns NOT_FOUND without looping */
    HOST_CHECK(mmdevapi_find_signal_path(3, 3, Mixed, Edges, 7, Pin0, Pin2, 0, &Ids, &Count) == MMDEVAPI_SP_NOT_FOUND);
    HOST_CHECK(Ids == NULL && Count == 0U);
}

int main(void)
{
    TestTrivialAndLinearChain();
    TestMixedRejectionCyclesAndDisconnected();
    return HOST_CHECK_DONE();
}
