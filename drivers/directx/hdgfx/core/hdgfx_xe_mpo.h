/*
 * PROJECT:     LiberNT Intel HD/Xe Graphics WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Gen12/Xe/Xe2 Multi-Plane Overlay (MPO) validation and VBlank/VRR frame-interval core
 */

#ifndef LIBERNT_HDGFX_XE_MPO_H
#define LIBERNT_HDGFX_XE_MPO_H

#include <stdint.h>
#include <stddef.h>

#define HDGFX_XE_MAX_PLANES     4U

typedef struct _HDGFX_MPO_PLANE
{
    uint32_t Enabled;
    uint32_t SrcWidth;
    uint32_t SrcHeight;
    int32_t  DstLeft;
    int32_t  DstTop;
    int32_t  DstRight;
    int32_t  DstBottom;
} HDGFX_MPO_PLANE;

int HdgfxIsXeDeviceId(uint16_t DeviceId);
int HdgfxXeValidateMpoPlanes(uint32_t PipeWidth, uint32_t PipeHeight,
                             const HDGFX_MPO_PLANE *Planes, uint32_t PlaneCount);
uint64_t HdgfxXeComputeVblankIntervalNs(uint32_t RefreshNumerator, uint32_t RefreshDenominator);

#endif /* LIBERNT_HDGFX_XE_MPO_H */
