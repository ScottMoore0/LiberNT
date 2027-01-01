/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Open-standards NPT/EPT W^X kernel code-integrity page guard
 */

#include <string.h>
#include "wx_guard.h"

void LntVmmWxGuardInit(LNTVMM_WX_GUARD *Guard)
{
    if (!Guard)
        return;
    memset(Guard, 0, sizeof(*Guard));
    Guard->Enabled = 1U;
}

static int GpaInLockedRegion(const LNTVMM_WX_GUARD *Guard, uint64_t Gpa)
{
    uint32_t i;
    for (i = 0; i < LNTVMM_WX_MAX_REGIONS; ++i)
    {
        if (Guard->Regions[i].Active && Guard->Regions[i].Locked)
        {
            uint64_t Start = Guard->Regions[i].BaseGpa;
            uint64_t End = Start + Guard->Regions[i].Length;
            if (Gpa >= Start && Gpa < End)
                return 1;
        }
    }
    return 0;
}

int LntVmmWxLockCodeRegion(LNTVMM_WX_GUARD *Guard, LNTVMM_SLAT_CTX *Slat,
                           uint64_t BaseGpa, uint64_t BaseHpa, uint64_t Length)
{
    uint32_t i;
    uint64_t Off;

    if (!Guard || !Slat || Length == 0ULL || (BaseGpa & 0xFFFULL) != 0 || (Length & 0xFFFULL) != 0)
        return 0;
    if (BaseGpa + Length < BaseGpa)
        return 0;

    for (i = 0; i < LNTVMM_WX_MAX_REGIONS; ++i)
    {
        if (!Guard->Regions[i].Active)
            break;
    }
    if (i == LNTVMM_WX_MAX_REGIONS)
        return 0;

    /* Map every page of the locked kernel code region strictly Read+Execute (NO Write!) */
    for (Off = 0; Off < Length; Off += LNTVMM_PAGE_SIZE)
    {
        if (!LntVmmSlatMapPage(Slat, BaseGpa + Off, BaseHpa + Off, LNTVMM_GPA_READ | LNTVMM_GPA_EXECUTE))
            return 0;
    }

    Guard->Regions[i].Active = 1U;
    Guard->Regions[i].Locked = 1U;
    Guard->Regions[i].BaseGpa = BaseGpa;
    Guard->Regions[i].Length = Length;
    return 1;
}

int LntVmmWxValidateMapRequest(LNTVMM_WX_GUARD *Guard, uint64_t Gpa, uint32_t AccessFlags)
{
    if (!Guard || !Guard->Enabled)
        return 1;

    /* Strict W^X: reject any simultaneous Write + Execute mapping */
    if ((AccessFlags & LNTVMM_GPA_WRITE) && (AccessFlags & LNTVMM_GPA_EXECUTE))
    {
        Guard->ViolationCount++;
        return 0;
    }
    /* Locked kernel .text regions cannot be remapped writable */
    if ((AccessFlags & LNTVMM_GPA_WRITE) && GpaInLockedRegion(Guard, Gpa))
    {
        Guard->ViolationCount++;
        return 0;
    }
    return 1;
}

int LntVmmWxCheckPageAccess(LNTVMM_WX_GUARD *Guard, uint64_t Gpa, uint32_t AccessFlags)
{
    if (!Guard || !Guard->Enabled)
        return 1;
    if ((AccessFlags & LNTVMM_GPA_WRITE) && GpaInLockedRegion(Guard, Gpa))
    {
        Guard->ViolationCount++;
        return 0;
    }
    return 1;
}
