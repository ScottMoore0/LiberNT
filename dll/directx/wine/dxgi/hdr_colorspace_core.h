/*
 * PROJECT:     LiberNT DXGI
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     DXGI 1.6 HDR metadata and swapchain color space validation core
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_DXGI_HDR_COLORSPACE_CORE_H
#define LIBERNT_DXGI_HDR_COLORSPACE_CORE_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DXGI_CORE_HDR_METADATA_TYPE_NONE        0U
#define DXGI_CORE_HDR_METADATA_TYPE_HDR10       1U
#define DXGI_CORE_HDR_METADATA_TYPE_HDR10PLUS   2U

#define DXGI_CORE_HDR10_METADATA_SIZE           28U
#define DXGI_CORE_HDR10PLUS_METADATA_SIZE       72U

#define DXGI_CORE_FORMAT_R16G16B16A16_FLOAT     10U
#define DXGI_CORE_FORMAT_R10G10B10A2_UNORM      24U
#define DXGI_CORE_FORMAT_R8G8B8A8_UNORM         28U
#define DXGI_CORE_FORMAT_B8G8R8A8_UNORM         87U

#define DXGI_CORE_SWAP_EFFECT_DISCARD           0U
#define DXGI_CORE_SWAP_EFFECT_SEQUENTIAL        1U
#define DXGI_CORE_SWAP_EFFECT_FLIP_SEQUENTIAL   3U
#define DXGI_CORE_SWAP_EFFECT_FLIP_DISCARD      4U

#define DXGI_CORE_CS_RGB_FULL_G22_NONE_P709     0U
#define DXGI_CORE_CS_RGB_FULL_G10_NONE_P709     1U
#define DXGI_CORE_CS_RGB_STUDIO_G22_NONE_P709   2U
#define DXGI_CORE_CS_RGB_STUDIO_G22_NONE_P2020  3U
#define DXGI_CORE_CS_RGB_FULL_G2084_NONE_P2020  12U
#define DXGI_CORE_CS_RGB_STUDIO_G2084_NONE_P2020 14U
#define DXGI_CORE_CS_RGB_FULL_G22_NONE_P2020    17U
#define DXGI_CORE_CS_RGB_STUDIO_G24_NONE_P709   20U
#define DXGI_CORE_CS_RGB_STUDIO_G24_NONE_P2020  21U

/* Returns 1 if HDR metadata arguments conform to Windows 11 DXGI 1.6 rules, 0 otherwise. */
int dxgi_validate_hdr_metadata_core(uint32_t type, uint32_t size, const void *metadata);

/* Returns 1 if the color space is supported for presentation on the swapchain, 0 otherwise. */
int dxgi_swapchain_color_space_supported_core(uint32_t format,
                                              uint32_t swap_effect,
                                              int composition,
                                              uint32_t color_space);

#ifdef __cplusplus
}
#endif

#endif /* LIBERNT_DXGI_HDR_COLORSPACE_CORE_H */
