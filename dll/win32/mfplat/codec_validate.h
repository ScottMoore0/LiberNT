/*
 * PROJECT:     LiberNT Media Foundation Platform (mfplat.dll)
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     H.264/HEVC/AV1/VP9/AAC/Opus media type attribute & sample validation helpers
 */

#ifndef LIBERNT_MFPLAT_CODEC_VALIDATE_H
#define LIBERNT_MFPLAT_CODEC_VALIDATE_H

#include <stdint.h>
#include <stddef.h>

#define MF_FOURCC(a, b, c, d)     ((uint32_t)(uint8_t)(a) | ((uint32_t)(uint8_t)(b) << 8) |      ((uint32_t)(uint8_t)(c) << 16) | ((uint32_t)(uint8_t)(d) << 24))

#define MF_CODEC_UNKNOWN    0U
#define MF_CODEC_H264       1U
#define MF_CODEC_HEVC       2U
#define MF_CODEC_AV1        3U
#define MF_CODEC_VP9        4U
#define MF_CODEC_AAC        5U
#define MF_CODEC_OPUS       6U

#define MF_PIXFMT_NV12      1U
#define MF_PIXFMT_P010      2U
#define MF_PIXFMT_YUY2      3U
#define MF_PIXFMT_ARGB32    4U

#define MF_MAX_VIDEO_WIDTH  7680U
#define MF_MAX_VIDEO_HEIGHT 4320U

typedef struct _MF_VIDEO_LAYOUT
{
    uint32_t Width;
    uint32_t Height;
    uint32_t PixelFormat;
    uint32_t StrideBytes;
    uint64_t FrameBytes;
} MF_VIDEO_LAYOUT;

typedef struct _MF_AUDIO_DESC
{
    uint32_t CodecId;
    uint32_t Channels;
    uint32_t SampleRateHz;
    uint32_t BitsPerSample;
} MF_AUDIO_DESC;

uint32_t MfCodecClassifyFourCC(uint32_t FourCC);
int MfValidateVideoSampleLayout(uint32_t Width, uint32_t Height, uint32_t PixelFormat,
                                MF_VIDEO_LAYOUT *Out);
int MfValidateAudioSampleDesc(const MF_AUDIO_DESC *Desc, uint32_t PacketBytes);
int MfCodecIsHwDecodeEligible(uint32_t CodecId, uint32_t Width, uint32_t Height, uint32_t BitDepth);

#endif /* LIBERNT_MFPLAT_CODEC_VALIDATE_H */
