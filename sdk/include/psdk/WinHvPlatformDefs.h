/*
 * PROJECT:     LiberNT Platform SDK
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Windows Hypervisor Platform (WHPX) type definitions
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#ifndef _WINHVPLATFORMDEFS_H_
#define _WINHVPLATFORMDEFS_H_

#include <stdint.h>

typedef void *WHV_PARTITION_HANDLE;
typedef uint64_t WHV_GUEST_PHYSICAL_ADDRESS;
typedef uint64_t WHV_GUEST_VIRTUAL_ADDRESS;

typedef enum _WHV_CAPABILITY_CODE
{
    WHvCapabilityCodeHypervisorPresent = 0x00000000,
    WHvCapabilityCodeFeatures          = 0x00000001,
    WHvCapabilityCodeExtendedVmExits   = 0x00000002,
    WHvCapabilityCodeProcessorVendor   = 0x00001000
} WHV_CAPABILITY_CODE;

typedef enum _WHV_PARTITION_PROPERTY_CODE
{
    WHvPartitionPropertyCodeExtendedVmExits  = 0x00000001,
    WHvPartitionPropertyCodeProcessorCount   = 0x00001FFF
} WHV_PARTITION_PROPERTY_CODE;

typedef enum _WHV_MAP_GPA_RANGE_FLAGS
{
    WHvMapGpaRangeFlagNone    = 0x00000000,
    WHvMapGpaRangeFlagRead    = 0x00000001,
    WHvMapGpaRangeFlagWrite   = 0x00000002,
    WHvMapGpaRangeFlagExecute = 0x00000004
} WHV_MAP_GPA_RANGE_FLAGS;

typedef enum _WHV_REGISTER_NAME
{
    WHvX64RegisterRax    = 0x00000000,
    WHvX64RegisterRcx    = 0x00000001,
    WHvX64RegisterRdx    = 0x00000002,
    WHvX64RegisterRbx    = 0x00000003,
    WHvX64RegisterRsp    = 0x00000004,
    WHvX64RegisterRbp    = 0x00000005,
    WHvX64RegisterRsi    = 0x00000006,
    WHvX64RegisterRdi    = 0x00000007,
    WHvX64RegisterRip    = 0x00000010,
    WHvX64RegisterRflags = 0x00000011,
    WHvX64RegisterCr0    = 0x0000001C,
    WHvX64RegisterCr3    = 0x0000001E,
    WHvX64RegisterCr4    = 0x0000001F,
    WHvX64RegisterEfer   = 0x00002001
} WHV_REGISTER_NAME;

typedef union _WHV_REGISTER_VALUE
{
    uint64_t Reg64;
    uint32_t Reg32;
    uint16_t Reg16;
    uint8_t Reg8;
    uint64_t Reg128[2];
} WHV_REGISTER_VALUE;

typedef enum _WHV_RUN_VP_EXIT_REASON
{
    WHvRunVpExitReasonNone               = 0x00000000,
    WHvRunVpExitReasonMemoryAccess       = 0x00000001,
    WHvRunVpExitReasonX64IoPortAccess    = 0x00000002,
    WHvRunVpExitReasonUnrecoverableException = 0x00000004,
    WHvRunVpExitReasonX64MsrAccess       = 0x00000005,
    WHvRunVpExitReasonX64Cpuid           = 0x00000006,
    WHvRunVpExitReasonException          = 0x00000007,
    WHvRunVpExitReasonX64Halt            = 0x00000008,
    WHvRunVpExitReasonCanceled           = 0x00002001
} WHV_RUN_VP_EXIT_REASON;

typedef struct _WHV_VP_EXIT_CONTEXT
{
    uint8_t InstructionLength;
    uint8_t Cr8;
    uint16_t Reserved;
    uint32_t Reserved2;
    uint64_t Rip;
    uint64_t Rflags;
} WHV_VP_EXIT_CONTEXT;

typedef struct _WHV_RUN_VP_EXIT_CONTEXT
{
    WHV_RUN_VP_EXIT_REASON ExitReason;
    uint32_t Reserved;
    WHV_VP_EXIT_CONTEXT VpContext;
    uint64_t Payload[8];
} WHV_RUN_VP_EXIT_CONTEXT;

typedef struct _WHV_INTERRUPT_CONTROL
{
    uint64_t Type;
    uint32_t Destination;
    uint32_t Vector;
} WHV_INTERRUPT_CONTROL;

#endif /* _WINHVPLATFORMDEFS_H_ */
