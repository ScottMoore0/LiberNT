/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Verify ephemeral sandbox CoW overlay immutability, quota, network isolation, and wipe
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include <string.h>
#include "base/applications/lntvm/sandbox_cow.c"

int main(void)
{
    uint8_t BaseDisk[8U * LNTVM_SANDBOX_SECTOR_SIZE];
    uint8_t BaseSnapshot[8U * LNTVM_SANDBOX_SECTOR_SIZE];
    uint8_t SectorBuf[LNTVM_SANDBOX_SECTOR_SIZE];
    uint8_t WriteBuf[LNTVM_SANDBOX_SECTOR_SIZE];
    LNTVM_SANDBOX_POLICY Pol;
    LNTVM_SANDBOX_SESSION Sess;
    uint32_t i;

    for (i = 0; i < sizeof(BaseDisk); ++i)
        BaseDisk[i] = (uint8_t)((i * 7U + 13U) & 0xFFU);
    memcpy(BaseSnapshot, BaseDisk, sizeof(BaseDisk));

    /* 1. Policy bounds validation */
    memset(&Pol, 0, sizeof(Pol));
    Pol.RamLimitMb = 32U; /* below 64 MB minimum */
    Pol.VcpuLimit = 2U;
    Pol.MaxDirtySectors = 2U;
    Pol.NetworkPolicy = LNTVM_NET_POLICY_ISOLATED;
    Pol.HostSharePolicy = LNTVM_SHARE_POLICY_NONE;
    HOST_CHECK(LntVmSandboxCreate(&Sess, BaseDisk, sizeof(BaseDisk), &Pol) == LNTVM_SANDBOX_ERR_PARAM);

    Pol.RamLimitMb = 512U;
    HOST_CHECK(LntVmSandboxCreate(&Sess, BaseDisk, 511U, &Pol) == LNTVM_SANDBOX_ERR_PARAM);
    HOST_CHECK(LntVmSandboxCreate(&Sess, BaseDisk, sizeof(BaseDisk), &Pol) == LNTVM_SANDBOX_ERR_OK);

    /* 2. CoW overlay reads fall through to base disk; writes stay in ephemeral overlay */
    HOST_CHECK(LntVmSandboxReadSector(&Sess, 3U, SectorBuf) == LNTVM_SANDBOX_ERR_OK);
    HOST_CHECK(memcmp(SectorBuf, BaseDisk + 3U * 512U, 512U) == 0);
    HOST_CHECK(LntVmSandboxReadSector(&Sess, 8U, SectorBuf) == LNTVM_SANDBOX_ERR_OOB);

    memset(WriteBuf, 0xCC, sizeof(WriteBuf));
    HOST_CHECK(LntVmSandboxWriteSector(&Sess, 3U, WriteBuf) == LNTVM_SANDBOX_ERR_OK);
    HOST_CHECK(Sess.DirtySectorCount == 1U);
    HOST_CHECK(LntVmSandboxReadSector(&Sess, 3U, SectorBuf) == LNTVM_SANDBOX_ERR_OK);
    HOST_CHECK(memcmp(SectorBuf, WriteBuf, 512U) == 0);
    /* Rewriting same LBA reuses slot without consuming additional quota */
    memset(WriteBuf, 0xDD, sizeof(WriteBuf));
    HOST_CHECK(LntVmSandboxWriteSector(&Sess, 3U, WriteBuf) == LNTVM_SANDBOX_ERR_OK);
    HOST_CHECK(Sess.DirtySectorCount == 1U);

    /* Second distinct sector hits quota=2; third distinct sector MUST be rejected */
    HOST_CHECK(LntVmSandboxWriteSector(&Sess, 5U, WriteBuf) == LNTVM_SANDBOX_ERR_OK);
    HOST_CHECK(Sess.DirtySectorCount == 2U);
    HOST_CHECK(LntVmSandboxWriteSector(&Sess, 6U, WriteBuf) == LNTVM_SANDBOX_ERR_QUOTA);

    /* Base disk image MUST remain 100% immutable byte-for-byte */
    HOST_CHECK(memcmp(BaseDisk, BaseSnapshot, sizeof(BaseDisk)) == 0);

    /* 3. Strict network and host-share isolation */
    HOST_CHECK(LntVmSandboxCheckNetEgress(&Sess, 0x08080808U) == LNTVM_SANDBOX_ERR_NET_DENIED);
    HOST_CHECK(LntVmSandboxCheckNetEgress(&Sess, 0x0A000001U) == LNTVM_SANDBOX_ERR_NET_DENIED);
    HOST_CHECK(Sess.DroppedPackets == 2U);
    HOST_CHECK(LntVmSandboxCheckHostShare(&Sess, 0) == LNTVM_SANDBOX_ERR_SHARE_DENIED);
    HOST_CHECK(LntVmSandboxCheckHostShare(&Sess, 1) == LNTVM_SANDBOX_ERR_SHARE_DENIED);
    HOST_CHECK(Sess.DeniedShareOps == 2U);

    /* 4. Teardown wipes all ephemeral CoW data and blocks post-destroy access */
    LntVmSandboxDestroy(&Sess);
    HOST_CHECK(Sess.Active == 0U && Sess.DirtySectorCount == 0U);
    HOST_CHECK(Sess.Overlay[0].Data[0] == 0U && Sess.Overlay[1].Data[0] == 0U);
    HOST_CHECK(LntVmSandboxReadSector(&Sess, 3U, SectorBuf) == LNTVM_SANDBOX_ERR_STATE);
    HOST_CHECK(LntVmSandboxWriteSector(&Sess, 3U, WriteBuf) == LNTVM_SANDBOX_ERR_STATE);

    /* 5. Host-only network + read-only share policy */
    Pol.NetworkPolicy = LNTVM_NET_POLICY_HOST_ONLY;
    Pol.HostSharePolicy = LNTVM_SHARE_POLICY_READONLY;
    HOST_CHECK(LntVmSandboxCreate(&Sess, BaseDisk, sizeof(BaseDisk), &Pol) == LNTVM_SANDBOX_ERR_OK);
    HOST_CHECK(LntVmSandboxCheckNetEgress(&Sess, 0x0A000202U) == LNTVM_SANDBOX_ERR_OK);
    HOST_CHECK(LntVmSandboxCheckNetEgress(&Sess, 0x01010101U) == LNTVM_SANDBOX_ERR_NET_DENIED);
    HOST_CHECK(LntVmSandboxCheckHostShare(&Sess, 0) == LNTVM_SANDBOX_ERR_OK);
    HOST_CHECK(LntVmSandboxCheckHostShare(&Sess, 1) == LNTVM_SANDBOX_ERR_SHARE_DENIED);
    LntVmSandboxDestroy(&Sess);

    return HOST_CHECK_DONE();
}
