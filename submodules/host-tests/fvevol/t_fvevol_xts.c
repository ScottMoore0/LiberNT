/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Verify IEEE 1619 AES-XTS-256, PBKDF2-HMAC-SHA256, and key-slot metadata integrity
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "drivers/storage/fvevol/xts.c"
#include "drivers/storage/fvevol/metadata.c"
#include <hostcheck.h>

int main(void)
{
    /* 1. FIPS 197 Appendix C.3 AES-256 test vector */
    {
        uint8_t Key[32], Pt[16], Ct[16], Rt[16];
        const uint8_t Exp[16] = {
            0x8e,0xa2,0xb7,0xca,0x51,0x67,0x45,0xbf,0xea,0xfc,0x49,0x90,0x4b,0x49,0x60,0x89
        };
        FVE_AES256_CTX Aes;
        int i;
        for (i = 0; i < 32; ++i) Key[i] = (uint8_t)i;
        for (i = 0; i < 16; ++i) Pt[i] = (uint8_t)((i << 4) | i);
        FveAes256Init(&Aes, Key);
        FveAes256EncryptBlock(&Aes, Pt, Ct);
        HOST_CHECK(memcmp(Ct, Exp, 16) == 0);
        FveAes256DecryptBlock(&Aes, Ct, Rt);
        HOST_CHECK(memcmp(Rt, Pt, 16) == 0);
    }

    /* 2. IEEE 1619 / NIST SP 800-38E XTS-AES-256 distinct-key vector (cross-checked against OpenSSL EVP_aes_256_xts) */
    {
        uint8_t Key[64], Pt[32], Ct[32], Dec[32], Ct1[32];
        const uint8_t ExpXts256[32] = {
            0x7d,0x72,0x4e,0xe3,0x02,0x1c,0x44,0xde,0x45,0xc5,0x35,0xb8,0xaa,0xb7,0xb7,0x8f,
            0x60,0x94,0x45,0xcb,0xe4,0x29,0xd3,0x18,0x18,0x4f,0xe4,0xe6,0xc7,0x5d,0xc8,0xa6
        };
        FVE_XTS256_CTX Xts;
        int i;
        memset(Key, 0x11, 32);
        memset(Key + 32, 0x22, 32);
        for (i = 0; i < 32; ++i) Pt[i] = (uint8_t)i;
        FveXts256Init(&Xts, Key);
        HOST_CHECK(FveXts256CryptSector(&Xts, 0x3333333333ULL, Pt, Ct, sizeof(Pt), 1) == 1);
        HOST_CHECK(memcmp(Ct, ExpXts256, 32) == 0);
        HOST_CHECK(FveXts256CryptSector(&Xts, 0x3333333333ULL, Ct, Dec, sizeof(Dec), 0) == 1);
        HOST_CHECK(memcmp(Dec, Pt, 32) == 0);
        /* Different sector index produces distinct ciphertext */
        HOST_CHECK(FveXts256CryptSector(&Xts, 0x3333333334ULL, Pt, Ct1, sizeof(Ct1), 1) == 1);
        HOST_CHECK(memcmp(Ct, Ct1, 32) != 0);
        /* Reject unaligned length */
        HOST_CHECK(FveXts256CryptSector(&Xts, 0, Pt, Ct, 15, 1) == 0);
    }

    /* 3. RFC 6070 / PBKDF2-HMAC-SHA256 vector: password="password", salt="salt", c=1 */
    {
        uint8_t Out[32];
        const uint8_t Exp[32] = {
            0x12,0x0f,0xb6,0xcf,0xfc,0xf8,0xb3,0x2c,0x43,0xe7,0x22,0x52,0x56,0xc4,0xf8,0x37,
            0xa8,0x65,0x48,0xc9,0x2c,0xcc,0x35,0x48,0x08,0x05,0x98,0x7c,0xb7,0x0b,0xe1,0x7b
        };
        FvePbkdf2Sha256((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 1, Out, 32);
        HOST_CHECK(memcmp(Out, Exp, 32) == 0);
    }

    /* 4. Open key-slot metadata seal, passphrase unlock, wrong-passphrase & tamper rejection */
    {
        FVEVOL_HEADER Hdr;
        uint8_t Guid[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
        uint8_t Salt[32], MasterKey[64], Recovered[64];
        int i;
        for (i = 0; i < 32; ++i) Salt[i] = (uint8_t)(0xA0 + i);
        for (i = 0; i < 64; ++i) MasterKey[i] = (uint8_t)(0x11 * (i + 1));

        FveHeaderInit(&Hdr, 2048, 1048576, Guid);
        HOST_CHECK(FveHeaderAddPassphraseSlot(&Hdr, 0, FVEVOL_SLOT_PASSPHRASE,
                                              (const uint8_t *)"open-fve-pass", 13,
                                              Salt, 16, 0, MasterKey) == 1);
        HOST_CHECK(FveHeaderAddPassphraseSlot(&Hdr, 1, FVEVOL_SLOT_TPM2_PCR,
                                              (const uint8_t *)"tpm2-sealed-secret", 18,
                                              Salt, 8, (1U << 0) | (1U << 7), MasterKey) == 1);
        FveHeaderSealMac(&Hdr, MasterKey);

        HOST_CHECK(FveHeaderUnlockWithPassphrase(&Hdr, (const uint8_t *)"open-fve-pass", 13, Recovered) == 1);
        HOST_CHECK(memcmp(Recovered, MasterKey, 64) == 0);
        HOST_CHECK(FveHeaderUnlockWithPassphrase(&Hdr, (const uint8_t *)"wrong-pass", 10, Recovered) == 0);

        /* Tamper with DataStartSector -> HeaderMac rejects */
        Hdr.DataStartSector ^= 1;
        HOST_CHECK(FveHeaderUnlockWithPassphrase(&Hdr, (const uint8_t *)"open-fve-pass", 13, Recovered) == 0);
    }

    return HOST_CHECK_DONE();
}
