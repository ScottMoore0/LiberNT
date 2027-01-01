/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     End-to-end UEFI pre-boot FVE unlock, TPM2_Unseal framing, and XTS sector decrypt tests
 */

#include <hostcheck.h>
#include <string.h>
#include "xts.c"
#include "metadata.c"
#include "boot_unlock.c"

int main(void)
{
    FVEVOL_HEADER Hdr;
    FVEVOL_BOOT_HANDOFF Handoff;
    FVE_XTS256_CTX EncCtx, DecCtx;
    uint8_t VolGuid[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
    uint8_t MasterKey[64], RecoveredKey[64], Salt[32], Auth[32], TpmCmd[128];
    uint8_t Plain[512], Cipher[512], Dec[512];
    const uint8_t Pass[] = "LiberNT-Recovery-Passphrase-2027";
    size_t i;

    for (i = 0; i < 64; ++i) MasterKey[i] = (uint8_t)(i ^ 0xA5U);
    for (i = 0; i < 32; ++i) { Salt[i] = (uint8_t)(i + 1); Auth[i] = (uint8_t)(0xF0U - i); }
    for (i = 0; i < 512; ++i) Plain[i] = (uint8_t)((i * 37U) & 0xFFU);

    /* Encrypt sector 0 with master key */
    FveXts256Init(&EncCtx, MasterKey);
    memcpy(Cipher, Plain, 512);
    FveXts256CryptSector(&EncCtx, 0ULL, Plain, Cipher, 512, 1);
    HOST_CHECK(memcmp(Cipher, Plain, 512) != 0);

    /* Create volume header + keyslot, run UEFI pre-boot unlock -> sealed handoff -> consume -> decrypt */
    FveHeaderInit(&Hdr, 64, 4096, VolGuid);
    HOST_CHECK(FveHeaderAddPassphraseSlot(&Hdr, 0, FVEVOL_SLOT_PASSPHRASE, Pass, sizeof(Pass) - 1,
                                          Salt, 200, 0x0080U, MasterKey) == 1);
    FveHeaderSealMac(&Hdr, MasterKey);
    HOST_CHECK(FveBootUnlockToHandoff(&Hdr, Pass, sizeof(Pass) - 1, 0x0080U, &Handoff) == 1);
    HOST_CHECK(FveBootHandoffConsume(&Handoff, VolGuid, RecoveredKey) == 1);
    HOST_CHECK(memcmp(RecoveredKey, MasterKey, 64) == 0);

    /* Second consume must fail (one-time self-zeroing) */
    HOST_CHECK(FveBootHandoffConsume(&Handoff, VolGuid, RecoveredKey) == 0);

    FveXts256Init(&DecCtx, RecoveredKey);
    memcpy(Dec, Cipher, 512);
    FveXts256CryptSector(&DecCtx, 0ULL, Cipher, Dec, 512, 0);
    HOST_CHECK(memcmp(Dec, Plain, 512) == 0);

    /* Verify TPM2_Unseal command header */
    HOST_CHECK(FveBuildTpm2UnsealCmd(0x81000001U, Auth, TpmCmd, sizeof(TpmCmd)) == 59U);
    HOST_CHECK(TpmCmd[0] == 0x80U && TpmCmd[1] == 0x02U && TpmCmd[8] == 0x01U && TpmCmd[9] == 0x5EU);

    HOST_CHECK_DONE();
}
