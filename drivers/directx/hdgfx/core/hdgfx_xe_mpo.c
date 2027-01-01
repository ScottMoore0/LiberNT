/*
 * PROJECT:     LiberNT Intel HD/Xe Graphics WDDM 3.2 Driver
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Gen12/Xe/Xe2 Multi-Plane Overlay (MPO) validation and VBlank/VRR frame-interval core
 */

#include "hdgfx_xe_mpo.h"

int HdgfxIsXeDeviceId(uint16_t DeviceId)
{
    switch (DeviceId)
    {
        case 0x46A6U: /* Alder Lake-P */
        case 0xA7A0U: /* Raptor Lake-P */
        case 0x7D55U: /* Meteor Lake Xe-LPG */
        case 0x56A0U: /* Arc A770 Alchemist */
        case 0x56A1U: /* Arc A750 Alchemist */
        case 0xE20BU: /* Arc B580 Battlemage */
            return 1;
        default:
            return 0;
    }
}

int HdgfxXeValidateMpoPlanes(uint32_t PipeWidth, uint32_t PipeHeight,
                             const HDGFX_MPO_PLANE *Planes, uint32_t PlaneCount)
{
    uint32_t i;

    if (!Planes || PipeWidth == 0U || PipeHeight == 0U || PlaneCount == 0U || PlaneCount > HDGFX_XE_MAX_PLANES)
        return 0;

    for (i = 0; i < PlaneCount; ++i)
    {
        uint32_t DstW, DstH;
        if (!Planes[i].Enabled)
            continue;
        if (Planes[i].SrcWidth == 0U || Planes[i].SrcHeight == 0U)
            return 0;
        if (Planes[i].DstLeft < 0 || Planes[i].DstTop < 0 ||
            Planes[i].DstRight <= Planes[i].DstLeft || Planes[i].DstBottom <= Planes[i].DstTop)
            return 0;
        if ((uint32_t)Planes[i].DstRight > PipeWidth || (uint32_t)Planes[i].DstBottom > PipeHeight)
            return 0;
        DstW = (uint32_t)(Planes[i].DstRight - Planes[i].DstLeft);
        DstH = (uint32_t)(Planes[i].DstBottom - Planes[i].DstTop);
        /* Intel Xe plane scaler hardware limit: max 3x downscale */
        if (Planes[i].SrcWidth > DstW * 3U || Planes[i].SrcHeight > DstH * 3U)
            return 0;
    }
    return 1;
}

uint64_t HdgfxXeComputeVblankIntervalNs(uint32_t RefreshNumerator, uint32_t RefreshDenominator)
{
    if (RefreshNumerator == 0U || RefreshDenominator == 0U)
        return 0ULL;
    return ((uint64_t)RefreshDenominator * 1000000000ULL) / (uint64_t)RefreshNumerator;
}
