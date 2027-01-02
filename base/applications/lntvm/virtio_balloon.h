/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     VirtIO-Balloon (VIRTIO_ID_BALLOON=5) dynamic guest RAM reclamation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _LNTVM_VIRTIO_BALLOON_H_
#define _LNTVM_VIRTIO_BALLOON_H_

#include <stdint.h>
#include <stddef.h>

#define VIRTIO_ID_BALLOON               5U
#define VIRTIO_BALLOON_PAGE_SIZE        4096U
#define VIRTIO_BALLOON_MAX_PFNS         1024U

/* OASIS VirtIO 1.2 Section 5.5.6.3 memory stat tags */
#define VIRTIO_BALLOON_S_SWAP_IN        0U
#define VIRTIO_BALLOON_S_SWAP_OUT       1U
#define VIRTIO_BALLOON_S_MAJFLT         2U
#define VIRTIO_BALLOON_S_MINFLT         3U
#define VIRTIO_BALLOON_S_MEMFREE        4U
#define VIRTIO_BALLOON_S_MEMTOT         5U
#define VIRTIO_BALLOON_S_AVAIL          6U

typedef struct _VIRTIO_BALLOON_STAT
{
    uint16_t Tag;
    uint64_t Val;
} VIRTIO_BALLOON_STAT;

typedef struct _VIRTIO_BALLOON_DEV
{
    uint32_t TotalGuestPages;
    uint32_t MinGuestPages;
    uint32_t TargetBalloonPages; /* Config space num_pages */
    uint32_t ActualBalloonPages; /* Config space actual */
    uint32_t RejectedOps;
    uint64_t StatMemFreeBytes;
    uint64_t StatMemAvailBytes;
    uint64_t StatSwapInPages;
    uint64_t StatSwapOutPages;
    uint32_t ReclaimedBitmap[(VIRTIO_BALLOON_MAX_PFNS + 31U) / 32U];
} VIRTIO_BALLOON_DEV;

int LntVmBalloonInit(VIRTIO_BALLOON_DEV *Dev, uint32_t TotalGuestPages, uint32_t MinGuestPages);
int LntVmBalloonSetTarget(VIRTIO_BALLOON_DEV *Dev, uint32_t RequestedBalloonPages);
int LntVmBalloonInflatePfns(VIRTIO_BALLOON_DEV *Dev, const uint32_t *Pfns, size_t Count, size_t *ReclaimedOut);
int LntVmBalloonDeflatePfns(VIRTIO_BALLOON_DEV *Dev, const uint32_t *Pfns, size_t Count, size_t *RestoredOut);
int LntVmBalloonIsPfnReclaimed(const VIRTIO_BALLOON_DEV *Dev, uint32_t Pfn);
int LntVmBalloonIngestStats(VIRTIO_BALLOON_DEV *Dev, const VIRTIO_BALLOON_STAT *Stats, size_t Count);
uint32_t LntVmBalloonComputeIdleReclaimTarget(const VIRTIO_BALLOON_DEV *Dev, uint32_t HeadroomPages);

#endif /* _LNTVM_VIRTIO_BALLOON_H_ */
