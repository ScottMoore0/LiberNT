/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WSLg Wayland/X11 vsock shared-memory window surface and input bridge
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#ifndef _LNTVM_WSLG_BRIDGE_H_
#define _LNTVM_WSLG_BRIDGE_H_

#include <stdint.h>
#include <stddef.h>

#define WSLG_MAX_SURFACES           16U
#define WSLG_MAX_WIDTH              7680U
#define WSLG_MAX_HEIGHT             4320U
#define WSLG_MAX_TITLE_LEN          128U
#define WSLG_INPUT_RING_SIZE        64U

#define WSLG_FMT_XRGB8888           1U
#define WSLG_FMT_ARGB8888           2U

#define WSLG_INPUT_KEY              1U
#define WSLG_INPUT_POINTER_MOTION   2U
#define WSLG_INPUT_POINTER_BUTTON   3U
#define WSLG_INPUT_POINTER_SCROLL   4U

typedef struct _WSLG_DAMAGE_RECT
{
    uint32_t X;
    uint32_t Y;
    uint32_t Width;
    uint32_t Height;
} WSLG_DAMAGE_RECT;

typedef struct _WSLG_SURFACE
{
    uint32_t Active;
    uint32_t SurfaceId;
    uint32_t Width;
    uint32_t Height;
    uint32_t Stride;
    uint32_t Format;
    uint32_t DpiScalePercent;
    uint32_t CommitSerial;
    uint64_t ShmOffset;
    uint64_t ShmSize;
    WSLG_DAMAGE_RECT LastDamage;
    char     Title[WSLG_MAX_TITLE_LEN];
} WSLG_SURFACE;

typedef struct _WSLG_INPUT_EVENT
{
    uint32_t Type;
    uint32_t SurfaceId;
    int32_t  ParamA; /* Keycode or X */
    int32_t  ParamB; /* Pressed or Y / Delta */
    uint32_t TimestampMs;
} WSLG_INPUT_EVENT;

typedef struct _WSLG_BRIDGE
{
    uint32_t NextSurfaceId;
    uint32_t SurfaceCount;
    uint32_t InputHead;
    uint32_t InputTail;
    uint32_t InputCount;
    uint32_t InputDropped;
    uint64_t TotalCommits;
    WSLG_SURFACE Surfaces[WSLG_MAX_SURFACES];
    WSLG_INPUT_EVENT InputRing[WSLG_INPUT_RING_SIZE];
} WSLG_BRIDGE;

void LntVmWslgInit(WSLG_BRIDGE *Bridge);

int LntVmWslgCreateSurface(WSLG_BRIDGE *Bridge,
                           uint32_t Width,
                           uint32_t Height,
                           uint32_t Format,
                           const char *Title,
                           uint32_t *SurfaceIdOut);

int LntVmWslgAttachShm(WSLG_BRIDGE *Bridge,
                       uint32_t SurfaceId,
                       uint64_t ShmOffset,
                       uint64_t ShmSize,
                       uint32_t Stride);

int LntVmWslgCommitDamage(WSLG_BRIDGE *Bridge,
                          uint32_t SurfaceId,
                          const WSLG_DAMAGE_RECT *Damage);

int LntVmWslgDestroySurface(WSLG_BRIDGE *Bridge, uint32_t SurfaceId);

int LntVmWslgPushInput(WSLG_BRIDGE *Bridge, const WSLG_INPUT_EVENT *Event);
int LntVmWslgPopInput(WSLG_BRIDGE *Bridge, WSLG_INPUT_EVENT *EventOut);

#endif /* _LNTVM_WSLG_BRIDGE_H_ */
