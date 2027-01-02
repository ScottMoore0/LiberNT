/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Ephemeral sandbox sessions with disposable CoW overlay and resource/network isolation
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _LNTVM_SANDBOX_COW_H_
#define _LNTVM_SANDBOX_COW_H_

#include <stdint.h>
#include <stddef.h>

#define LNTVM_SANDBOX_SECTOR_SIZE       512U
#define LNTVM_SANDBOX_MAX_COW_SECTORS   64U
#define LNTVM_SANDBOX_MAX_RAM_MB        4096U
#define LNTVM_SANDBOX_MAX_VCPUS         8U

#define LNTVM_NET_POLICY_ISOLATED       0U
#define LNTVM_NET_POLICY_HOST_ONLY      1U
#define LNTVM_NET_POLICY_NAT            2U

#define LNTVM_SHARE_POLICY_NONE         0U
#define LNTVM_SHARE_POLICY_READONLY     1U

#define LNTVM_SANDBOX_ERR_OK            0
#define LNTVM_SANDBOX_ERR_PARAM         (-1)
#define LNTVM_SANDBOX_ERR_OOB           (-2)
#define LNTVM_SANDBOX_ERR_QUOTA         (-3)
#define LNTVM_SANDBOX_ERR_NET_DENIED    (-4)
#define LNTVM_SANDBOX_ERR_SHARE_DENIED  (-5)
#define LNTVM_SANDBOX_ERR_STATE         (-6)

typedef struct _LNTVM_SANDBOX_POLICY
{
    uint32_t RamLimitMb;
    uint32_t VcpuLimit;
    uint32_t MaxDirtySectors;
    uint32_t NetworkPolicy;
    uint32_t HostSharePolicy;
} LNTVM_SANDBOX_POLICY;

typedef struct _LNTVM_COW_SLOT
{
    uint32_t Active;
    uint32_t Reserved;
    uint64_t SectorLba;
    uint8_t  Data[LNTVM_SANDBOX_SECTOR_SIZE];
} LNTVM_COW_SLOT;

typedef struct _LNTVM_SANDBOX_SESSION
{
    uint32_t Active;
    uint32_t DirtySectorCount;
    uint32_t DroppedPackets;
    uint32_t DeniedShareOps;
    LNTVM_SANDBOX_POLICY Policy;
    const uint8_t *BaseDisk;
    uint64_t TotalSectors;
    LNTVM_COW_SLOT Overlay[LNTVM_SANDBOX_MAX_COW_SECTORS];
} LNTVM_SANDBOX_SESSION;

int LntVmSandboxCreate(LNTVM_SANDBOX_SESSION *Session,
                       const uint8_t *BaseDisk,
                       size_t BaseDiskBytes,
                       const LNTVM_SANDBOX_POLICY *Policy);

int LntVmSandboxReadSector(const LNTVM_SANDBOX_SESSION *Session,
                           uint64_t Lba,
                           uint8_t OutSector[LNTVM_SANDBOX_SECTOR_SIZE]);

int LntVmSandboxWriteSector(LNTVM_SANDBOX_SESSION *Session,
                            uint64_t Lba,
                            const uint8_t InSector[LNTVM_SANDBOX_SECTOR_SIZE]);

int LntVmSandboxCheckNetEgress(LNTVM_SANDBOX_SESSION *Session,
                               uint32_t DestIpv4Be);

int LntVmSandboxCheckHostShare(LNTVM_SANDBOX_SESSION *Session,
                               int IsWrite);

void LntVmSandboxDestroy(LNTVM_SANDBOX_SESSION *Session);

#endif /* _LNTVM_SANDBOX_COW_H_ */
