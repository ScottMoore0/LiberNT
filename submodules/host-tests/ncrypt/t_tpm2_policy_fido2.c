/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Verify TPM 2.0 measured boot PCR extend/quote/unseal policy and FIDO2/WebAuthn assertions
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#define HOSTWDK_BUILD 1
#include <hostcheck.h>
#include <string.h>
#include "dll/win32/ncrypt/tpm2_policy_fido2.c"

int main(void)
{
    {
        static const uint8_t ExpectedAbc[32] = {
            0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
            0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad
        };
        uint8_t Digest[32];
        Tpm2Sha256((const uint8_t *)"abc", 3U, Digest);
        HOST_CHECK(memcmp(Digest, ExpectedAbc, 32U) == 0);
    }

    {
        TPM2_MEASURED_BANK Bank;
        TPM2_PCR_QUOTE Quote;
        TPM2_SEALED_BLOB Blob;
        uint8_t Cmd[128];
        uint8_t BootDigest[32], KernelDigest[32], EvilDigest[32];
        uint8_t Nonce[32], WrongNonce[32], AkKey[32], StorageKey[32];
        const uint8_t Secret[] = "LiberNT-FVE-Volume-Master-Key-256";
        uint8_t Unsealed[64];
        size_t UnsealedLen = 0, CmdLen;
        uint32_t PolicyMask = (1U << 0) | (1U << 7);

        Tpm2BankInit(&Bank);
        Tpm2Sha256((const uint8_t *)"OVMF_FIRMWARE_V1", 16U, BootDigest);
        Tpm2Sha256((const uint8_t *)"BOOTMGFW_SB_STATE", 17U, KernelDigest);
        Tpm2Sha256((const uint8_t *)"TAMPERED_DRIVER", 15U, EvilDigest);
        memset(Nonce, 0x42, sizeof(Nonce));
        memset(WrongNonce, 0x43, sizeof(WrongNonce));
        memset(AkKey, 0x77, sizeof(AkKey));
        memset(StorageKey, 0x99, sizeof(StorageKey));

        CmdLen = Tpm2BuildPcrExtendSha256(Cmd, sizeof(Cmd), 7U, KernelDigest);
        HOST_CHECK(CmdLen == 65U && Cmd[9] == 0x82 && Cmd[13] == 7U);
        HOST_CHECK(Tpm2BuildPcrExtendSha256(Cmd, 64U, 7U, KernelDigest) == 0U);
        HOST_CHECK(Tpm2BuildPcrExtendSha256(Cmd, sizeof(Cmd), 24U, KernelDigest) == 0U);

        CmdLen = Tpm2BuildQuoteSha256(Cmd, sizeof(Cmd), 0x81010002U, Nonce, 32U, PolicyMask);
        HOST_CHECK(CmdLen == 73U && Cmd[9] == 0x58);
        HOST_CHECK(Tpm2BuildQuoteSha256(Cmd, 40U, 0x81010002U, Nonce, 32U, PolicyMask) == 0U);

        HOST_CHECK(Tpm2PcrExtend(&Bank, 24U, BootDigest) == 0);
        HOST_CHECK(Tpm2PcrExtend(&Bank, 0U, BootDigest) == 1);
        HOST_CHECK(Tpm2PcrExtend(&Bank, 7U, KernelDigest) == 1);
        HOST_CHECK(Bank.ExtendCount == 2U);

        HOST_CHECK(Tpm2GenerateQuote(&Bank, PolicyMask, Nonce, AkKey, &Quote) == 1);
        HOST_CHECK(Tpm2VerifyQuote(&Bank, &Quote, Nonce, AkKey) == 1);
        HOST_CHECK(Tpm2VerifyQuote(&Bank, &Quote, WrongNonce, AkKey) == 0);
        Quote.Signature[0] ^= 0x01U;
        HOST_CHECK(Tpm2VerifyQuote(&Bank, &Quote, Nonce, AkKey) == 0);
        Quote.Signature[0] ^= 0x01U;

        HOST_CHECK(Tpm2SealSecretWithPcrPolicy(&Bank, PolicyMask, StorageKey, Secret, sizeof(Secret), &Blob) == 1);
        HOST_CHECK(Tpm2UnsealSecretWithPcrPolicy(&Bank, StorageKey, &Blob, Unsealed, sizeof(Unsealed), &UnsealedLen) == 1);
        HOST_CHECK(UnsealedLen == sizeof(Secret) && memcmp(Unsealed, Secret, sizeof(Secret)) == 0);

        HOST_CHECK(Tpm2PcrExtend(&Bank, 4U, EvilDigest) == 1);
        HOST_CHECK(Tpm2UnsealSecretWithPcrPolicy(&Bank, StorageKey, &Blob, Unsealed, sizeof(Unsealed), &UnsealedLen) == 1);

        HOST_CHECK(Tpm2PcrExtend(&Bank, 7U, EvilDigest) == 1);
        HOST_CHECK(Tpm2UnsealSecretWithPcrPolicy(&Bank, StorageKey, &Blob, Unsealed, sizeof(Unsealed), &UnsealedLen) == 0);
        HOST_CHECK(UnsealedLen == 0U && Unsealed[0] == 0U);
        HOST_CHECK(Tpm2VerifyQuote(&Bank, &Quote, Nonce, AkKey) == 0);
    }

    {
        FIDO2_CREDENTIAL Cred;
        uint8_t Key[32];
        uint8_t AuthData[64];
        uint8_t Sig[32];
        const uint8_t Challenge1[] = "{\"type\":\"webauthn.get\",\"challenge\":\"nonce1\",\"origin\":\"https://login.libernt.org\"}";
        const uint8_t Challenge2[] = "{\"type\":\"webauthn.get\",\"challenge\":\"nonce2\",\"origin\":\"https://login.libernt.org\"}";

        memset(Key, 0x5C, sizeof(Key));
        HOST_CHECK(Fido2RegisterCredential(&Cred, "", Key) == 0);
        HOST_CHECK(Fido2RegisterCredential(&Cred, "login.libernt.org", Key) == 1);

        HOST_CHECK(Fido2BuildAssertion(&Cred, FIDO2_FLAG_UP | FIDO2_FLAG_UV, 1U,
                                       Challenge1, sizeof(Challenge1) - 1U,
                                       AuthData, sizeof(AuthData), Sig) == 1);
        HOST_CHECK(Fido2VerifyAssertion(&Cred, "login.libernt.org", 1,
                                        AuthData, FIDO2_AUTH_DATA_MIN_LEN,
                                        Challenge1, sizeof(Challenge1) - 1U, Sig) == 1);
        HOST_CHECK(Cred.SignCount == 1U);

        HOST_CHECK(Fido2VerifyAssertion(&Cred, "login.libernt.org", 1,
                                        AuthData, FIDO2_AUTH_DATA_MIN_LEN,
                                        Challenge1, sizeof(Challenge1) - 1U, Sig) == 0);

        HOST_CHECK(Fido2BuildAssertion(&Cred, FIDO2_FLAG_UP, 2U,
                                       Challenge2, sizeof(Challenge2) - 1U,
                                       AuthData, sizeof(AuthData), Sig) == 1);
        HOST_CHECK(Fido2VerifyAssertion(&Cred, "login.libernt.org", 1,
                                        AuthData, FIDO2_AUTH_DATA_MIN_LEN,
                                        Challenge2, sizeof(Challenge2) - 1U, Sig) == 0);
        HOST_CHECK(Cred.SignCount == 1U);

        HOST_CHECK(Fido2BuildAssertion(&Cred, FIDO2_FLAG_UP | FIDO2_FLAG_UV, 2U,
                                       Challenge2, sizeof(Challenge2) - 1U,
                                       AuthData, sizeof(AuthData), Sig) == 1);
        HOST_CHECK(Fido2VerifyAssertion(&Cred, "phishing.example.com", 1,
                                        AuthData, FIDO2_AUTH_DATA_MIN_LEN,
                                        Challenge2, sizeof(Challenge2) - 1U, Sig) == 0);
        HOST_CHECK(Fido2VerifyAssertion(&Cred, "login.libernt.org", 1,
                                        AuthData, FIDO2_AUTH_DATA_MIN_LEN,
                                        Challenge1, sizeof(Challenge1) - 1U, Sig) == 0);
        HOST_CHECK(Fido2VerifyAssertion(&Cred, "login.libernt.org", 1,
                                        AuthData, FIDO2_AUTH_DATA_MIN_LEN - 1U,
                                        Challenge2, sizeof(Challenge2) - 1U, Sig) == 0);
        Sig[15] ^= 0x80U;
        HOST_CHECK(Fido2VerifyAssertion(&Cred, "login.libernt.org", 1,
                                        AuthData, FIDO2_AUTH_DATA_MIN_LEN,
                                        Challenge2, sizeof(Challenge2) - 1U, Sig) == 0);
        Sig[15] ^= 0x80U;
        HOST_CHECK(Cred.SignCount == 1U);

        HOST_CHECK(Fido2VerifyAssertion(&Cred, "login.libernt.org", 1,
                                        AuthData, FIDO2_AUTH_DATA_MIN_LEN,
                                        Challenge2, sizeof(Challenge2) - 1U, Sig) == 1);
        HOST_CHECK(Cred.SignCount == 2U);
    }

    return HOST_CHECK_DONE();
}
