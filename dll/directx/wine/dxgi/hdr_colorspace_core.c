/*
 * PROJECT:     LiberNT DXGI
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     DXGI 1.6 HDR metadata and swapchain color space validation core
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include "hdr_colorspace_core.h"

int dxgi_validate_hdr_metadata_core(uint32_t type, uint32_t size, const void *metadata)
{
    switch (type)
    {
        case DXGI_CORE_HDR_METADATA_TYPE_NONE:
            return (size == 0U && metadata == NULL) ? 1 : 0;

        case DXGI_CORE_HDR_METADATA_TYPE_HDR10:
            return (size == DXGI_CORE_HDR10_METADATA_SIZE && metadata != NULL) ? 1 : 0;

        case DXGI_CORE_HDR_METADATA_TYPE_HDR10PLUS:
            return (size == DXGI_CORE_HDR10PLUS_METADATA_SIZE && metadata != NULL) ? 1 : 0;

        default:
            return 0;
    }
}

int dxgi_swapchain_color_space_supported_core(uint32_t format,
                                              uint32_t swap_effect,
                                              int composition,
                                              uint32_t color_space)
{
    int is_flip;

    if (composition)
        return (color_space == DXGI_CORE_CS_RGB_FULL_G22_NONE_P709) ? 1 : 0;

    is_flip = (swap_effect == DXGI_CORE_SWAP_EFFECT_FLIP_SEQUENTIAL ||
               swap_effect == DXGI_CORE_SWAP_EFFECT_FLIP_DISCARD);

    if (!is_flip)
    {
        if (format == DXGI_CORE_FORMAT_R16G16B16A16_FLOAT)
            return (color_space == DXGI_CORE_CS_RGB_FULL_G10_NONE_P709) ? 1 : 0;
        return (color_space == DXGI_CORE_CS_RGB_FULL_G22_NONE_P709) ? 1 : 0;
    }

    if (format == DXGI_CORE_FORMAT_R16G16B16A16_FLOAT)
        return (color_space == DXGI_CORE_CS_RGB_FULL_G10_NONE_P709) ? 1 : 0;

    if (format != DXGI_CORE_FORMAT_B8G8R8A8_UNORM &&
        format != DXGI_CORE_FORMAT_R8G8B8A8_UNORM &&
        format != DXGI_CORE_FORMAT_R10G10B10A2_UNORM)
        return 0;

    switch (color_space)
    {
        case DXGI_CORE_CS_RGB_FULL_G22_NONE_P709:
        case DXGI_CORE_CS_RGB_STUDIO_G22_NONE_P709:
        case DXGI_CORE_CS_RGB_STUDIO_G22_NONE_P2020:
        case DXGI_CORE_CS_RGB_FULL_G2084_NONE_P2020:
        case DXGI_CORE_CS_RGB_STUDIO_G2084_NONE_P2020:
        case DXGI_CORE_CS_RGB_FULL_G22_NONE_P2020:
        case DXGI_CORE_CS_RGB_STUDIO_G24_NONE_P709:
        case DXGI_CORE_CS_RGB_STUDIO_G24_NONE_P2020:
            return 1;
        default:
            return 0;
    }
}
