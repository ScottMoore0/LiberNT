/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     mfplat H.264/HEVC/AV1/VP9/AAC/Opus codec, FFmpeg mapping & image-size overflow tests
 */

#define LIBERNT_HOST_TEST 1
#include <hostcheck.h>
#include <string.h>
#include "dll/win32/mfplat/codec_validate.c"

int main(void)
{
    MF_VIDEO_LAYOUT Lay;
    MF_AUDIO_DESC Aud;
    uint32_t Size = 0xDEADBEEFU;

    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('H','2','6','4')) == MF_CODEC_H264);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('H','E','V','C')) == MF_CODEC_HEVC);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('A','V','0','1')) == MF_CODEC_AV1);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('V','P','9','0')) == MF_CODEC_VP9);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('M','P','4','A')) == MF_CODEC_AAC);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('O','P','U','S')) == MF_CODEC_OPUS);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('X','Y','Z','Z')) == MF_CODEC_UNKNOWN);

    /* FFmpeg feed decoder name negotiation */
    HOST_CHECK(strcmp(MfCodecGetFfmpegDecoderName(MF_CODEC_H264), "h264") == 0);
    HOST_CHECK(strcmp(MfCodecGetFfmpegDecoderName(MF_CODEC_HEVC), "hevc") == 0);
    HOST_CHECK(strcmp(MfCodecGetFfmpegDecoderName(MF_CODEC_AV1), "av1") == 0);
    HOST_CHECK(strcmp(MfCodecGetFfmpegDecoderName(MF_CODEC_VP9), "vp9") == 0);
    HOST_CHECK(strcmp(MfCodecGetFfmpegDecoderName(MF_CODEC_AAC), "aac") == 0);
    HOST_CHECK(strcmp(MfCodecGetFfmpegDecoderName(MF_CODEC_OPUS), "opus") == 0);
    HOST_CHECK(MfCodecGetFfmpegDecoderName(MF_CODEC_UNKNOWN) == NULL);

    /* 1080p NV12 = 1920*1080*3/2 = 3110400 bytes */
    HOST_CHECK(MfValidateVideoSampleLayout(1920, 1080, MF_PIXFMT_NV12, &Lay) == 1);
    HOST_CHECK(Lay.StrideBytes == 1920U && Lay.FrameBytes == 3110400ULL);
    HOST_CHECK(MfValidateVideoSampleLayout(1921, 1080, MF_PIXFMT_NV12, &Lay) == 0);
    HOST_CHECK(MfValidateVideoSampleLayout(16384, 8192, MF_PIXFMT_ARGB32, &Lay) == 0);

    /* Opus 48kHz stereo valid; 44.1kHz invalid per RFC 6716 */
    Aud.CodecId = MF_CODEC_OPUS; Aud.Channels = 2; Aud.SampleRateHz = 48000; Aud.BitsPerSample = 0;
    HOST_CHECK(MfValidateAudioSampleDesc(&Aud, 320) == 1);
    Aud.SampleRateHz = 44100;
    HOST_CHECK(MfValidateAudioSampleDesc(&Aud, 320) == 0);

    /* AAC 48kHz 5.1 valid */
    Aud.CodecId = MF_CODEC_AAC; Aud.Channels = 6; Aud.SampleRateHz = 48000;
    HOST_CHECK(MfValidateAudioSampleDesc(&Aud, 1024) == 1);

    /* Hardware decode eligibility */
    HOST_CHECK(MfCodecIsHwDecodeEligible(MF_CODEC_H264, 3840, 2160, 8) == 1);
    HOST_CHECK(MfCodecIsHwDecodeEligible(MF_CODEC_H264, 7680, 4320, 10) == 0);
    HOST_CHECK(MfCodecIsHwDecodeEligible(MF_CODEC_AV1, 7680, 4320, 10) == 1);

    /* Win11 24H2 MFCalculateImageSize parity: zero dims, odd dims, 32-bit & 64-bit overflows */
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('N','V','1','2'), 1920, 1080, 12, 0, NULL) == MF_IMG_INVALID_ARG);

    Size = 0xDEADBEEFU;
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('N','V','1','2'), 0, 1080, 12, 0, &Size) == MF_IMG_INVALID_ARG);
    HOST_CHECK(Size == 0U);

    Size = 0xDEADBEEFU;
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('N','V','1','2'), 1920, 0, 12, 0, &Size) == MF_IMG_INVALID_ARG);
    HOST_CHECK(Size == 0U);

    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('N','V','1','2'), 1920, 1080, 12, 0, &Size) == MF_IMG_OK && Size == 3110400U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('N','V','1','2'), 1921, 1080, 12, 0, &Size) == MF_IMG_OK && Size == 3113640U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('N','V','1','2'), 1920, 1081, 12, 0, &Size) == MF_IMG_OK && Size == 3113280U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('N','V','1','2'), 1, 1, 12, 0, &Size) == MF_IMG_OK && Size == 3U);

    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('P','0','1','0'), 1920, 1080, 24, 0, &Size) == MF_IMG_OK && Size == 6220800U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('P','0','1','0'), 1921, 1080, 24, 0, &Size) == MF_IMG_OK && Size == 6227280U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('Y','U','Y','2'), 1920, 1080, 16, 3, &Size) == MF_IMG_OK && Size == 4147200U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('Y','2','1','0'), 1920, 1080, 32, 0, &Size) == MF_IMG_OK && Size == 8294400U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('Y','4','1','0'), 1920, 1080, 32, 0, &Size) == MF_IMG_OK && Size == 8294400U);

    /* 32-bit stride wraparound (YUY2 0xFFFFFFFF x 2) and 64-bit multiply wraparound (P010 0x55555556 x 0xFFFFFFFF) */
    Size = 0xDEADBEEFU;
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('Y','U','Y','2'), 0xFFFFFFFFU, 2U, 16, 3, &Size) == MF_IMG_OVERFLOW);
    HOST_CHECK(Size == 0U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('N','V','1','2'), 0xFFFFFFFFU, 0xFFFFFFFFU, 12, 0, &Size) == MF_IMG_OVERFLOW);
    HOST_CHECK(Size == 0U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('P','0','1','0'), 0x55555556U, 0xFFFFFFFFU, 24, 0, &Size) == MF_IMG_OVERFLOW);
    HOST_CHECK(Size == 0U);
    HOST_CHECK(MfCalculateUncompressedImageSize(MF_FOURCC('A','Y','U','V'), 0x7FFFFFFFU, 2U, 32, 3, &Size) == MF_IMG_OVERFLOW);
    HOST_CHECK(Size == 0U);

    HOST_CHECK(MfValidateBufferWrapperRange(16U, 0U, 0U) == 1);
    HOST_CHECK(MfValidateBufferWrapperRange(16U, 0U, 16U) == 1);
    HOST_CHECK(MfValidateBufferWrapperRange(16U, 4U, 12U) == 1);
    HOST_CHECK(MfValidateBufferWrapperRange(16U, 16U, 0U) == 1);
    HOST_CHECK(MfValidateBufferWrapperRange(16U, 17U, 0U) == 0);
    HOST_CHECK(MfValidateBufferWrapperRange(16U, 4U, 13U) == 0);
    HOST_CHECK(MfValidateBufferWrapperRange(16U, 0xFFFFFFF0U, 0x20U) == 0);
    HOST_CHECK(MfValidateBufferWrapperRange(16U, 0xFFFFFFFFU, 1U) == 0);

    return HOST_CHECK_DONE();
}
