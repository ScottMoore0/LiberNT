/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     Tests MFCalculateImageSize zero-dimension and arithmetic-overflow behavior
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <apitest.h>
#include <mfapi.h>
#include <winerror.h>

START_TEST(ImageSize)
{
    UINT32 Size;
    HRESULT Hr;
    const HRESULT HrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);

    /* Zero width or height must zero *size and return E_INVALIDARG */
    Size = 0xDEADBEEF;
    Hr = MFCalculateImageSize(&MFVideoFormat_NV12, 0, 1080, &Size);
    ok_hex(Hr, E_INVALIDARG);
    ok_int(Size, 0);

    Size = 0xDEADBEEF;
    Hr = MFCalculateImageSize(&MFVideoFormat_NV12, 1920, 0, &Size);
    ok_hex(Hr, E_INVALIDARG);
    ok_int(Size, 0);

    /* Valid 1080p and odd dimensions matching Windows 11 24H2 */
    Hr = MFCalculateImageSize(&MFVideoFormat_NV12, 1920, 1080, &Size);
    ok_hex(Hr, S_OK);
    ok_int(Size, 3110400);

    Hr = MFCalculateImageSize(&MFVideoFormat_NV12, 1921, 1080, &Size);
    ok_hex(Hr, S_OK);
    ok_int(Size, 3113640);

    Hr = MFCalculateImageSize(&MFVideoFormat_NV12, 1920, 1081, &Size);
    ok_hex(Hr, S_OK);
    ok_int(Size, 3113280);

    Hr = MFCalculateImageSize(&MFVideoFormat_P010, 1920, 1080, &Size);
    ok_hex(Hr, S_OK);
    ok_int(Size, 6220800);

    Hr = MFCalculateImageSize(&MFVideoFormat_YUY2, 1920, 1080, &Size);
    ok_hex(Hr, S_OK);
    ok_int(Size, 4147200);

    /* Overflow must return INTSAFE_E_ARITHMETIC_OVERFLOW (0x80070216) */
    Size = 0xDEADBEEF;
    Hr = MFCalculateImageSize(&MFVideoFormat_NV12, 0x7FFFFFFF, 2, &Size);
    ok_hex(Hr, HrOverflow);
    ok_int(Size, 0);

    Size = 0xDEADBEEF;
    Hr = MFCalculateImageSize(&MFVideoFormat_YUY2, 0xFFFFFFFF, 2, &Size);
    ok_hex(Hr, HrOverflow);
    ok_int(Size, 0);

    Size = 0xDEADBEEF;
    Hr = MFCalculateImageSize(&MFVideoFormat_P010, 0xFFFFFFFF, 0xFFFFFFFF, &Size);
    ok_hex(Hr, HrOverflow);
    ok_int(Size, 0);
}
