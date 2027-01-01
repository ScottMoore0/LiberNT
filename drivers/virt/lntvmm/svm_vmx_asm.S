/*
 * PROJECT:     LiberNT Type-2 Hardware Virtualization Driver (lntvmm.sys)
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Ring-0 AMD-V (VMRUN) and Intel VT-x (VMXON/VMCLEAR/VMPTRLD/VMREAD/VMWRITE) trampolines
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

.text

/* void LntSvmRunGuest(uint64_t VmcbPa [rcx], LNTVMM_VCPU_REGS *Regs [rdx]) */
.globl LntSvmRunGuest
LntSvmRunGuest:
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    pushq %rcx          /* save VmcbPa */
    pushq %rdx          /* save Regs pointer */

    /* Load guest GPRs from Regs (offsets: Rbx=8, Rcx=16, Rdx=24, Rsi=32, Rdi=40, Rbp=48, R8..R15=64..120) */
    movq %rcx, %rax     /* RAX = VmcbPa for vmload/vmrun/vmsave */
    movq 8(%rdx),   %rbx
    movq 16(%rdx),  %rcx
    movq 32(%rdx),  %rsi
    movq 40(%rdx),  %rdi
    movq 48(%rdx),  %rbp
    movq 64(%rdx),  %r8
    movq 72(%rdx),  %r9
    movq 80(%rdx),  %r10
    movq 88(%rdx),  %r11
    movq 96(%rdx),  %r12
    movq 104(%rdx), %r13
    movq 112(%rdx), %r14
    movq 120(%rdx), %r15
    movq 24(%rdx),  %rdx

    vmload %rax
    vmrun  %rax
    vmsave %rax

    /* Save guest GPRs back into Regs */
    xchgq (%rsp), %rdx  /* rdx = Regs, stack top = guest rdx */
    movq %rbx,  8(%rdx)
    movq %rcx,  16(%rdx)
    movq %rsi,  32(%rdx)
    movq %rdi,  40(%rdx)
    movq %rbp,  48(%rdx)
    movq %r8,   64(%rdx)
    movq %r9,   72(%rdx)
    movq %r10,  80(%rdx)
    movq %r11,  88(%rdx)
    movq %r12,  96(%rdx)
    movq %r13,  104(%rdx)
    movq %r14,  112(%rdx)
    movq %r15,  120(%rdx)
    popq %rax           /* guest rdx */
    movq %rax,  24(%rdx)

    popq %rcx           /* discard VmcbPa */
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    ret

/* uint64_t LntVmxOn(uint64_t VmxonPa [rcx]) -> 0 on success */
.globl LntVmxOn
LntVmxOn:
    pushq %rcx
    vmxon (%rsp)
    setna %al
    movzbq %al, %rax
    addq $8, %rsp
    ret

/* uint64_t LntVmxOff(void) -> 0 on success */
.globl LntVmxOff
LntVmxOff:
    vmxoff
    setna %al
    movzbq %al, %rax
    ret

/* uint64_t LntVmxClear(uint64_t VmcsPa [rcx]) -> 0 on success */
.globl LntVmxClear
LntVmxClear:
    pushq %rcx
    vmclear (%rsp)
    setna %al
    movzbq %al, %rax
    addq $8, %rsp
    ret

/* uint64_t LntVmxPtrLd(uint64_t VmcsPa [rcx]) -> 0 on success */
.globl LntVmxPtrLd
LntVmxPtrLd:
    pushq %rcx
    vmptrld (%rsp)
    setna %al
    movzbq %al, %rax
    addq $8, %rsp
    ret

/* uint64_t LntVmxWrite(uint64_t Field [rcx], uint64_t Value [rdx]) -> 0 on success */
.globl LntVmxWrite
LntVmxWrite:
    vmwrite %rdx, %rcx
    setna %al
    movzbq %al, %rax
    ret

/* uint64_t LntVmxRead(uint64_t Field [rcx], uint64_t *ValueOut [rdx]) -> 0 on success */
.globl LntVmxRead
LntVmxRead:
    vmread %rcx, %rax
    movq %rax, (%rdx)
    setna %al
    movzbq %al, %rax
    ret
