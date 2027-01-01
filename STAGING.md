# LiberNT Staging Fork (Upstream-First PR Queue)

This branch (`staging`) is an **unofficial, upstream-first staging integration branch**
combining `master` (a 1:1 mirror of upstream `LiberNT/LiberNT`) with a curated queue of
atomic, single-commit pull request branches (`pr/*`) awaiting staged review and upstream
submission.

> **Project & Trademark Notice:** This repository is an independent staging fork and is
> **not** an official release of the LiberNT Project. All LiberNT trademarks and branding
> remain the property of their respective owners in accordance with [`TRADEMARK.md`](TRADEMARK.md).

## Branch Layout

| Branch Group | Count | Scope |
| --- | ---: | --- |
| `master` | 1 | Clean 1:1 mirror of upstream `LiberNT/LiberNT` (`master`). Zero direct commits. |
| `pr/01-*` .. `pr/12-*` | 12 | Tier 1: Win32/NT API fixes, Cache Manager, Ext4/Btrfs/NTFS, Control Panel, build tooling. |
| `pr/t2-01-*` .. `pr/t2-17-*` | 17 | Tier 2: WDDM/dxgkrnl, NDIS/Wi-Fi/NetAdapterCx, HD Audio, USB/xHCI/UVC, ACPI battery, `r8125`, `rtw8852bu`. |
| `pr/t3-01-*` .. `pr/t3-16-*` | 16 | Tier 3: AppContainer, owner-trusted CI, TPM 2.0 KSP, `fvevol` XTS-AES-256, Group Policy, Open Enterprise Identity, unpackaged WinUI 3 / Dynamic Dependencies, `lntvmm`/WHPX/HCS/WSL2. |
| `pr/sa-01-*` .. `pr/sa-12-*` | 12 | Stage A: AMD-V SVM/NPT & Intel VT-x/EPT, VirtIO split-virtqueue DMA + COM1 UART, unpackaged WinUI 3 PRI/smoke apitest, `manage-bde` & FVE pre-boot handoff, RFC 4120 Kerberos 5, stateful WFP filter, ACPI DMAR/IVRS IOMMU parser, 59 WoW64 GDI/USER wrappers, adaptive CC read-ahead, `mfplat` bounds hardening, `viogpu3d` WDDM 3.2 driver. |
| `pr/sb-01-*` .. `pr/sb-07-*` | 7 | Stage B: `lntvmm` VMEXIT CPUID/MSR/IOIO/LAPIC `EVENTINJ`, `lntvm` Linux `bzImage` loader + VirtIO-BLK/VSOCK, `viogpu3d` VirtIO 1.2 PCI modern transport + split virtqueues, Samba 4 AD CLDAP/KDC/GPO apply, IPv4/TCP/UDP WFP wire filter hook, UEFI FVE unlock + `TPM2_Unseal` framing, IOMMU DMA remapping domains. |
| `pr/sc-01-*` .. `pr/sc-06-*` | 6 | Stage C: `viogpu3d` VirGL/Venus 3D UMD escape bridge & fence ring, remaining 166 exported `win32u` WoW64 wrappers (100% exported coverage), `lntvmm` open NPT/EPT `W^X` kernel code guard, `mrm_pri2` binary resource parser, RFC 8010/8011 IPP Everywhere printing codec, ConPTY ANSI/VT100/CSI/OSC parser. |
| `pr/sd-01-*` .. `pr/sd-06-*` | 6 | Stage D (Local, Linux/BSD-guided clean-room cores): Intel `igc` I225/I226 2.5GbE, Intel `iwlwifi` Wi-Fi 6/6E/7 TLV/TFH core, USB4/Thunderbolt `usb4nhi`, ACPI 6.5 `acpipwr` S0ix/CPPC/HWP/backlight, AMD `amdgpu` RDNA 2/3/4 WDDM 3.2 & PM4 ring, Intel `hdgfx` Xe/Xe2 MPO & VBlank/VRR core. |
| `staging` | 1 | Integrated branch (`master` + all 76 verified `pr/*` commits combined for end-to-end testing). |

## Upstream Submission Policy

Each `pr/*` branch is intentionally isolated as a single, self-contained commit (or minimal
stacked dependency) built in clean-room C/C++/CMake so upstream maintainers can review,
request changes on, or cherry-pick individual features independently.
