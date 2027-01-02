/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     DXGI 1.6 HDR metadata and swapchain color space validation tests
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include "dll/directx/wine/dxgi/hdr_colorspace_core.c"

static void
TestHdrMetadata(void)
{
    uint8_t Buf[80] = {0};

    /* DXGI_HDR_METADATA_TYPE_NONE requires both size == 0 and metadata == NULL */
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_NONE, 0U, NULL) == 1);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_NONE, 0U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_NONE, 28U, NULL) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_NONE, 28U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_NONE, 1U, NULL) == 0);

    /* DXGI_HDR_METADATA_TYPE_HDR10 requires exact 28-byte payload and non-NULL pointer */
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10, 28U, Buf) == 1);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10, 27U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10, 29U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10, 0U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10, 28U, NULL) == 0);

    /* DXGI_HDR_METADATA_TYPE_HDR10PLUS requires exact 72-byte payload and non-NULL pointer */
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10PLUS, 72U, Buf) == 1);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10PLUS, 71U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10PLUS, 73U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10PLUS, 0U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(DXGI_CORE_HDR_METADATA_TYPE_HDR10PLUS, 72U, NULL) == 0);

    /* Unknown metadata types must be rejected */
    HOST_CHECK(dxgi_validate_hdr_metadata_core(3U, 28U, Buf) == 0);
    HOST_CHECK(dxgi_validate_hdr_metadata_core(0xFFFFFFFFU, 0U, NULL) == 0);
}

static void
TestColorSpaces(void)
{
    static const uint32_t NonFloatFormats[] = {
        DXGI_CORE_FORMAT_B8G8R8A8_UNORM,
        DXGI_CORE_FORMAT_R8G8B8A8_UNORM,
        DXGI_CORE_FORMAT_R10G10B10A2_UNORM,
    };
    static const uint32_t FlipEffects[] = {
        DXGI_CORE_SWAP_EFFECT_FLIP_SEQUENTIAL,
        DXGI_CORE_SWAP_EFFECT_FLIP_DISCARD,
    };
    static const uint32_t BltEffects[] = {
        DXGI_CORE_SWAP_EFFECT_DISCARD,
        DXGI_CORE_SWAP_EFFECT_SEQUENTIAL,
    };
    uint32_t i, e, cs;

    /* Composition swapchains currently support sRGB full range only */
    for (cs = 0U; cs < 25U; ++cs)
    {
        int expect = (cs == DXGI_CORE_CS_RGB_FULL_G22_NONE_P709) ? 1 : 0;
        HOST_CHECK(dxgi_swapchain_color_space_supported_core(
            DXGI_CORE_FORMAT_B8G8R8A8_UNORM, DXGI_CORE_SWAP_EFFECT_FLIP_DISCARD, 1, cs) == expect);
        HOST_CHECK(dxgi_swapchain_color_space_supported_core(
            DXGI_CORE_FORMAT_R16G16B16A16_FLOAT, DXGI_CORE_SWAP_EFFECT_FLIP_DISCARD, 1, cs) == expect);
    }

    /* Blt-model swapchains: R16G16B16A16_FLOAT -> G10 linear only; integer formats -> G22 sRGB only */
    for (e = 0U; e < sizeof(BltEffects) / sizeof(BltEffects[0]); ++e)
    {
        for (cs = 0U; cs < 25U; ++cs)
        {
            HOST_CHECK(dxgi_swapchain_color_space_supported_core(
                DXGI_CORE_FORMAT_R16G16B16A16_FLOAT, BltEffects[e], 0, cs) ==
                (cs == DXGI_CORE_CS_RGB_FULL_G10_NONE_P709 ? 1 : 0));
            for (i = 0U; i < sizeof(NonFloatFormats) / sizeof(NonFloatFormats[0]); ++i)
            {
                HOST_CHECK(dxgi_swapchain_color_space_supported_core(
                    NonFloatFormats[i], BltEffects[e], 0, cs) ==
                    (cs == DXGI_CORE_CS_RGB_FULL_G22_NONE_P709 ? 1 : 0));
            }
        }
    }

    /* Flip-model swapchains: FP16 -> G10 only; UNORM formats -> 8 Win11 SDR/HDR/WCG spaces */
    for (e = 0U; e < sizeof(FlipEffects) / sizeof(FlipEffects[0]); ++e)
    {
        for (cs = 0U; cs < 25U; ++cs)
        {
            int expect_unorm = (cs == 0U || cs == 2U || cs == 3U || cs == 12U ||
                                cs == 14U || cs == 17U || cs == 20U || cs == 21U) ? 1 : 0;

            HOST_CHECK(dxgi_swapchain_color_space_supported_core(
                DXGI_CORE_FORMAT_R16G16B16A16_FLOAT, FlipEffects[e], 0, cs) ==
                (cs == DXGI_CORE_CS_RGB_FULL_G10_NONE_P709 ? 1 : 0));

            for (i = 0U; i < sizeof(NonFloatFormats) / sizeof(NonFloatFormats[0]); ++i)
            {
                HOST_CHECK(dxgi_swapchain_color_space_supported_core(
                    NonFloatFormats[i], FlipEffects[e], 0, cs) == expect_unorm);
            }

            /* Unsupported flip format (e.g. DXGI_FORMAT_UNKNOWN = 0) rejects every color space */
            HOST_CHECK(dxgi_swapchain_color_space_supported_core(0U, FlipEffects[e], 0, cs) == 0);
        }
    }
}

int main(void)
{
    TestHdrMetadata();
    TestColorSpaces();
    return HOST_CHECK_DONE();
}
