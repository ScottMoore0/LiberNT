/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-3.0-only (https://spdx.org/licenses/GPL-3.0-only)
 * PURPOSE:     FFmpeg MFT codec classification tests for H.264, HEVC, AV1, VP9, AAC, Opus
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <hostcheck.h>
#include "dll/win32/msmpeg2vdec/codec_map.c"

int main(void)
{
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(MSMPEG2VDEC_FOURCC('H','2','6','4')) == MSMPEG2VDEC_VIDEO_H264);
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(MSMPEG2VDEC_FOURCC('A','V','C','1')) == MSMPEG2VDEC_VIDEO_H264);
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(MSMPEG2VDEC_FOURCC('H','E','V','C')) == MSMPEG2VDEC_VIDEO_HEVC);
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(MSMPEG2VDEC_FOURCC('H','E','V','S')) == MSMPEG2VDEC_VIDEO_HEVC);
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(MSMPEG2VDEC_FOURCC('H','V','C','1')) == MSMPEG2VDEC_VIDEO_HEVC);
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(MSMPEG2VDEC_FOURCC('A','V','0','1')) == MSMPEG2VDEC_VIDEO_AV1);
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(MSMPEG2VDEC_FOURCC('V','P','9','0')) == MSMPEG2VDEC_VIDEO_VP9);
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(MSMPEG2VDEC_FOURCC('X','V','I','D')) == MSMPEG2VDEC_VIDEO_NONE);
    HOST_CHECK(msmpeg2vdec_classify_video_fourcc(0U) == MSMPEG2VDEC_VIDEO_NONE);

    HOST_CHECK(msmpeg2vdec_is_video_output_fourcc(MSMPEG2VDEC_FOURCC('N','V','1','2')) == 1);
    HOST_CHECK(msmpeg2vdec_is_video_output_fourcc(MSMPEG2VDEC_FOURCC('Y','V','1','2')) == 1);
    HOST_CHECK(msmpeg2vdec_is_video_output_fourcc(MSMPEG2VDEC_FOURCC('I','Y','U','V')) == 1);
    HOST_CHECK(msmpeg2vdec_is_video_output_fourcc(MSMPEG2VDEC_FOURCC('I','4','2','0')) == 1);
    HOST_CHECK(msmpeg2vdec_is_video_output_fourcc(MSMPEG2VDEC_FOURCC('Y','U','Y','2')) == 1);
    HOST_CHECK(msmpeg2vdec_is_video_output_fourcc(MSMPEG2VDEC_FOURCC('R','G','B',' ')) == 0);

    HOST_CHECK(msmpeg2vdec_classify_audio_tag(MSMPEG2VDEC_WFTAG_HEAAC) == MSMPEG2VDEC_AUDIO_AAC);
    HOST_CHECK(msmpeg2vdec_classify_audio_tag(MSMPEG2VDEC_WFTAG_RAW_AAC1) == MSMPEG2VDEC_AUDIO_AAC);
    HOST_CHECK(msmpeg2vdec_classify_audio_tag(MSMPEG2VDEC_WFTAG_ADTS_AAC) == MSMPEG2VDEC_AUDIO_AAC);
    HOST_CHECK(msmpeg2vdec_classify_audio_tag(MSMPEG2VDEC_WFTAG_OPUS) == MSMPEG2VDEC_AUDIO_OPUS);
    HOST_CHECK(msmpeg2vdec_classify_audio_tag(0x0001U) == MSMPEG2VDEC_AUDIO_NONE);
    HOST_CHECK(msmpeg2vdec_classify_audio_tag(0U) == MSMPEG2VDEC_AUDIO_NONE);

    HOST_CHECK(msmpeg2vdec_is_elementary_stream_fourcc(MSMPEG2VDEC_FOURCC('H','E','V','S')) == 1);
    HOST_CHECK(msmpeg2vdec_is_elementary_stream_fourcc(MSMPEG2VDEC_FOURCC('H','E','V','C')) == 0);

    return HOST_CHECK_DONE();
}
