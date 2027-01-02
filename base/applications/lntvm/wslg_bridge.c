/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WSLg Wayland/X11 vsock shared-memory window surface and input bridge
 * COPYRIGHT:   Copyright 2026 Scott Moore <scottjmoore@email.com>
 */

#include <string.h>
#include "wslg_bridge.h"

static WSLG_SURFACE *FindSurface(WSLG_BRIDGE *Bridge, uint32_t SurfaceId)
{
    uint32_t i;
    if (!Bridge || SurfaceId == 0U)
        return NULL;
    for (i = 0; i < WSLG_MAX_SURFACES; ++i)
    {
        if (Bridge->Surfaces[i].Active && Bridge->Surfaces[i].SurfaceId == SurfaceId)
            return &Bridge->Surfaces[i];
    }
    return NULL;
}

void LntVmWslgInit(WSLG_BRIDGE *Bridge)
{
    if (!Bridge)
        return;
    memset(Bridge, 0, sizeof(*Bridge));
    Bridge->NextSurfaceId = 1U;
}

int LntVmWslgCreateSurface(WSLG_BRIDGE *Bridge,
                           uint32_t Width,
                           uint32_t Height,
                           uint32_t Format,
                           const char *Title,
                           uint32_t *SurfaceIdOut)
{
    uint32_t i;
    int FreeIdx = -1;

    if (SurfaceIdOut)
        *SurfaceIdOut = 0U;
    if (!Bridge || Width == 0U || Height == 0U || Width > WSLG_MAX_WIDTH || Height > WSLG_MAX_HEIGHT)
        return 0;
    if (Format != WSLG_FMT_XRGB8888 && Format != WSLG_FMT_ARGB8888)
        return 0;

    for (i = 0; i < WSLG_MAX_SURFACES; ++i)
    {
        if (!Bridge->Surfaces[i].Active)
        {
            FreeIdx = (int)i;
            break;
        }
    }
    if (FreeIdx < 0)
        return 0;

    memset(&Bridge->Surfaces[FreeIdx], 0, sizeof(Bridge->Surfaces[FreeIdx]));
    Bridge->Surfaces[FreeIdx].Active = 1U;
    Bridge->Surfaces[FreeIdx].SurfaceId = Bridge->NextSurfaceId++;
    Bridge->Surfaces[FreeIdx].Width = Width;
    Bridge->Surfaces[FreeIdx].Height = Height;
    Bridge->Surfaces[FreeIdx].Format = Format;
    Bridge->Surfaces[FreeIdx].DpiScalePercent = 100U;
    if (Title)
    {
        size_t Len = strlen(Title);
        if (Len >= WSLG_MAX_TITLE_LEN)
            Len = WSLG_MAX_TITLE_LEN - 1U;
        memcpy(Bridge->Surfaces[FreeIdx].Title, Title, Len);
    }
    Bridge->SurfaceCount++;
    if (SurfaceIdOut)
        *SurfaceIdOut = Bridge->Surfaces[FreeIdx].SurfaceId;
    return 1;
}

int LntVmWslgAttachShm(WSLG_BRIDGE *Bridge,
                       uint32_t SurfaceId,
                       uint64_t ShmOffset,
                       uint64_t ShmSize,
                       uint32_t Stride)
{
    WSLG_SURFACE *Surf;
    uint64_t MinStride;
    uint64_t RequiredBytes;

    Surf = FindSurface(Bridge, SurfaceId);
    if (!Surf)
        return 0;

    /* 4 bytes per pixel for XRGB8888 / ARGB8888; guard against overflow and under-sized SHM */
    MinStride = (uint64_t)Surf->Width * 4ULL;
    if ((uint64_t)Stride < MinStride || (Stride & 3U) != 0U)
        return 0;

    RequiredBytes = (uint64_t)Stride * (uint64_t)Surf->Height;
    if (ShmSize < RequiredBytes || ShmOffset + ShmSize < ShmOffset)
        return 0;

    Surf->ShmOffset = ShmOffset;
    Surf->ShmSize = ShmSize;
    Surf->Stride = Stride;
    return 1;
}

int LntVmWslgCommitDamage(WSLG_BRIDGE *Bridge,
                          uint32_t SurfaceId,
                          const WSLG_DAMAGE_RECT *Damage)
{
    WSLG_SURFACE *Surf;

    Surf = FindSurface(Bridge, SurfaceId);
    if (!Surf || !Damage || Surf->ShmSize == 0ULL || Surf->Stride == 0U)
        return 0;
    if (Damage->Width == 0U || Damage->Height == 0U)
        return 0;
    if ((uint64_t)Damage->X + (uint64_t)Damage->Width > (uint64_t)Surf->Width ||
        (uint64_t)Damage->Y + (uint64_t)Damage->Height > (uint64_t)Surf->Height)
    {
        return 0;
    }

    Surf->LastDamage = *Damage;
    Surf->CommitSerial++;
    Bridge->TotalCommits++;
    return 1;
}

int LntVmWslgDestroySurface(WSLG_BRIDGE *Bridge, uint32_t SurfaceId)
{
    WSLG_SURFACE *Surf = FindSurface(Bridge, SurfaceId);
    if (!Surf)
        return 0;
    memset(Surf, 0, sizeof(*Surf));
    if (Bridge->SurfaceCount > 0U)
        Bridge->SurfaceCount--;
    return 1;
}

int LntVmWslgPushInput(WSLG_BRIDGE *Bridge, const WSLG_INPUT_EVENT *Event)
{
    if (!Bridge || !Event)
        return 0;
    if (Event->Type < WSLG_INPUT_KEY || Event->Type > WSLG_INPUT_POINTER_SCROLL)
        return 0;
    if (FindSurface(Bridge, Event->SurfaceId) == NULL)
        return 0;
    if (Bridge->InputCount >= WSLG_INPUT_RING_SIZE)
    {
        Bridge->InputDropped++;
        return 0;
    }

    Bridge->InputRing[Bridge->InputTail] = *Event;
    Bridge->InputTail = (Bridge->InputTail + 1U) % WSLG_INPUT_RING_SIZE;
    Bridge->InputCount++;
    return 1;
}

int LntVmWslgPopInput(WSLG_BRIDGE *Bridge, WSLG_INPUT_EVENT *EventOut)
{
    if (!Bridge || !EventOut || Bridge->InputCount == 0U)
        return 0;
    *EventOut = Bridge->InputRing[Bridge->InputHead];
    Bridge->InputHead = (Bridge->InputHead + 1U) % WSLG_INPUT_RING_SIZE;
    Bridge->InputCount--;
    return 1;
}
