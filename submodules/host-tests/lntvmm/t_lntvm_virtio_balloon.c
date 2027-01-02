/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Verify VirtIO-Balloon PFN inflate/deflate, OOM floor clamping, and stats reclamation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include <string.h>
#include "base/applications/lntvm/virtio_balloon.c"

int main(void)
{
    VIRTIO_BALLOON_DEV Dev;
    const uint32_t Batch1[4] = { 10U, 20U, 30U, 40U };
    const uint32_t DupBatch[3] = { 50U, 60U, 50U };
    const uint32_t OobBatch[2] = { 55U, 128U };
    const uint32_t Deflate1[2] = { 20U, 40U };
    size_t Count = 0;

    /* 1. Initialization bounds checks */
    HOST_CHECK(LntVmBalloonInit(&Dev, 0U, 16U) == 0);
    HOST_CHECK(LntVmBalloonInit(&Dev, 128U, 129U) == 0);
    HOST_CHECK(LntVmBalloonInit(&Dev, 128U, 64U) == 1); /* 128 total pages, min 64 resident => max 64 reclaimable */

    /* 2. Target clamping never starves guest below MinGuestPages */
    HOST_CHECK(LntVmBalloonSetTarget(&Dev, 100U) == 1);
    HOST_CHECK(Dev.TargetBalloonPages == 64U);

    /* 3. Inflate batch succeeds and marks PFNs reclaimed */
    HOST_CHECK(LntVmBalloonInflatePfns(&Dev, Batch1, 4U, &Count) == 1 && Count == 4U);
    HOST_CHECK(Dev.ActualBalloonPages == 4U);
    HOST_CHECK(LntVmBalloonIsPfnReclaimed(&Dev, 20U) == 1);
    HOST_CHECK(LntVmBalloonIsPfnReclaimed(&Dev, 21U) == 0);

    /* Negative: duplicate PFN inside batch, already-reclaimed PFN, and OOB PFN all rejected atomically */
    HOST_CHECK(LntVmBalloonInflatePfns(&Dev, DupBatch, 3U, &Count) == 0 && Count == 0U);
    HOST_CHECK(LntVmBalloonIsPfnReclaimed(&Dev, 50U) == 0);
    HOST_CHECK(LntVmBalloonInflatePfns(&Dev, Batch1, 1U, &Count) == 0);
    HOST_CHECK(LntVmBalloonInflatePfns(&Dev, OobBatch, 2U, &Count) == 0);
    HOST_CHECK(LntVmBalloonIsPfnReclaimed(&Dev, 55U) == 0);
    HOST_CHECK(Dev.ActualBalloonPages == 4U && Dev.RejectedOps == 3U);

    /* 4. Deflate restores exact PFNs and rejects deflating non-inflated PFNs */
    HOST_CHECK(LntVmBalloonDeflatePfns(&Dev, Deflate1, 2U, &Count) == 1 && Count == 2U);
    HOST_CHECK(Dev.ActualBalloonPages == 2U);
    HOST_CHECK(LntVmBalloonIsPfnReclaimed(&Dev, 20U) == 0 && LntVmBalloonIsPfnReclaimed(&Dev, 10U) == 1);
    HOST_CHECK(LntVmBalloonDeflatePfns(&Dev, Deflate1, 1U, &Count) == 0);

    /* 5. Floor protection: inflating past MaxReclaimable (64) rejected */
    {
        uint32_t Huge[63];
        uint32_t k;
        for (k = 0; k < 63U; ++k)
            Huge[k] = 64U + k;
        HOST_CHECK(LntVmBalloonInflatePfns(&Dev, Huge, 63U, &Count) == 0);
        HOST_CHECK(Dev.ActualBalloonPages == 2U);
        HOST_CHECK(LntVmBalloonInflatePfns(&Dev, Huge, 62U, &Count) == 1 && Count == 62U);
        HOST_CHECK(Dev.ActualBalloonPages == 64U);
    }

    /* 6. Memory stats ingestion & dynamic idle reclaim calculation */
    {
        VIRTIO_BALLOON_STAT Stats[2] = {
            { VIRTIO_BALLOON_S_MEMFREE, 100ULL * 4096ULL },
            { VIRTIO_BALLOON_S_AVAIL,   48ULL * 4096ULL }
        };
        HOST_CHECK(LntVmBalloonInit(&Dev, 128U, 64U) == 1);
        HOST_CHECK(LntVmBalloonIngestStats(&Dev, Stats, 2U) == 1);
        HOST_CHECK(LntVmBalloonComputeIdleReclaimTarget(&Dev, 16U) == 32U);
        HOST_CHECK(LntVmBalloonComputeIdleReclaimTarget(&Dev, 64U) == 0U);
    }

    return HOST_CHECK_DONE();
}
