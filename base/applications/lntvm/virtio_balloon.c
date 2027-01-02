/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-Balloon (VIRTIO_ID_BALLOON=5) dynamic guest RAM reclamation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "virtio_balloon.h"

static int BitTest(const VIRTIO_BALLOON_DEV *Dev, uint32_t Pfn)
{
    return (Dev->ReclaimedBitmap[Pfn >> 5] & (1U << (Pfn & 31U))) != 0U;
}

static void BitSet(VIRTIO_BALLOON_DEV *Dev, uint32_t Pfn)
{
    Dev->ReclaimedBitmap[Pfn >> 5] |= (1U << (Pfn & 31U));
}

static void BitClear(VIRTIO_BALLOON_DEV *Dev, uint32_t Pfn)
{
    Dev->ReclaimedBitmap[Pfn >> 5] &= ~(1U << (Pfn & 31U));
}

int LntVmBalloonInit(VIRTIO_BALLOON_DEV *Dev, uint32_t TotalGuestPages, uint32_t MinGuestPages)
{
    if (!Dev || TotalGuestPages == 0U || TotalGuestPages > VIRTIO_BALLOON_MAX_PFNS)
        return 0;
    if (MinGuestPages == 0U || MinGuestPages > TotalGuestPages)
        return 0;

    memset(Dev, 0, sizeof(*Dev));
    Dev->TotalGuestPages = TotalGuestPages;
    Dev->MinGuestPages = MinGuestPages;
    return 1;
}

int LntVmBalloonSetTarget(VIRTIO_BALLOON_DEV *Dev, uint32_t RequestedBalloonPages)
{
    uint32_t MaxReclaimable;

    if (!Dev || Dev->TotalGuestPages == 0U)
        return 0;

    MaxReclaimable = Dev->TotalGuestPages - Dev->MinGuestPages;
    if (RequestedBalloonPages > MaxReclaimable)
        RequestedBalloonPages = MaxReclaimable;

    Dev->TargetBalloonPages = RequestedBalloonPages;
    return 1;
}

int LntVmBalloonInflatePfns(VIRTIO_BALLOON_DEV *Dev, const uint32_t *Pfns, size_t Count, size_t *ReclaimedOut)
{
    size_t i, Reclaimed = 0;
    uint32_t MaxReclaimable;

    if (ReclaimedOut)
        *ReclaimedOut = 0;
    if (!Dev || !Pfns || Count == 0U || Dev->TotalGuestPages == 0U)
        return 0;

    MaxReclaimable = Dev->TotalGuestPages - Dev->MinGuestPages;

    /* Validate entire batch first so invalid PFNs or floor violations never partially mutate state */
    for (i = 0; i < Count; ++i)
    {
        uint32_t Pfn = Pfns[i];
        size_t j;
        if (Pfn >= Dev->TotalGuestPages || BitTest(Dev, Pfn))
        {
            Dev->RejectedOps++;
            return 0;
        }
        for (j = 0; j < i; ++j)
        {
            if (Pfns[j] == Pfn)
            {
                Dev->RejectedOps++;
                return 0;
            }
        }
    }

    if (Dev->ActualBalloonPages + (uint32_t)Count > MaxReclaimable)
    {
        Dev->RejectedOps++;
        return 0;
    }

    for (i = 0; i < Count; ++i)
    {
        BitSet(Dev, Pfns[i]);
        Dev->ActualBalloonPages++;
        Reclaimed++;
    }

    if (ReclaimedOut)
        *ReclaimedOut = Reclaimed;
    return 1;
}

int LntVmBalloonDeflatePfns(VIRTIO_BALLOON_DEV *Dev, const uint32_t *Pfns, size_t Count, size_t *RestoredOut)
{
    size_t i, Restored = 0;

    if (RestoredOut)
        *RestoredOut = 0;
    if (!Dev || !Pfns || Count == 0U || Dev->TotalGuestPages == 0U)
        return 0;

    for (i = 0; i < Count; ++i)
    {
        uint32_t Pfn = Pfns[i];
        size_t j;
        if (Pfn >= Dev->TotalGuestPages || !BitTest(Dev, Pfn))
        {
            Dev->RejectedOps++;
            return 0;
        }
        for (j = 0; j < i; ++j)
        {
            if (Pfns[j] == Pfn)
            {
                Dev->RejectedOps++;
                return 0;
            }
        }
    }

    for (i = 0; i < Count; ++i)
    {
        BitClear(Dev, Pfns[i]);
        Dev->ActualBalloonPages--;
        Restored++;
    }

    if (RestoredOut)
        *RestoredOut = Restored;
    return 1;
}

int LntVmBalloonIsPfnReclaimed(const VIRTIO_BALLOON_DEV *Dev, uint32_t Pfn)
{
    if (!Dev || Pfn >= Dev->TotalGuestPages)
        return 0;
    return BitTest(Dev, Pfn);
}

int LntVmBalloonIngestStats(VIRTIO_BALLOON_DEV *Dev, const VIRTIO_BALLOON_STAT *Stats, size_t Count)
{
    size_t i;
    if (!Dev || (!Stats && Count > 0U))
        return 0;

    for (i = 0; i < Count; ++i)
    {
        switch (Stats[i].Tag)
        {
            case VIRTIO_BALLOON_S_MEMFREE:
                Dev->StatMemFreeBytes = Stats[i].Val;
                break;
            case VIRTIO_BALLOON_S_AVAIL:
                Dev->StatMemAvailBytes = Stats[i].Val;
                break;
            case VIRTIO_BALLOON_S_SWAP_IN:
                Dev->StatSwapInPages = Stats[i].Val;
                break;
            case VIRTIO_BALLOON_S_SWAP_OUT:
                Dev->StatSwapOutPages = Stats[i].Val;
                break;
            default:
                break;
        }
    }
    return 1;
}

uint32_t LntVmBalloonComputeIdleReclaimTarget(const VIRTIO_BALLOON_DEV *Dev, uint32_t HeadroomPages)
{
    uint64_t AvailPages;
    uint32_t Reclaim, MaxReclaimable;

    if (!Dev || Dev->TotalGuestPages == 0U)
        return 0U;

    AvailPages = Dev->StatMemAvailBytes / VIRTIO_BALLOON_PAGE_SIZE;
    if (AvailPages <= (uint64_t)HeadroomPages)
        return Dev->ActualBalloonPages;

    Reclaim = Dev->ActualBalloonPages + (uint32_t)(AvailPages - (uint64_t)HeadroomPages);
    MaxReclaimable = Dev->TotalGuestPages - Dev->MinGuestPages;
    if (Reclaim > MaxReclaimable)
        Reclaim = MaxReclaimable;
    return Reclaim;
}
