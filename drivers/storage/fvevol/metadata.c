/*
 * PROJECT:     LiberNT Open-Standards Full-Volume Encryption Filter Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Open key-slot metadata header, passphrase wrapping, and tamper authentication
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include "fvevol.h"

static int ConstTimeEqual(const uint8_t *a, const uint8_t *b, size_t n)
{
    uint8_t diff = 0;
    size_t i;
    for (i = 0; i < n; ++i)
        diff |= a[i] ^ b[i];
    return diff == 0;
}

void FveHeaderInit(FVEVOL_HEADER *Header, uint64_t DataStartSector, uint64_t VolumeSectors,
                   const uint8_t VolumeGuid[16])
{
    memset(Header, 0, sizeof(*Header));
    memcpy(Header->Magic, FVEVOL_MAGIC, 8);
    Header->Version = FVEVOL_VERSION;
    Header->SectorSize = FVEVOL_SECTOR_SIZE;
    Header->DataStartSector = DataStartSector;
    Header->VolumeSectors = VolumeSectors;
    if (VolumeGuid)
        memcpy(Header->VolumeGuid, VolumeGuid, 16);
}

int FveHeaderAddPassphraseSlot(FVEVOL_HEADER *Header, uint32_t SlotIndex, uint32_t SlotType,
                               const uint8_t *Passphrase, size_t PassLen,
                               const uint8_t Salt[FVEVOL_SALT_BYTES], uint32_t Iterations,
                               uint32_t PcrMask, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES])
{
    FVEVOL_KEYSLOT *Slot;
    uint8_t Derived[FVEVOL_XTS_KEY_BYTES + 32];
    size_t i;

    if (!Header || SlotIndex >= FVEVOL_MAX_KEYSLOTS || !Passphrase || PassLen == 0 ||
        !Salt || Iterations == 0 || !MasterKey || SlotType == FVEVOL_SLOT_UNUSED)
    {
        return 0;
    }

    Slot = &Header->Slots[SlotIndex];
    memset(Slot, 0, sizeof(*Slot));
    Slot->Type = SlotType;
    Slot->Iterations = Iterations;
    Slot->PcrMask = PcrMask;
    memcpy(Slot->Salt, Salt, FVEVOL_SALT_BYTES);

    FvePbkdf2Sha256(Passphrase, PassLen, Salt, FVEVOL_SALT_BYTES, Iterations, Derived, sizeof(Derived));
    for (i = 0; i < FVEVOL_XTS_KEY_BYTES; ++i)
        Slot->WrappedMasterKey[i] = MasterKey[i] ^ Derived[i];
    FveHmacSha256(Derived + FVEVOL_XTS_KEY_BYTES, 32,
                  Slot->WrappedMasterKey, FVEVOL_XTS_KEY_BYTES, Slot->SlotMac);
    memset(Derived, 0, sizeof(Derived));
    return 1;
}

void FveHeaderSealMac(FVEVOL_HEADER *Header, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES])
{
    FveHmacSha256(MasterKey, FVEVOL_XTS_KEY_BYTES,
                  (const uint8_t *)Header, offsetof(FVEVOL_HEADER, HeaderMac),
                  Header->HeaderMac);
}

int FveHeaderVerifyMac(const FVEVOL_HEADER *Header, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES])
{
    uint8_t Expected[FVEVOL_MAC_BYTES];

    if (!Header || !MasterKey)
        return 0;
    if (memcmp(Header->Magic, FVEVOL_MAGIC, 8) != 0 || Header->Version != FVEVOL_VERSION ||
        Header->SectorSize == 0 || (Header->SectorSize & 15) != 0)
    {
        return 0;
    }
    FveHmacSha256(MasterKey, FVEVOL_XTS_KEY_BYTES,
                  (const uint8_t *)Header, offsetof(FVEVOL_HEADER, HeaderMac),
                  Expected);
    return ConstTimeEqual(Expected, Header->HeaderMac, FVEVOL_MAC_BYTES);
}

int FveHeaderUnlockWithPassphrase(const FVEVOL_HEADER *Header, const uint8_t *Passphrase,
                                  size_t PassLen, uint8_t MasterKeyOut[FVEVOL_XTS_KEY_BYTES])
{
    uint32_t s;

    if (!Header || !Passphrase || PassLen == 0 || !MasterKeyOut)
        return 0;
    if (memcmp(Header->Magic, FVEVOL_MAGIC, 8) != 0 || Header->Version != FVEVOL_VERSION)
        return 0;

    for (s = 0; s < FVEVOL_MAX_KEYSLOTS; ++s)
    {
        const FVEVOL_KEYSLOT *Slot = &Header->Slots[s];
        uint8_t Derived[FVEVOL_XTS_KEY_BYTES + 32];
        uint8_t CheckMac[FVEVOL_MAC_BYTES];
        uint8_t Candidate[FVEVOL_XTS_KEY_BYTES];
        size_t i;

        if (Slot->Type == FVEVOL_SLOT_UNUSED || Slot->Iterations == 0)
            continue;
        FvePbkdf2Sha256(Passphrase, PassLen, Slot->Salt, FVEVOL_SALT_BYTES,
                        Slot->Iterations, Derived, sizeof(Derived));
        FveHmacSha256(Derived + FVEVOL_XTS_KEY_BYTES, 32,
                      Slot->WrappedMasterKey, FVEVOL_XTS_KEY_BYTES, CheckMac);
        if (ConstTimeEqual(CheckMac, Slot->SlotMac, FVEVOL_MAC_BYTES))
        {
            for (i = 0; i < FVEVOL_XTS_KEY_BYTES; ++i)
                Candidate[i] = Slot->WrappedMasterKey[i] ^ Derived[i];
            memset(Derived, 0, sizeof(Derived));
            if (FveHeaderVerifyMac(Header, Candidate))
            {
                memcpy(MasterKeyOut, Candidate, FVEVOL_XTS_KEY_BYTES);
                memset(Candidate, 0, sizeof(Candidate));
                return 1;
            }
            memset(Candidate, 0, sizeof(Candidate));
        }
        else
        {
            memset(Derived, 0, sizeof(Derived));
        }
    }
    return 0;
}

int FveBootHandoffSeal(FVEVOL_BOOT_HANDOFF *Block, const uint8_t VolumeGuid[16],
                       uint32_t PcrMask, const uint8_t MasterKey[FVEVOL_XTS_KEY_BYTES])
{
    if (!Block || !VolumeGuid || !MasterKey)
        return 0;
    memset(Block, 0, sizeof(*Block));
    memcpy(Block->Magic, FVEVOL_HANDOFF_MAGIC, 8);
    Block->Version = FVEVOL_VERSION;
    Block->PcrMask = PcrMask;
    memcpy(Block->VolumeGuid, VolumeGuid, 16);
    memcpy(Block->MasterKey, MasterKey, FVEVOL_XTS_KEY_BYTES);
    FveSha256((const uint8_t *)Block, offsetof(FVEVOL_BOOT_HANDOFF, HandoffMac), Block->HandoffMac);
    return 1;
}

int FveBootHandoffConsume(FVEVOL_BOOT_HANDOFF *Block, const uint8_t ExpectedGuid[16],
                          uint8_t MasterKeyOut[FVEVOL_XTS_KEY_BYTES])
{
    uint8_t ExpectedMac[FVEVOL_MAC_BYTES];
    int Ok;

    if (!Block || !ExpectedGuid || !MasterKeyOut)
        return 0;
    if (memcmp(Block->Magic, FVEVOL_HANDOFF_MAGIC, 8) != 0 || Block->Version != FVEVOL_VERSION)
    {
        memset(Block, 0, sizeof(*Block));
        return 0;
    }
    FveSha256((const uint8_t *)Block, offsetof(FVEVOL_BOOT_HANDOFF, HandoffMac), ExpectedMac);
    Ok = ConstTimeEqual(ExpectedMac, Block->HandoffMac, FVEVOL_MAC_BYTES) &&
         ConstTimeEqual(Block->VolumeGuid, ExpectedGuid, 16);
    if (Ok)
        memcpy(MasterKeyOut, Block->MasterKey, FVEVOL_XTS_KEY_BYTES);
    /* Always wipe transient boot handoff key material after one-time consumption */
    memset(Block, 0, sizeof(*Block));
    return Ok;
}
