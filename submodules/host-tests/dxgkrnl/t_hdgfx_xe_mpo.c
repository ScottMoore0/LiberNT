/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Intel Gen12/Xe/Xe2 MPO plane validation and VBlank/VRR interval tests
 */

#include <hostcheck.h>
#include "../../drivers/directx/hdgfx/core/hdgfx_xe_mpo.c"

int main(void)
{
    HDGFX_MPO_PLANE Planes[2] = {
        { 1U, 1920U, 1080U, 0, 0, 1920, 1080 },
        { 1U, 640U, 360U, 100, 100, 740, 460 }
    };
    HDGFX_MPO_PLANE BadScale[1] = { { 1U, 3840U, 2160U, 0, 0, 640, 360 } };

    HOST_CHECK(HdgfxIsXeDeviceId(0x56A0U) == 1);
    HOST_CHECK(HdgfxIsXeDeviceId(0xE20BU) == 1);
    HOST_CHECK(HdgfxIsXeDeviceId(0x1234U) == 0);

    HOST_CHECK(HdgfxXeValidateMpoPlanes(1920U, 1080U, Planes, 2U) == 1);
    HOST_CHECK(HdgfxXeValidateMpoPlanes(1920U, 1080U, BadScale, 1U) == 0);

    /* 60 Hz => 16,666,666 ns; 120 Hz => 8,333,333 ns */
    HOST_CHECK(HdgfxXeComputeVblankIntervalNs(60000U, 1000U) == 16666666ULL);
    HOST_CHECK(HdgfxXeComputeVblankIntervalNs(120000U, 1000U) == 8333333ULL);
    HOST_CHECK(HdgfxXeComputeVblankIntervalNs(0U, 1U) == 0ULL);

    HOST_CHECK_DONE();
}
