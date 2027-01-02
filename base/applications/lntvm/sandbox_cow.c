/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Ephemeral sandbox sessions with disposable CoW overlay and resource/network isolation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "sandbox_cow.h"

static void SecureZero(void *Ptr, size_t Len)
{
    volatile uint8_t *p = (volatile uint8_t *)Ptr;
    while (Len-- > 0U)
        *p++ = 0U;
}

static int ValidatePolicy(const LNTVM_SANDBOX_POLICY *Policy)
{
    if (!Policy)
        return 0;
    if (Policy->RamLimitMb < 64U || Policy->RamLimitMb > LNTVM_SANDBOX_MAX_RAM_MB)
        return 0;
    if (Policy->VcpuLimit == 0U || Policy->VcpuLimit > LNTVM_SANDBOX_MAX_VCPUS)
        return 0;
    if (Policy->MaxDirtySectors == 0U || Policy->MaxDirtySectors > LNTVM_SANDBOX_MAX_COW_SECTORS)
        return 0;
    if (Policy->NetworkPolicy > LNTVM_NET_POLICY_NAT)
        return 0;
    if (Policy->HostSharePolicy > LNTVM_SHARE_POLICY_READONLY)
        return 0;
    return 1;
}

int LntVmSandboxCreate(LNTVM_SANDBOX_SESSION *Session,
                       const uint8_t *BaseDisk,
                       size_t BaseDiskBytes,
                       const LNTVM_SANDBOX_POLICY *Policy)
{
    if (!Session || !BaseDisk || BaseDiskBytes == 0U ||
        (BaseDiskBytes % LNTVM_SANDBOX_SECTOR_SIZE) != 0U ||
        !ValidatePolicy(Policy))
    {
        return LNTVM_SANDBOX_ERR_PARAM;
    }

    memset(Session, 0, sizeof(*Session));
    Session->Active = 1U;
    Session->Policy = *Policy;
    Session->BaseDisk = BaseDisk;
    Session->TotalSectors = (uint64_t)(BaseDiskBytes / LNTVM_SANDBOX_SECTOR_SIZE);
    return LNTVM_SANDBOX_ERR_OK;
}

int LntVmSandboxReadSector(const LNTVM_SANDBOX_SESSION *Session,
                           uint64_t Lba,
                           uint8_t OutSector[LNTVM_SANDBOX_SECTOR_SIZE])
{
    uint32_t i;

    if (!Session || !OutSector)
        return LNTVM_SANDBOX_ERR_PARAM;
    if (!Session->Active)
        return LNTVM_SANDBOX_ERR_STATE;
    if (Lba >= Session->TotalSectors)
        return LNTVM_SANDBOX_ERR_OOB;

    for (i = 0; i < LNTVM_SANDBOX_MAX_COW_SECTORS; ++i)
    {
        if (Session->Overlay[i].Active && Session->Overlay[i].SectorLba == Lba)
        {
            memcpy(OutSector, Session->Overlay[i].Data, LNTVM_SANDBOX_SECTOR_SIZE);
            return LNTVM_SANDBOX_ERR_OK;
        }
    }

    memcpy(OutSector,
           Session->BaseDisk + (size_t)(Lba * LNTVM_SANDBOX_SECTOR_SIZE),
           LNTVM_SANDBOX_SECTOR_SIZE);
    return LNTVM_SANDBOX_ERR_OK;
}

int LntVmSandboxWriteSector(LNTVM_SANDBOX_SESSION *Session,
                            uint64_t Lba,
                            const uint8_t InSector[LNTVM_SANDBOX_SECTOR_SIZE])
{
    uint32_t i;
    int FreeSlot = -1;

    if (!Session || !InSector)
        return LNTVM_SANDBOX_ERR_PARAM;
    if (!Session->Active)
        return LNTVM_SANDBOX_ERR_STATE;
    if (Lba >= Session->TotalSectors)
        return LNTVM_SANDBOX_ERR_OOB;

    /* Overwrite existing CoW sector in-place without consuming extra quota */
    for (i = 0; i < LNTVM_SANDBOX_MAX_COW_SECTORS; ++i)
    {
        if (Session->Overlay[i].Active && Session->Overlay[i].SectorLba == Lba)
        {
            memcpy(Session->Overlay[i].Data, InSector, LNTVM_SANDBOX_SECTOR_SIZE);
            return LNTVM_SANDBOX_ERR_OK;
        }
        if (!Session->Overlay[i].Active && FreeSlot < 0)
            FreeSlot = (int)i;
    }

    if (Session->DirtySectorCount >= Session->Policy.MaxDirtySectors || FreeSlot < 0)
        return LNTVM_SANDBOX_ERR_QUOTA;

    Session->Overlay[FreeSlot].Active = 1U;
    Session->Overlay[FreeSlot].SectorLba = Lba;
    memcpy(Session->Overlay[FreeSlot].Data, InSector, LNTVM_SANDBOX_SECTOR_SIZE);
    Session->DirtySectorCount++;
    return LNTVM_SANDBOX_ERR_OK;
}

int LntVmSandboxCheckNetEgress(LNTVM_SANDBOX_SESSION *Session,
                               uint32_t DestIpv4Be)
{
    uint8_t Octet0;

    if (!Session)
        return LNTVM_SANDBOX_ERR_PARAM;
    if (!Session->Active)
        return LNTVM_SANDBOX_ERR_STATE;

    if (Session->Policy.NetworkPolicy == LNTVM_NET_POLICY_ISOLATED)
    {
        Session->DroppedPackets++;
        return LNTVM_SANDBOX_ERR_NET_DENIED;
    }

    if (Session->Policy.NetworkPolicy == LNTVM_NET_POLICY_HOST_ONLY)
    {
        /* Only permit RFC 1918 10.0.0.0/8 or loopback 127.0.0.0/8 host-only bridge */
        Octet0 = (uint8_t)(DestIpv4Be >> 24);
        if (Octet0 != 10U && Octet0 != 127U)
        {
            Session->DroppedPackets++;
            return LNTVM_SANDBOX_ERR_NET_DENIED;
        }
    }

    return LNTVM_SANDBOX_ERR_OK;
}

int LntVmSandboxCheckHostShare(LNTVM_SANDBOX_SESSION *Session,
                               int IsWrite)
{
    if (!Session)
        return LNTVM_SANDBOX_ERR_PARAM;
    if (!Session->Active)
        return LNTVM_SANDBOX_ERR_STATE;

    if (Session->Policy.HostSharePolicy == LNTVM_SHARE_POLICY_NONE)
    {
        Session->DeniedShareOps++;
        return LNTVM_SANDBOX_ERR_SHARE_DENIED;
    }

    /* Ephemeral sandbox NEVER permits host-share writes */
    if (IsWrite)
    {
        Session->DeniedShareOps++;
        return LNTVM_SANDBOX_ERR_SHARE_DENIED;
    }

    return LNTVM_SANDBOX_ERR_OK;
}

void LntVmSandboxDestroy(LNTVM_SANDBOX_SESSION *Session)
{
    if (!Session)
        return;
    SecureZero(Session->Overlay, sizeof(Session->Overlay));
    Session->DirtySectorCount = 0U;
    Session->BaseDisk = NULL;
    Session->TotalSectors = 0ULL;
    Session->Active = 0U;
}
