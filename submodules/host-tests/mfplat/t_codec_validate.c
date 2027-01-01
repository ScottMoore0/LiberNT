/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     LGPL-2.1-or-later (https://spdx.org/licenses/LGPL-2.1-or-later)
 * PURPOSE:     mfplat H.264/HEVC/AV1/VP9/AAC/Opus codec & sample validation tests
 */

#include <hostcheck.h>
#include "codec_validate.c"

int main(void)
{
    MF_VIDEO_LAYOUT Lay;
    MF_AUDIO_DESC Aud;

    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('H','2','6','4')) == MF_CODEC_H264);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('H','E','V','C')) == MF_CODEC_HEVC);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('A','V','0','1')) == MF_CODEC_AV1);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('V','P','9','0')) == MF_CODEC_VP9);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('M','P','4','A')) == MF_CODEC_AAC);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('O','P','U','S')) == MF_CODEC_OPUS);
    HOST_CHECK(MfCodecClassifyFourCC(MF_FOURCC('X','Y','Z','Z')) == MF_CODEC_UNKNOWN);

    /* 1080p NV12 = 1920*1080*3/2 = 3110400 bytes */
    HOST_CHECK(MfValidateVideoSampleLayout(1920, 1080, MF_PIXFMT_NV12, &Lay) == 1);
    HOST_CHECK(Lay.StrideBytes == 1920U && Lay.FrameBytes == 3110400ULL);
    /* Odd NV12 dimensions or >8K rejected */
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

    HOST_CHECK_DONE();
}
