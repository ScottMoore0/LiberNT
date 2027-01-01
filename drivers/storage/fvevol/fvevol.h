/*
 * PROJECT:     LiberNT Open-Standards Full-Volume Encryption Filter Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     IEEE 1619 AES-XTS-256 volume encryption, key-slot metadata, and TPM 2.0 sealing
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _FVEVOL_H_
#define _FVEVOL_H_

#include <stdint.h>
#include <stddef.h>

#define FVEVOL_MAGIC            "LNTFVE01"
#define FVEVOL_VERSION          1U
#define FVEVOL_SECTOR_SIZE      512U
#define FVEVOL_XTS_KEY_BYTES    64U /* 256-bit data key + 256-bit tweak key */
#define FVEVOL_SALT_BYTES       32U
#define FVEVOL_MAC_BYTES        32U
#define FVEVOL_MAX_KEYSLOTS     8U

#define FVEVOL_SLOT_UNUSED      0U
#define FVEVOL_SLOT_PASSPHRASE  1U
#define FVEVOL_SLOT_RECOVERY    2U
#define FVEVOL_SLOT_TPM2_PCR    3U

#define FVEVOL_STATE_UNENCRYPTED 0U
#define FVEVOL_STATE_LOCKED      1U
#define FVEVOL_STATE_UNLOCKED    2U

typedef struct _FVE_AES256_CTX
{
    uint32_t EncRoundKeys[60];
    uint32_t DecRoundKeys[60];
} FVE_AES256_CTX;

typedef struct _FVE_XTS256_CTX
{
    FVE_AES256_CTX DataKey;
    FVE_AES256_CTX TweakKey;
} FVE_XTS256_CTX;

typedef struct _FVEVOL_KEYSLOT
{
    uint32_t Type;
    uint32_t Iterations;
    uint32_t PcrMask;
    uint32_t Reserved;
    uint8_t Salt[FVEVOL_SALT_BYTES];
    uint8_t WrappedMasterKey[FVEVOL_XTS_KEY_BYTES];
    uint8_t SlotMac[FVEVOL_MAC_BYTES];
} FVEVOL_KEYSLOT;

typedef struct _FVEVOL_HEADER
{
    uint8_t Magic[8];
    uint32_t Version;
    uint32_t SectorSize;
    uint64_t DataStartSector;
    uint64_t VolumeSectors;
    uint8_t VolumeGuid[16];
    FVEVOL_KEYSLOT Slots[FVEVOL_MAX_KEYSLOTS];
    uint8_t HeaderMac[FVEVOL_MAC_BYTES];
} FVEVOL_HEADER;

typedef struct _FVEVOL_STATUS_INFO
{
    uint32_t Version;
    uint32_t State;
    uint32_t SectorSize;
    uint32_t ActiveSlots;
    uint64_t DataStartSector;
    uint64_t VolumeSectors;
} FVEVOL_STATUS_INFO;

typedef struct _FVEVOL_UNLOCK_REQUEST
{
    uint32_t KeyLength;
    uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES];
} FVEVOL_UNLOCK_REQUEST;

#ifndef CTL_CODE
#define FILE_DEVICE_DISK        0x00000007
#define METHOD_BUFFERED         0
#define FILE_READ_ACCESS        0x0001
#define FILE_WRITE_ACCESS       0x0002
#define CTL_CODE(t, f, m, a)    (((t) << 16) | ((a) << 14) | ((f) << 2) | (m))
#endif

#define IOCTL_FVEVOL_QUERY_STATUS CTL_CODE(FILE_DEVICE_DISK, 0x910, METHOD_BUFFERED, FILE_READ_ACCESS)
#define IOCTL_FVEVOL_UNLOCK_KEY   CTL_CODE(FILE_DEVICE_DISK, 0x911, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_FVEVOL_LOCK         CTL_CODE(FILE_DEVICE_DISK, 0x912, METHOD_BUFFERED, FILE_WRITE_ACCESS)
#define IOCTL_FVEVOL_CRYPT_SECTOR CTL_CODE(FILE_DEVICE_DISK, 0x913, METHOD_BUFFERED, FILE_READ_ACCESS | FILE_WRITE_ACCESS)

typedef struct _FVEVOL_CRYPT_SECTOR_REQ
{
    uint64_t SectorIndex;
    uint32_t Encrypt;
    uint32_t DataLength;
    uint8_t  Data[FVEVOL_SECTOR_SIZE];
} FVEVOL_CRYPT_SECTOR_REQ;

/* Core crypto (arch-neutral, zero heap allocation) */
void FveAes256Init(FVE_AES256_CTX *Ctx, const uint8_t Key[32]);
void FveAes256EncryptBlock(const FVE_AES256_CTX *Ctx, const uint8_t In[16], uint8_t Out[16]);
void FveAes256DecryptBlock(const FVE_AES256_CTX *Ctx, const uint8_t In[16], uint8_t Out[16]);

void FveXts256Init(FVE_XTS256_CTX *Ctx, const uint8_t Key[FVEVOL_XTS_KEY_BYTES]);
int FveXts256CryptSector(const FVE_XTS256_CTX *Ctx, uint64_t SectorIndex,
                         const uint8_t *In, uint8_t *Out, size_t Length, int Encrypt);

void FveSha256(const uint8_t *Data, size_t Len, uint8_t Out[32]);
void FveHmacSha256(const uint8_t *Key, size_t KeyLen, const uint8_t *Data, size_t DataLen, uint8_t Out[32]);
void FvePbkdf2Sha256(const uint8_t *Password, size_t PassLen, const uint8_t *Salt, size_t SaltLen,
                     uint32_t Iterations, uint8_t *Out, size_t OutLen);

/* Open key-slot metadata management */
void FveHeaderInit(FVEVOL_HEADER *Header, uint64_t DataStartSector, uint64_t VolumeSectors,
                   const uint8_t VolumeGuid[16]);
int FveHeaderAddPassphraseSlot(FVEVOL_HEADER *Header, uint32_t SlotIndex, uint32_t SlotType,
                               const uint8_t *Passphrase, size_t PassLen,
                               const uint8_t Salt[FVEVOL_SALT_BYTES], uint32_t Iterations,
                               uint32_t PcrMask, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES]);
void FveHeaderSealMac(FVEVOL_HEADER *Header, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES]);
int FveHeaderUnlockWithPassphrase(const FVEVOL_HEADER *Header, const uint8_t *Passphrase,
                                  size_t PassLen, uint8_t MasterKeyOut[FVEVOL_XTS_KEY_BYTES]);
int FveHeaderVerifyMac(const FVEVOL_HEADER *Header, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES]);


#define FVEVOL_HANDOFF_MAGIC "LNTFVHK1"

typedef struct _FVEVOL_BOOT_HANDOFF
{
    uint8_t Magic[8];
    uint32_t Version;
    uint32_t PcrMask;
    uint8_t VolumeGuid[16];
    uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES];
    uint8_t HandoffMac[FVEVOL_MAC_BYTES];
} FVEVOL_BOOT_HANDOFF;

int FveBootHandoffSeal(FVEVOL_BOOT_HANDOFF *Block, const uint8_t VolumeGuid[16],
                       uint32_t PcrMask, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES]);
int FveBootHandoffConsume(FVEVOL_BOOT_HANDOFF *Block, const uint8_t ExpectedGuid[16],
                          uint8_t MasterKeyOut[FVEVOL_XTS_KEY_BYTES]);

size_t FveBuildTpm2UnsealCmd(uint32_t ObjectHandle, const uint8_t AuthHmac[32],
                             uint8_t *OutBuf, size_t OutCap);
int FveBootUnlockToHandoff(const FVEVOL_HEADER *Header,
                           const uint8_t *Passphrase, size_t PassLen,
                           uint32_t PcrMask,
                           FVEVOL_BOOT_HANDOFF *HandoffOut);

#endif /* _FVEVOL_H_ */
