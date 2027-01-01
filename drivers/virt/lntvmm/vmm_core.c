/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Arch-neutral partition, GPA EPT/NPT region table, vCPU, and virtual LAPIC core
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <string.h>
#include <libernt/drivers/lntvmm.h>

void LntVmmApicInit(LNTVMM_LAPIC *Apic, uint32_t ApicId)
{
    memset(Apic, 0, sizeof(*Apic));
    Apic->ApicId = ApicId;
    Apic->Svr = 0x000001FFU; /* APIC software enabled, spurious vector 0xFF */
}

int LntVmmApicQueueInterrupt(LNTVMM_LAPIC *Apic, uint32_t Vector)
{
    if (!Apic || Vector < 16U || Vector > 255U)
        return 0;
    Apic->Irr[Vector >> 5] |= (1U << (Vector & 31U));
    return 1;
}

static int HighestBitSet(const uint32_t Bitmap[8])
{
    int Word, Bit;
    for (Word = 7; Word >= 0; --Word)
    {
        if (Bitmap[Word] != 0)
        {
            for (Bit = 31; Bit >= 0; --Bit)
            {
                if (Bitmap[Word] & (1U << Bit))
                    return (Word << 5) | Bit;
            }
        }
    }
    return -1;
}

int LntVmmApicDeliverNext(LNTVMM_LAPIC *Apic, uint32_t *VectorOut)
{
    int Pending, InService;
    uint32_t Ppr;

    if (!Apic || !VectorOut || !(Apic->Svr & 0x100U))
        return 0;
    Pending = HighestBitSet(Apic->Irr);
    if (Pending < 16)
        return 0;
    InService = HighestBitSet(Apic->Isr);
    Ppr = (Apic->Tpr & 0xF0U);
    if (InService >= 0 && ((uint32_t)InService & 0xF0U) > Ppr)
        Ppr = ((uint32_t)InService & 0xF0U);
    if (((uint32_t)Pending & 0xF0U) <= Ppr)
        return 0;

    Apic->Irr[Pending >> 5] &= ~(1U << (Pending & 31));
    Apic->Isr[Pending >> 5] |= (1U << (Pending & 31));
    *VectorOut = (uint32_t)Pending;
    return 1;
}

void LntVmmApicEoi(LNTVMM_LAPIC *Apic)
{
    int InService;
    if (!Apic)
        return;
    InService = HighestBitSet(Apic->Isr);
    if (InService >= 0)
        Apic->Isr[InService >> 5] &= ~(1U << (InService & 31));
}

void LntVmmPartitionInit(LNTVMM_PARTITION *Part, uint32_t PartitionId)
{
    memset(Part, 0, sizeof(*Part));
    Part->Active = 1;
    Part->PartitionId = PartitionId;
    Part->ProcessorCount = 1;
}

int LntVmmMapGpaRange(LNTVMM_PARTITION *Part, uint64_t Gpa, uint64_t Hva, uint64_t Size, uint32_t Flags)
{
    uint32_t i;
    int FreeSlot = -1;

    if (!Part || !Part->Active || Size == 0)
        return 0;
    if ((Gpa & (LNTVMM_PAGE_SIZE - 1)) != 0 || (Hva & (LNTVMM_PAGE_SIZE - 1)) != 0 ||
        (Size & (LNTVMM_PAGE_SIZE - 1)) != 0)
        return 0;
    if (Gpa > UINT64_MAX - Size || Hva > UINT64_MAX - Size)
        return 0;

    for (i = 0; i < LNTVMM_MAX_GPA_REGIONS; ++i)
    {
        if (Part->Regions[i].InUse)
        {
            uint64_t a0 = Part->Regions[i].GuestPhysicalAddress;
            uint64_t a1 = a0 + Part->Regions[i].SizeInBytes;
            if (Gpa < a1 && (Gpa + Size) > a0)
                return 0; /* Overlapping GPA mapping rejected */
        }
        else if (FreeSlot < 0)
        {
            FreeSlot = (int)i;
        }
    }
    if (FreeSlot < 0)
        return 0;

    Part->Regions[FreeSlot].GuestPhysicalAddress = Gpa;
    Part->Regions[FreeSlot].HostVirtualAddress = Hva;
    Part->Regions[FreeSlot].SizeInBytes = Size;
    Part->Regions[FreeSlot].Flags = Flags;
    Part->Regions[FreeSlot].InUse = 1;
    return 1;
}

int LntVmmUnmapGpaRange(LNTVMM_PARTITION *Part, uint64_t Gpa, uint64_t Size)
{
    uint32_t i;
    if (!Part || !Part->Active || Size == 0)
        return 0;
    for (i = 0; i < LNTVMM_MAX_GPA_REGIONS; ++i)
    {
        if (Part->Regions[i].InUse &&
            Part->Regions[i].GuestPhysicalAddress == Gpa &&
            Part->Regions[i].SizeInBytes == Size)
        {
            memset(&Part->Regions[i], 0, sizeof(Part->Regions[i]));
            return 1;
        }
    }
    return 0;
}

int LntVmmTranslateGpa(const LNTVMM_PARTITION *Part, uint64_t Gpa, uint32_t RequiredFlags, uint64_t *HvaOut)
{
    uint32_t i;
    if (!Part || !Part->Active || !HvaOut)
        return 0;
    for (i = 0; i < LNTVMM_MAX_GPA_REGIONS; ++i)
    {
        const LNTVMM_GPA_REGION *r = &Part->Regions[i];
        if (!r->InUse)
            continue;
        if (Gpa >= r->GuestPhysicalAddress && (Gpa - r->GuestPhysicalAddress) < r->SizeInBytes)
        {
            if ((r->Flags & RequiredFlags) != RequiredFlags)
                return 0;
            *HvaOut = r->HostVirtualAddress + (Gpa - r->GuestPhysicalAddress);
            return 1;
        }
    }
    return 0;
}

int LntVmmCreateVcpu(LNTVMM_PARTITION *Part, uint32_t VpIndex)
{
    LNTVMM_VCPU *Vcpu;
    if (!Part || !Part->Active || !Part->SetupDone || VpIndex >= Part->ProcessorCount || VpIndex >= LNTVMM_MAX_VCPUS)
        return 0;
    Vcpu = &Part->Vcpus[VpIndex];
    if (Vcpu->Active)
        return 0;
    memset(Vcpu, 0, sizeof(*Vcpu));
    Vcpu->Active = 1;
    Vcpu->VpIndex = VpIndex;
    /* Architectural x86 reset state */
    Vcpu->Regs.Rip = 0x0000FFF0ULL;
    Vcpu->Regs.Rflags = 0x00000002ULL;
    Vcpu->Regs.Cr0 = 0x60000010ULL;
    Vcpu->Regs.CsSelector = 0xF000;
    Vcpu->Regs.CsBase = 0xFFFF0000ULL;
    Vcpu->Regs.CsLimit = 0xFFFF;
    Vcpu->Regs.DsLimit = Vcpu->Regs.EsLimit = Vcpu->Regs.SsLimit = 0xFFFF;
    LntVmmApicInit(&Vcpu->Apic, VpIndex);
    return 1;
}

int LntVmmDeleteVcpu(LNTVMM_PARTITION *Part, uint32_t VpIndex)
{
    if (!Part || !Part->Active || VpIndex >= LNTVMM_MAX_VCPUS || !Part->Vcpus[VpIndex].Active)
        return 0;
    memset(&Part->Vcpus[VpIndex], 0, sizeof(Part->Vcpus[VpIndex]));
    return 1;
}
