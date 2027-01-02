/*
 * PROJECT:     LiberNT Media Foundation decoders
 * LICENSE:     GPL-3.0-only (https://spdx.org/licenses/GPL-3.0-only)
 * PURPOSE:     Portable FFmpeg video/audio codec classification helpers
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef LIBERNT_MSMPEG2VDEC_CODEC_MAP_H
#define LIBERNT_MSMPEG2VDEC_CODEC_MAP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MSMPEG2VDEC_FOURCC(a, b, c, d) \
    ((uint32_t)(uint8_t)(a) | ((uint32_t)(uint8_t)(b) << 8) | \
     ((uint32_t)(uint8_t)(c) << 16) | ((uint32_t)(uint8_t)(d) << 24))

#define MSMPEG2VDEC_VIDEO_NONE  0U
#define MSMPEG2VDEC_VIDEO_H264  1U
#define MSMPEG2VDEC_VIDEO_HEVC  2U
#define MSMPEG2VDEC_VIDEO_AV1   3U
#define MSMPEG2VDEC_VIDEO_VP9   4U

#define MSMPEG2VDEC_AUDIO_NONE  0U
#define MSMPEG2VDEC_AUDIO_AAC   1U
#define MSMPEG2VDEC_AUDIO_OPUS  2U

#define MSMPEG2VDEC_WFTAG_RAW_AAC1  0x00FFU
#define MSMPEG2VDEC_WFTAG_ADTS_AAC  0x1600U
#define MSMPEG2VDEC_WFTAG_HEAAC     0x1610U
#define MSMPEG2VDEC_WFTAG_OPUS      0x704FU

uint32_t msmpeg2vdec_classify_video_fourcc(uint32_t fourcc);
int msmpeg2vdec_is_video_output_fourcc(uint32_t fourcc);
uint32_t msmpeg2vdec_classify_audio_tag(uint32_t format_tag);
int msmpeg2vdec_is_elementary_stream_fourcc(uint32_t fourcc);

#ifdef __cplusplus
}
#endif

#endif
