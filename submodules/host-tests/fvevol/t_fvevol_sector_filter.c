/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Live fvevol multi-sector IRP read/write crypto & metadata protection tests
 */

#include <hostcheck.h>
#include <string.h>
#include "xts.c"
#include "metadata.c"
#include "sector_filter.c"

int main(void)
{
    FVEVOL_HEADER Hdr;
    FVEVOL_FILTER_VOLUME Vol;
    uint8_t Guid[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
    uint8_t Key[64];
    uint8_t Plain[2048], Cipher[2048], Dec[2048];
    size_t i;

    for (i = 0; i < 64U; ++i) Key[i] = (uint8_t)(0x30U + i);
    for (i = 0; i < sizeof(Plain); ++i) Plain[i] = (uint8_t)((i * 7U) ^ 0x5AU);

    FveHeaderInit(&Hdr, 16ULL, 1024ULL, Guid);
    HOST_CHECK(FveFilterVolumeInit(&Vol, &Hdr) == FVEVOL_IO_OK);

    /* Locked volume refuses data-region read/write */
    HOST_CHECK(FveFilterProcessWriteIrp(&Vol, 16ULL * 512ULL, Plain, Cipher, 1024U) == FVEVOL_IO_ERR_LOCKED);
    HOST_CHECK(FveFilterProcessReadIrp(&Vol, 16ULL * 512ULL, Cipher, Dec, 1024U) == FVEVOL_IO_ERR_LOCKED);

    /* Unlock volume */
    HOST_CHECK(FveFilterVolumeUnlock(&Vol, Key) == FVEVOL_IO_OK);

    /* Metadata-region raw write is refused */
    HOST_CHECK(FveFilterProcessWriteIrp(&Vol, 0ULL, Plain, Cipher, 512U) == FVEVOL_IO_ERR_METADATA_PROTECT);
    HOST_CHECK(FveFilterProcessWriteIrp(&Vol, 15ULL * 512ULL, Plain, Cipher, 1024U) == FVEVOL_IO_ERR_METADATA_PROTECT);

    /* Unaligned & out-of-range rejected */
    HOST_CHECK(FveFilterProcessWriteIrp(&Vol, 16ULL * 512ULL + 128ULL, Plain, Cipher, 512U) == FVEVOL_IO_ERR_UNALIGNED);
    HOST_CHECK(FveFilterProcessWriteIrp(&Vol, 1023ULL * 512ULL, Plain, Cipher, 1024U) == FVEVOL_IO_ERR_OUT_OF_RANGE);

    /* Multi-sector (4 sectors = 2048 B) write encrypt + read decrypt round-trip */
    HOST_CHECK(FveFilterProcessWriteIrp(&Vol, 32ULL * 512ULL, Plain, Cipher, sizeof(Plain)) == FVEVOL_IO_OK);
    HOST_CHECK(memcmp(Plain, Cipher, sizeof(Plain)) != 0);
    /* Identical plaintext in different sectors must produce distinct ciphertexts (per-sector tweak) */
    memset(Plain, 0xCC, 1024U);
    HOST_CHECK(FveFilterProcessWriteIrp(&Vol, 40ULL * 512ULL, Plain, Cipher, 1024U) == FVEVOL_IO_OK);
    HOST_CHECK(memcmp(Cipher, Cipher + 512U, 512U) != 0);
    HOST_CHECK(FveFilterProcessReadIrp(&Vol, 40ULL * 512ULL, Cipher, Dec, 1024U) == FVEVOL_IO_OK);
    HOST_CHECK(memcmp(Plain, Dec, 1024U) == 0);

    /* Lock wipes key material and re-blocks I/O */
    FveFilterVolumeLock(&Vol);
    HOST_CHECK(FveFilterProcessReadIrp(&Vol, 40ULL * 512ULL, Cipher, Dec, 512U) == FVEVOL_IO_ERR_LOCKED);

    HOST_CHECK_DONE();
}
