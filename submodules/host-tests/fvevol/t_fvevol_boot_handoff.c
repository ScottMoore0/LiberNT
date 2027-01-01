/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify one-time pre-boot FVE volume-key handoff integrity and zeroization
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/storage/fvevol/xts.c"
#include "drivers/storage/fvevol/metadata.c"
#include <hostcheck.h>

int main(void)
{
    FVEVOL_BOOT_HANDOFF Blk;
    uint8_t Guid[16] = { 0x10,0x20,0x30,0x40,0x50,0x60,0x70,0x80,1,2,3,4,5,6,7,8 };
    uint8_t BadGuid[16] = { 0xFF };
    uint8_t Key[64], Out[64], Zero[64];
    int i;

    for (i = 0; i < 64; ++i) Key[i] = (uint8_t)(i ^ 0x5A);
    memset(Zero, 0, sizeof(Zero));

    /* 1. Seal & consume succeeds once, then block is wiped */
    HOST_CHECK(FveBootHandoffSeal(&Blk, Guid, (1U << 0) | (1U << 7), Key) == 1);
    HOST_CHECK(FveBootHandoffConsume(&Blk, Guid, Out) == 1);
    HOST_CHECK(memcmp(Out, Key, 64) == 0);
    HOST_CHECK(memcmp(Blk.MasterKey, Zero, 64) == 0);
    /* Replay rejected */
    HOST_CHECK(FveBootHandoffConsume(&Blk, Guid, Out) == 0);

    /* 2. Tampered MAC or wrong volume GUID rejected & wiped */
    HOST_CHECK(FveBootHandoffSeal(&Blk, Guid, 1U, Key) == 1);
    Blk.PcrMask ^= 2U;
    HOST_CHECK(FveBootHandoffConsume(&Blk, Guid, Out) == 0);
    HOST_CHECK(memcmp(Blk.MasterKey, Zero, 64) == 0);

    HOST_CHECK(FveBootHandoffSeal(&Blk, Guid, 1U, Key) == 1);
    HOST_CHECK(FveBootHandoffConsume(&Blk, BadGuid, Out) == 0);
    HOST_CHECK(memcmp(Blk.MasterKey, Zero, 64) == 0);

    return HOST_CHECK_DONE();
}
