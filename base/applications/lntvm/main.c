/*
 * PROJECT:     LiberNT Open WSL2 Micro-VMM (lntvm.exe)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     WHPX-backed lightweight Linux micro-VMM launcher with live SVM VMRUN, COM1 UART, and 9P /mnt/c
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <WinHvPlatform.h>
#include "linux_boot.h"
#include "p9_runner.h"

static uint8_t *ReadWholeFile(const wchar_t *Path, size_t *SizeOut)
{
    HANDLE h = CreateFileW(Path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    LARGE_INTEGER Sz;
    uint8_t *Buf;
    DWORD Got = 0;

    if (h == INVALID_HANDLE_VALUE)
        return NULL;
    if (!GetFileSizeEx(h, &Sz) || Sz.QuadPart <= 0 || Sz.QuadPart > (64LL * 1024LL * 1024LL))
    {
        CloseHandle(h);
        return NULL;
    }
    Buf = (uint8_t *)VirtualAlloc(NULL, (SIZE_T)Sz.QuadPart, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!Buf)
    {
        CloseHandle(h);
        return NULL;
    }
    if (!ReadFile(h, Buf, (DWORD)Sz.QuadPart, &Got, NULL) || Got != (DWORD)Sz.QuadPart)
    {
        VirtualFree(Buf, 0, MEM_RELEASE);
        CloseHandle(h);
        return NULL;
    }
    CloseHandle(h);
    *SizeOut = (size_t)Got;
    return Buf;
}

static void SetupIdentity64PageTables(uint8_t *GuestRam)
{
    uint64_t *Pml4 = (uint64_t *)(GuestRam + 0x2000);
    uint64_t *Pdpt = (uint64_t *)(GuestRam + 0x3000);
    uint64_t *Pd   = (uint64_t *)(GuestRam + 0x4000);
    uint32_t i;

    memset(Pml4, 0, 4096);
    memset(Pdpt, 0, 4096);
    memset(Pd, 0, 4096);
    Pml4[0] = 0x3000ULL | 0x03ULL;
    Pdpt[0] = 0x4000ULL | 0x03ULL;
    for (i = 0; i < 32U; ++i)
        Pd[i] = ((uint64_t)i << 21) | 0x83ULL;
}

static int RunHardwareSvmPayload(WHV_PARTITION_HANDLE Part, uint64_t EntryRip, uint64_t Cr3,
                                 uint64_t Rsi, int MaxExits, LNTVM_VM_LOOP *Loop)
{
    WHV_REGISTER_NAME Names[8] = {
        WHvX64RegisterRip, WHvX64RegisterRsp, WHvX64RegisterRsi, WHvX64RegisterRflags,
        WHvX64RegisterCr0, WHvX64RegisterCr3, WHvX64RegisterCr4, WHvX64RegisterEfer
    };
    WHV_REGISTER_VALUE Vals[8];
    WHV_RUN_VP_EXIT_CONTEXT Exit;
    HRESULT Hr;
    int Step, Halted = 0;

    memset(Vals, 0, sizeof(Vals));
    Vals[0].Reg64 = EntryRip;
    Vals[1].Reg64 = 0x90000ULL;
    Vals[2].Reg64 = Rsi;
    Vals[3].Reg64 = 0x2ULL;
    Vals[4].Reg64 = 0x80050033ULL; /* PE | MP | ET | NE | WP | PG */
    Vals[5].Reg64 = Cr3;
    Vals[6].Reg64 = 0x00000020ULL; /* PAE */
    Vals[7].Reg64 = 0x00000D01ULL; /* SCE | LME | LMA | NXE */

    Hr = WHvSetVirtualProcessorRegisters(Part, 0, Names, 8, Vals);
    if (FAILED(Hr))
    {
        fwprintf(stderr, L"lntvm: WHvSetVirtualProcessorRegisters failed (hr=0x%08lx)\n", (unsigned long)Hr);
        return 0;
    }

    for (Step = 0; Step < MaxExits; ++Step)
    {
        memset(&Exit, 0, sizeof(Exit));
        Hr = WHvRunVirtualProcessor(Part, 0, &Exit, sizeof(Exit));
        if (FAILED(Hr))
        {
            fwprintf(stderr, L"lntvm: WHvRunVirtualProcessor failed at step %d (hr=0x%08lx)\n", Step, (unsigned long)Hr);
            return 0;
        }
        if (Exit.ExitReason == WHvRunVpExitReasonX64IoPortAccess)
        {
            uint16_t Port = (uint16_t)(Exit.Payload[0] & 0xFFFFU);
            uint8_t IsWrite = (uint8_t)(Exit.Payload[1] & 1U);
            uint8_t Val = (uint8_t)(Exit.Payload[2] & 0xFFU);
            LntVmLoopHandlePio(Loop, Port, IsWrite, &Val);
        }
        else if (Exit.ExitReason == WHvRunVpExitReasonX64Halt)
        {
            Halted = 1;
            break;
        }
        else if (Exit.ExitReason == WHvRunVpExitReasonX64Cpuid)
        {
            continue;
        }
        else
        {
            wprintf(L"lntvm: VMEXIT step=%d reason=%u rip=0x%I64x p0=0x%I64x p1=0x%I64x\n",
                    Step, (unsigned)Exit.ExitReason, (unsigned long long)Exit.VpContext.Rip,
                    (unsigned long long)Exit.Payload[0], (unsigned long long)Exit.Payload[1]);
            break;
        }
    }

    wprintf(L"lntvm: hardware VMRUN completed (steps=%d, halted=%d, uart_ops=%u)\n",
            Step + 1, Halted, Loop->UartOps);
    return Halted;
}

static int RunP9RoundTrip(LNTVM_VM_LOOP *Loop)
{
    static const uint8_t DemoContent[] = "LIBERNT_9P_MNT_C_OK";
    uint8_t Req[128], Resp[256];
    size_t RLen;

    LntVmP9AddFile(&Loop->P9, "hello.txt", DemoContent, (uint32_t)(sizeof(DemoContent) - 1U));

    memset(Req, 0, sizeof(Req));
    Req[0] = 21; Req[4] = P9L_TVERSION; Req[5] = 1;
    Req[7] = 0; Req[8] = 0x20;
    Req[11] = 8; memcpy(Req + 13, "9P2000.L", 8);
    RLen = LntVmLoopHandle9p(Loop, Req, 21, Resp, sizeof(Resp));
    if (RLen < 7 || Resp[4] != P9L_RVERSION) return 0;

    memset(Req, 0, sizeof(Req));
    Req[0] = 19; Req[4] = P9L_TATTACH; Req[5] = 2;
    Req[7] = 1;
    Req[11] = 0xFF; Req[12] = 0xFF; Req[13] = 0xFF; Req[14] = 0xFF;
    RLen = LntVmLoopHandle9p(Loop, Req, 19, Resp, sizeof(Resp));
    if (RLen < 7 || Resp[4] != P9L_RATTACH) return 0;

    memset(Req, 0, sizeof(Req));
    Req[0] = 28; Req[4] = P9L_TWALK; Req[5] = 3;
    Req[7] = 1; Req[11] = 2; Req[15] = 1;
    Req[17] = 9; memcpy(Req + 19, "hello.txt", 9);
    RLen = LntVmLoopHandle9p(Loop, Req, 28, Resp, sizeof(Resp));
    if (RLen < 7 || Resp[4] != P9L_RWALK) return 0;

    memset(Req, 0, sizeof(Req));
    Req[0] = 15; Req[4] = P9L_TLOPEN; Req[5] = 4; Req[7] = 2;
    RLen = LntVmLoopHandle9p(Loop, Req, 15, Resp, sizeof(Resp));
    if (RLen < 7 || Resp[4] != P9L_RLOPEN) return 0;

    memset(Req, 0, sizeof(Req));
    Req[0] = 23; Req[4] = P9L_TREAD; Req[5] = 5; Req[7] = 2; Req[19] = 64;
    RLen = LntVmLoopHandle9p(Loop, Req, 23, Resp, sizeof(Resp));
    if (RLen < 11 + 19 || Resp[4] != P9L_RREAD) return 0;

    Resp[11 + 19] = '\0';
    printf("lntvm: 9P2000.L /mnt/c/hello.txt => %s (p9_ops=%u)\n", (char *)(Resp + 11), Loop->P9Ops);
    return strcmp((char *)(Resp + 11), "LIBERNT_9P_MNT_C_OK") == 0;
}

int wmain(int argc, wchar_t **argv)
{
    BOOL Present = FALSE;
    UINT32 Written = 0;
    uint32_t ProcCount = 1;
    HRESULT Hr;
    const wchar_t *KernelPath = NULL;
    const wchar_t *InitrdPath = NULL;
    int SvmTest = 0, i;
    WHV_PARTITION_HANDLE Part = NULL;
    uint8_t *GuestRam = NULL;
    size_t RamSize;
    LNTVM_VM_LOOP Loop;

    for (i = 1; i < argc; ++i)
    {
        if (_wcsicmp(argv[i], L"--svm-test") == 0)
            SvmTest = 1;
        else if (_wcsicmp(argv[i], L"--kernel") == 0 && i + 1 < argc)
            KernelPath = argv[++i];
        else if (_wcsicmp(argv[i], L"--initrd") == 0 && i + 1 < argc)
            InitrdPath = argv[++i];
    }

    Hr = WHvGetCapability(WHvCapabilityCodeHypervisorPresent, &Present, sizeof(Present), &Written);
    if (FAILED(Hr) || !Present)
    {
        fwprintf(stderr, L"lntvm: hardware virtualization (lntvmm.sys / VT-x or AMD-V) is not active (hr=0x%08lx).\n",
                 (unsigned long)Hr);
        return 1;
    }
    wprintf(L"lntvm: WinHvPlatform hardware hypervisor active (lntvmm.sys).\n");

    if (!SvmTest && !KernelPath)
        return 0;

    Hr = WHvCreatePartition(&Part);
    if (FAILED(Hr)) { fwprintf(stderr, L"lntvm: WHvCreatePartition failed (0x%08lx)\n", (unsigned long)Hr); return 2; }
    WHvSetPartitionProperty(Part, WHvPartitionPropertyCodeProcessorCount, &ProcCount, sizeof(ProcCount));
    Hr = WHvSetupPartition(Part);
    if (FAILED(Hr)) { fwprintf(stderr, L"lntvm: WHvSetupPartition failed (0x%08lx)\n", (unsigned long)Hr); WHvDeletePartition(Part); return 3; }

    RamSize = KernelPath ? (24U * 1024U * 1024U) : (2U * 1024U * 1024U);
    GuestRam = (uint8_t *)VirtualAlloc(NULL, RamSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!GuestRam) { WHvDeletePartition(Part); return 4; }
    SetupIdentity64PageTables(GuestRam);

    Hr = WHvMapGpaRange(Part, GuestRam, 0ULL, RamSize,
                        WHvMapGpaRangeFlagRead | WHvMapGpaRangeFlagWrite | WHvMapGpaRangeFlagExecute);
    if (FAILED(Hr)) { fwprintf(stderr, L"lntvm: WHvMapGpaRange failed (0x%08lx)\n", (unsigned long)Hr); return 5; }

    Hr = WHvCreateVirtualProcessor(Part, 0, 0);
    if (FAILED(Hr)) { fwprintf(stderr, L"lntvm: WHvCreateVirtualProcessor failed (0x%08lx)\n", (unsigned long)Hr); return 6; }

    LntVmLoopInit(&Loop, "drvfs", NULL, 0);

    if (SvmTest)
    {
        static const char Msg[] = "LIBERNT_NESTED_SVM_VMRUN_OK\n";
        uint8_t *Code = GuestRam + 0x10000;
        size_t p = 0;
        Code[p++] = 0x66; Code[p++] = 0xBA; Code[p++] = 0xF8; Code[p++] = 0x03; /* mov dx, 0x3f8 */
        Code[p++] = 0x48; Code[p++] = 0x8D; Code[p++] = 0x35;                   /* lea rsi, [rip + 8] */
        Code[p++] = 0x09; Code[p++] = 0x00; Code[p++] = 0x00; Code[p++] = 0x00;
        Code[p++] = 0xAC;                                                       /* lodsb */
        Code[p++] = 0x84; Code[p++] = 0xC0;                                     /* test al, al */
        Code[p++] = 0x74; Code[p++] = 0x03;                                     /* jz +3 */
        Code[p++] = 0xEE;                                                       /* out dx, al */
        Code[p++] = 0xEB; Code[p++] = 0xF8;                                     /* jmp -8 */
        Code[p++] = 0xF4;                                                       /* hlt */
        memcpy(Code + p, Msg, sizeof(Msg));

        int Ok = RunHardwareSvmPayload(Part, 0x10000ULL, 0x2000ULL, 0ULL, 128, &Loop);
        printf("lntvm: COM1 UART captured (%u bytes): %.*s",
               (unsigned)Loop.Uart.TxLen, (int)Loop.Uart.TxLen, (const char *)Loop.Uart.TxBuf);
        if (!Ok)
        {
            WHvDeletePartition(Part);
            VirtualFree(GuestRam, 0, MEM_RELEASE);
            return 7;
        }
    }

    if (KernelPath)
    {
        size_t BzSz = 0, RdSz = 0;
        uint8_t *Bz = ReadWholeFile(KernelPath, &BzSz);
        uint8_t *Rd = InitrdPath ? ReadWholeFile(InitrdPath, &RdSz) : NULL;
        LNTVM_BOOT_STATE Boot;
        if (!Bz)
        {
            fwprintf(stderr, L"lntvm: failed to read kernel %ls\n", KernelPath);
            return 8;
        }
        memset(&Boot, 0, sizeof(Boot));
        if (!LntVmLoadBzImage(GuestRam, RamSize, Bz, BzSz, Rd, RdSz,
                              "console=ttyS0 earlyprintk=serial,0x3f8,115200 rdinit=/init", &Boot))
        {
            fwprintf(stderr, L"lntvm: LntVmLoadBzImage rejected %ls\n", KernelPath);
            return 9;
        }
        wprintf(L"lntvm: loaded Linux bzImage (%u bytes, proto=0x%04x, entry=0x%I64x, cr3=0x%I64x, initrd=%u bytes @ 0x%I64x)\n",
                (unsigned)BzSz, (unsigned)Boot.ProtocolVersion, (unsigned long long)Boot.EntryRip,
                (unsigned long long)Boot.Cr3, (unsigned)Boot.InitrdSize, (unsigned long long)Boot.InitrdGpa);
        RunHardwareSvmPayload(Part, Boot.EntryRip, Boot.Cr3, Boot.BootParamsGpa, 4, &Loop);
        if (Bz) VirtualFree(Bz, 0, MEM_RELEASE);
        if (Rd) VirtualFree(Rd, 0, MEM_RELEASE);
    }

    if (!RunP9RoundTrip(&Loop))
    {
        fwprintf(stderr, L"lntvm: 9P2000.L /mnt/c round-trip failed\n");
        return 10;
    }

    WHvDeleteVirtualProcessor(Part, 0);
    WHvDeletePartition(Part);
    VirtualFree(GuestRam, 0, MEM_RELEASE);
    return 0;
}
