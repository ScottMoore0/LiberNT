/*
 * PROJECT:     LiberNT Media Foundation decoders
 * LICENSE:     GPL-3.0-only (https://spdx.org/licenses/GPL-3.0-only)
 * PURPOSE:     Portable FFmpeg video/audio codec classification helpers
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include "codec_map.h"

uint32_t msmpeg2vdec_classify_video_fourcc(uint32_t fourcc)
{
    if (fourcc == MSMPEG2VDEC_FOURCC('H','2','6','4') ||
        fourcc == MSMPEG2VDEC_FOURCC('A','V','C','1'))
        return MSMPEG2VDEC_VIDEO_H264;
    if (fourcc == MSMPEG2VDEC_FOURCC('H','E','V','C') ||
        fourcc == MSMPEG2VDEC_FOURCC('H','E','V','S') ||
        fourcc == MSMPEG2VDEC_FOURCC('H','V','C','1'))
        return MSMPEG2VDEC_VIDEO_HEVC;
    if (fourcc == MSMPEG2VDEC_FOURCC('A','V','0','1'))
        return MSMPEG2VDEC_VIDEO_AV1;
    if (fourcc == MSMPEG2VDEC_FOURCC('V','P','9','0'))
        return MSMPEG2VDEC_VIDEO_VP9;
    return MSMPEG2VDEC_VIDEO_NONE;
}

int msmpeg2vdec_is_video_output_fourcc(uint32_t fourcc)
{
    return (fourcc == MSMPEG2VDEC_FOURCC('N','V','1','2') ||
            fourcc == MSMPEG2VDEC_FOURCC('Y','V','1','2') ||
            fourcc == MSMPEG2VDEC_FOURCC('I','Y','U','V') ||
            fourcc == MSMPEG2VDEC_FOURCC('I','4','2','0') ||
            fourcc == MSMPEG2VDEC_FOURCC('Y','U','Y','2')) ? 1 : 0;
}

uint32_t msmpeg2vdec_classify_audio_tag(uint32_t format_tag)
{
    if (format_tag == MSMPEG2VDEC_WFTAG_HEAAC ||
        format_tag == MSMPEG2VDEC_WFTAG_RAW_AAC1 ||
        format_tag == MSMPEG2VDEC_WFTAG_ADTS_AAC)
        return MSMPEG2VDEC_AUDIO_AAC;
    if (format_tag == MSMPEG2VDEC_WFTAG_OPUS)
        return MSMPEG2VDEC_AUDIO_OPUS;
    return MSMPEG2VDEC_AUDIO_NONE;
}

int msmpeg2vdec_is_elementary_stream_fourcc(uint32_t fourcc)
{
    return (fourcc == MSMPEG2VDEC_FOURCC('H','E','V','S')) ? 1 : 0;
}
