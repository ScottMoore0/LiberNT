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

#if defined(__LIBERNT__) || defined(LIBERNT_HOST_TEST)

const char *MfCodecGetFfmpegDecoderName(uint32_t CodecId)
{
    switch (CodecId)
    {
        case MF_CODEC_H264: return "h264";
        case MF_CODEC_HEVC: return "hevc";
        case MF_CODEC_AV1:  return "av1";
        case MF_CODEC_VP9:  return "vp9";
        case MF_CODEC_AAC:  return "aac";
        case MF_CODEC_OPUS: return "opus";
        default:            return NULL;
    }
}

static int MfCheckedMulU64ToU32(uint64_t A, uint64_t B, uint32_t *Out)
{
    if (A != 0ULL && B > 0xFFFFFFFFULL / A)
        return 0;
    *Out = (uint32_t)(A * B);
    return 1;
}

int MfCalculateUncompressedImageSize(uint32_t FourCC,
                                     uint32_t Width,
                                     uint32_t Height,
                                     uint8_t Bpp,
                                     uint8_t Alignment,
                                     uint32_t *SizeOut)
{
    uint64_t AlignedWidth;
    uint64_t Stride64;
    uint64_t Bytes64;
    uint32_t Result = 0U;

    if (!SizeOut)
        return MF_IMG_INVALID_ARG;
    *SizeOut = 0U;

    if (Width == 0U || Height == 0U)
        return MF_IMG_INVALID_ARG;

    switch (FourCC)
    {
        case MF_FOURCC('I','M','C','2'):
        case MF_FOURCC('I','M','C','4'):
        case MF_FOURCC('N','V','1','2'):
        case MF_FOURCC('Y','V','1','2'):
        case MF_FOURCC('I','4','2','0'):
        case MF_FOURCC('I','Y','U','V'):
        case MF_FOURCC('4','2','0','O'):
        case MF_FOURCC('Y','4','1','P'):
            AlignedWidth = ((uint64_t)Width + 1ULL) & ~1ULL;
            /* Half of AlignedWidth is exact because AlignedWidth is even. */
            if (!MfCheckedMulU64ToU32(AlignedWidth / 2ULL, 3ULL, &Result) ||
                !MfCheckedMulU64ToU32((uint64_t)Result, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;

        case MF_FOURCC('P','0','1','0'):
        case MF_FOURCC('P','0','1','6'):
            AlignedWidth = ((uint64_t)Width + 1ULL) & ~1ULL;
            if (!MfCheckedMulU64ToU32(AlignedWidth, 3ULL, &Result) ||
                !MfCheckedMulU64ToU32((uint64_t)Result, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;

        case MF_FOURCC('I','4','2','2'):
        case MF_FOURCC('P','2','0','8'):
            AlignedWidth = ((uint64_t)Width + 1ULL) & ~1ULL;
            if (!MfCheckedMulU64ToU32(AlignedWidth, 2ULL, &Result) ||
                !MfCheckedMulU64ToU32((uint64_t)Result, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;

        case MF_FOURCC('P','2','1','0'):
        case MF_FOURCC('P','2','1','6'):
        case MF_FOURCC('Y','2','1','0'):
        case MF_FOURCC('Y','2','1','6'):
            AlignedWidth = ((uint64_t)Width + 1ULL) & ~1ULL;
            if (!MfCheckedMulU64ToU32(AlignedWidth, 4ULL, &Result) ||
                !MfCheckedMulU64ToU32((uint64_t)Result, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;

        case MF_FOURCC('I','4','4','4'):
            if (!MfCheckedMulU64ToU32((uint64_t)Width, 3ULL, &Result) ||
                !MfCheckedMulU64ToU32((uint64_t)Result, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;

        case MF_FOURCC('N','V','1','1'):
            AlignedWidth = ((uint64_t)Width + 3ULL) & ~3ULL;
            if (!MfCheckedMulU64ToU32(AlignedWidth / 2ULL, 3ULL, &Result) ||
                !MfCheckedMulU64ToU32((uint64_t)Result, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;

        case MF_FOURCC('Y','U','Y','2'):
        case MF_FOURCC('U','Y','V','Y'):
        case MF_FOURCC('Y','V','Y','U'):
            AlignedWidth = ((uint64_t)Width + 1ULL) & ~1ULL;
            if (!MfCheckedMulU64ToU32(AlignedWidth, 2ULL, &Result) ||
                !MfCheckedMulU64ToU32((uint64_t)Result, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;

        case 50U: /* D3DFMT_L8 */
        case 81U: /* D3DFMT_L16 */
        case 80U: /* D3DFMT_D16 */
            if (Bpp < 8U)
                return MF_IMG_INVALID_ARG;
            if (!MfCheckedMulU64ToU32((uint64_t)Width, (uint64_t)(Bpp / 8U), &Result) ||
                !MfCheckedMulU64ToU32((uint64_t)Result, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;

        default:
            if (Bpp == 0U)
                return MF_IMG_INVALID_ARG;
            if (Bpp < 8U)
            {
                Bytes64 = ((uint64_t)Width * (uint64_t)Bpp + 31ULL) >> 3;
                Stride64 = Bytes64 & ~3ULL;
            }
            else
            {
                Bytes64 = (uint64_t)Width * (uint64_t)(Bpp / 8U) + (uint64_t)Alignment;
                Stride64 = Bytes64 & ~(uint64_t)Alignment;
            }
            if (Stride64 > 0xFFFFFFFFULL ||
                !MfCheckedMulU64ToU32(Stride64, (uint64_t)Height, &Result))
                return MF_IMG_OVERFLOW;
            *SizeOut = Result;
            return MF_IMG_OK;
    }
}


#if defined(__LIBERNT__) || defined(LIBERNT_HOST_TEST)
int MfValidateBufferWrapperRange(uint32_t InnerLength,
                                 uint32_t Offset,
                                 uint32_t Length)
{
    if (Offset > InnerLength)
        return 0;
    if (Length > InnerLength - Offset)
        return 0;
    return 1;
}
#endif

#endif /* defined(__LIBERNT__) || defined(LIBERNT_HOST_TEST) */
