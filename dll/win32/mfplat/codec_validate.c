/*
 * PROJECT:     LiberNT Media Foundation Platform (mfplat.dll)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     H.264/HEVC/AV1/VP9/AAC/Opus media type attribute & sample validation helpers
 */

#include <string.h>
#include "codec_validate.h"

uint32_t MfCodecClassifyFourCC(uint32_t FourCC)
{
    if (FourCC == MF_FOURCC('H','2','6','4') || FourCC == MF_FOURCC('A','V','C','1'))
        return MF_CODEC_H264;
    if (FourCC == MF_FOURCC('H','E','V','C') || FourCC == MF_FOURCC('H','V','C','1'))
        return MF_CODEC_HEVC;
    if (FourCC == MF_FOURCC('A','V','0','1'))
        return MF_CODEC_AV1;
    if (FourCC == MF_FOURCC('V','P','9','0'))
        return MF_CODEC_VP9;
    if (FourCC == MF_FOURCC('M','P','4','A') || FourCC == MF_FOURCC('A','A','C',' '))
        return MF_CODEC_AAC;
    if (FourCC == MF_FOURCC('O','P','U','S'))
        return MF_CODEC_OPUS;
    return MF_CODEC_UNKNOWN;
}

int MfValidateVideoSampleLayout(uint32_t Width, uint32_t Height, uint32_t PixelFormat,
                                MF_VIDEO_LAYOUT *Out)
{
    uint64_t Stride = 0;
    uint64_t Bytes = 0;

    if (!Out || Width == 0U || Height == 0U ||
        Width > MF_MAX_VIDEO_WIDTH || Height > MF_MAX_VIDEO_HEIGHT)
        return 0;

    switch (PixelFormat)
    {
        case MF_PIXFMT_NV12:
            if ((Width & 1U) != 0U || (Height & 1U) != 0U)
                return 0;
            Stride = (uint64_t)Width;
            Bytes = (Stride * (uint64_t)Height * 3ULL) / 2ULL;
            break;
        case MF_PIXFMT_P010:
            if ((Width & 1U) != 0U || (Height & 1U) != 0U)
                return 0;
            Stride = (uint64_t)Width * 2ULL;
            Bytes = (Stride * (uint64_t)Height * 3ULL) / 2ULL;
            break;
        case MF_PIXFMT_YUY2:
            if ((Width & 1U) != 0U)
                return 0;
            Stride = (uint64_t)Width * 2ULL;
            Bytes = Stride * (uint64_t)Height;
            break;
        case MF_PIXFMT_ARGB32:
            Stride = (uint64_t)Width * 4ULL;
            Bytes = Stride * (uint64_t)Height;
            break;
        default:
            return 0;
    }

    if (Stride > 0xFFFFFFFFULL || Bytes == 0ULL || Bytes > 0xFFFFFFFFULL)
        return 0;

    Out->Width = Width;
    Out->Height = Height;
    Out->PixelFormat = PixelFormat;
    Out->StrideBytes = (uint32_t)Stride;
    Out->FrameBytes = Bytes;
    return 1;
}

int MfValidateAudioSampleDesc(const MF_AUDIO_DESC *Desc, uint32_t PacketBytes)
{
    if (!Desc || PacketBytes == 0U || PacketBytes > (16U * 1024U * 1024U))
        return 0;
    if (Desc->Channels == 0U || Desc->Channels > 8U)
        return 0;
    if (Desc->SampleRateHz < 8000U || Desc->SampleRateHz > 384000U)
        return 0;

    if (Desc->CodecId == MF_CODEC_OPUS)
    {
        /* RFC 6716 Opus supports 8/12/16/24/48 kHz */
        if (Desc->SampleRateHz != 8000U && Desc->SampleRateHz != 12000U &&
            Desc->SampleRateHz != 16000U && Desc->SampleRateHz != 24000U &&
            Desc->SampleRateHz != 48000U)
            return 0;
        return 1;
    }
    if (Desc->CodecId == MF_CODEC_AAC)
    {
        if (Desc->SampleRateHz > 96000U)
            return 0;
        return 1;
    }
    if (Desc->CodecId == MF_CODEC_UNKNOWN)
    {
        /* Raw PCM check */
        if (Desc->BitsPerSample != 8U && Desc->BitsPerSample != 16U &&
            Desc->BitsPerSample != 24U && Desc->BitsPerSample != 32U)
            return 0;
        {
            uint32_t FrameAlign = Desc->Channels * (Desc->BitsPerSample / 8U);
            if (FrameAlign == 0U || (PacketBytes % FrameAlign) != 0U)
                return 0;
        }
        return 1;
    }
    return 0;
}

int MfCodecIsHwDecodeEligible(uint32_t CodecId, uint32_t Width, uint32_t Height, uint32_t BitDepth)
{
    if (Width < 16U || Height < 16U || Width > MF_MAX_VIDEO_WIDTH || Height > MF_MAX_VIDEO_HEIGHT)
        return 0;
    if (CodecId == MF_CODEC_H264)
        return (BitDepth == 8U && Width <= 4096U && Height <= 2160U) ? 1 : 0;
    if (CodecId == MF_CODEC_HEVC || CodecId == MF_CODEC_AV1 || CodecId == MF_CODEC_VP9)
        return (BitDepth == 8U || BitDepth == 10U) ? 1 : 0;
    return 0;
}
