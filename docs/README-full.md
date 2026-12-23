# PARAMA OS

A mobile operating system with a desktop mode, on its own microkernel: a
freestanding C23 kernel and, ultimately, isolated C++23 services and
applications for ARM64 and x86-64. Today there is a kernel that boots on both. It is **not a Linux distribution**.

**Actual implemented state:** initial **M0 / M1 code**, compiled ELF and
host tests. First UEFI/VirtualBox boot has **not been verified by the authoring
environment**. There is no process isolation, interrupt dispatcher, compositor,
filesystem, or Doom executable yet. The initial framebuffer screen is a **kernel
boot diagnostic**, not a desktop environment.

The authoritative architecture, ABI proposals, milestones and completion evidence
are in [AGENTS.md](../AGENTS.md); do not create separate competing truth documents.

## Direction: a phone that is also a desktop

**PLANNED, not implemented.**

- **Phone:** a Start screen of live tiles, in the spirit of Windows Phone 8, with original icons and an open font.
- **Desktop mode:** connect a monitor and the same running apps appear in windows.
- **Android apps:** through an optional service that answers Linux system calls. The base system has no Linux in it.
- **Browser:** something based on Chromium, later.
- **Phone calls:** last, because they need a modem, call audio and reliable wake-up.

[SLOPOS](https://github.com/palaashatri/rust-slopos) is a separate Linux desktop and is no longer PARAMA's planned desktop. See [AGENTS.md §5.1](../AGENTS.md#51-phone-and-desktop-interface).

## Future opt-in desktop intelligence (design contract)

A provisional, host-testable PARAMA service framing ABI is now in
[`include/parama/abi/intelligence.h`](../include/parama/abi/intelligence.h), with
[architecture and evidence gates](intelligence-integration.md). This is
**not an assistant running on PARAMA**. The Linux-side SLOPOS opt-in preview
remains a separate binary and requires Ollama. A native unprivileged service
will require M3–M7 primitives, a permissioned app-action broker and user consent.

## Platform compatibility and evidence policy

PARAMA's goal is native capability-enforced computing, not a Linux or Windows system in disguise. Driver research may reuse concepts and appropriately licensed upstream implementations, but Linux graphics drivers require real kernel-specific DMA, memory, interrupts, firmware and scheduling support—not a simple recompilation. Wine/Raven-like Windows execution remains a separately gated **future user-space compatibility personality** after genuine PARAMA process, storage, graphics and IPC fundamentals are proven.

Every milestone requires repeatable positive/negative VM tests, exact toolchain and source versions, failure traces, component-level licensing and honest hardware/performance claims. A kernel boot splash, loaded executable or isolated benchmark never proves a phone interface, a desktop or a compatibility layer. See [AGENTS.md §5.2](../AGENTS.md#52-driver-portability-windows-compatibility-and-evidence-discipline).

## Android and Linux programs

A planned optional service, `linux-layer`, will answer Linux system calls so unmodified Linux programs, and later Android's own runtime, can run without a Linux kernel. PARAMA must boot and be useful without it. Many banking and payment apps will still refuse to run, because they check for a Google-approved device. See [AGENTS.md §5.2.1](../AGENTS.md#521-the-linux-layer).

## ARM64 and phones

ARM64 is a main target alongside x86-64. The kernel boots on both in QEMU and stops there; **no real ARM64 hardware has been tried**. Development happens in QEMU on both CPUs; the first real phone is planned to be an iPhone 7, loaded over USB. See [AGENTS.md §5.3](../AGENTS.md#53-arm64-efficiency-and-phone-hardware).

## 2027 readiness notes

A microkernel's isolation is only as strong as what sits beneath it. [AGENTS.md §2.7](../AGENTS.md#27-hardening-dma-isolation-and-memory-safety-baseline-2027-review) adds planned requirements: CPU protections (SMEP/SMAP/UMIP), a Meltdown and Spectre policy, IOMMU confinement for any user-space driver that can DMA, fuzzing of untrusted-input parsers, and later Secure Boot/TPM research. [AGENTS.md §5.4](../AGENTS.md#54-2027-hardware-host-and-toolchain-realities) records 2027 hardware realities: USB/xHCI instead of PS/2, ACPI, virtio and NVMe. It also notes that VirtualBox behaves differently under Hyper-V, and that the LLVM toolchain and container image should be pinned. None of this is implemented yet.

## Nightly ISO

Each push to `main` (and a daily schedule) builds the ISO, boots it under QEMU/OVMF, and publishes it to the [`nightly` pre-release](https://github.com/palaashatri/parama/releases/tag/nightly) with checksums. It shows the M1 kernel boot diagnostic; it is not a desktop yet.

```bash
qemu-system-x86_64 -machine q35 -m 512M \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -cdrom parama-nightly-<sha>.iso -serial stdio
```

## Build on Windows (VirtualBox + WSL2)

Recommended: Windows 11, PowerShell 7+, Ubuntu under WSL2, VirtualBox 7.2.
VirtualBox runs as a native **Windows** application. WSL only runs the Linux
cross-compilation and ISO packaging tools. Avoid mounting the ISO through WSL
VirtualBox; use the Windows `VBoxManage.exe` wrapper.

In Ubuntu/WSL2, install dependencies (a supported LLVM Clang/LLD toolchain,
CMake >=3.28, Ninja, curl, tar, xorriso, GCC/make, Python 3):

```bash
sudo apt-get update
sudo apt-get install -y clang lld libclang-rt-dev cmake ninja-build curl xorriso \
  build-essential python3
```

At the repository root in **Windows PowerShell 7**:

```powershell
pwsh -File tools/scripts/build.ps1 -Distro Ubuntu
pwsh -File tools/scripts/run_qa.ps1 -TargetMilestone BOOT
```

If your WSL distribution is named `Ubuntu-24.04`, use `-Distro Ubuntu-24.04`.
If **Docker Desktop** is installed but no Ubuntu WSL distribution is available,
use this alternative build command instead (then run the same VM QA command):

```powershell
pwsh -File tools/scripts/build-docker.ps1
```

The build command compiles `build/kernel.elf`, downloads **Limine v12.9.3**
from the official release and verifies its SHA-256 before using it, then creates
`build/parama.iso` (hybrid BIOS/UEFI, tested workflow targets UEFI). Internet is
necessary the first time unless the exact release archive is already cached.

The QA command creates or reuses only a VM named `PARAMA-QA` with a special
ownership marker. An existing unmarked VM with that name is **never modified**.
It stores the serial log and a screenshot in `build/` and powers the VM down.
It validates the serial boot and frame smoke test plus PNG capture; visual
inspection is still necessary, and **no user-level graphics/input is claimed**.

To build directly inside Ubuntu/WSL without the PowerShell wrapper:

```bash
bash tools/scripts/build.sh
bash tools/scripts/check.sh
```

On a Linux machine with QEMU/OVMF installed (`sudo apt-get install -y
qemu-system-x86 ovmf`), a secondary UEFI boot test is:

```bash
bash tools/scripts/run_qemu_qa.sh                       # one boot, firmware default mode
bash tools/scripts/run_qemu_qa.sh --runs 10 \
  --resolution 800x600 --resolution 640x480             # M1 QEMU gate, as CI runs it
```

Each boot is a fresh QEMU process. It must show the COM1 markers in order with
no fatal, report a framebuffer mode equal to any `--resolution` requested
(Limine silently falls back when a mode is unavailable, so a mismatch fails),
and produce a screen identical pixel-for-pixel to a host render of the same
display code. Evidence (`run-NN.com1.log`, `run-NN.png`, `summary.txt`) is kept
under `build/qa/qemu/`. OVMF offers no mode below 640x480, so `320x200` cannot
be exercised under QEMU.

## Existing proof

The initial code has been compiled using Clang 17, CMake 3.31 and LLD 17.
Two independent build directories produced bit-identical kernel binaries,
providing a first local build-reproducibility check. The generated kernel is a
freestanding ELF64 `ET_EXEC` for x86-64 with four W^X program
segments, a high-half entry point and Limine markers. Host-side tests of early
page allocation, framebuffer writes and ELF structure have passed.

The downloadable source bundle includes the verified `build/kernel.elf` for
inspection, but **no prepackaged bootable ISO**: the hybrid ISO is assembled
with the pinned official Limine bootloader using `tools/scripts/build.sh`.

**Proven under QEMU/OVMF (2026-10-24):** the pinned Limine v12.9.3 download
and SHA-256 verify; the ISO builds on a fresh Ubuntu 24.04 (Clang 18, LLD 18);
30/30 cold UEFI boots (10 each at 1280x800, 800x600, 640x480) pass the M1
checks, including pixel-exact screen comparison. See AGENTS.md section 0.

**Not yet proven:** booting on VirtualBox (the primary M1 platform) and the
320x200 mode on real firmware. Do not confuse QEMU evidence with the
VirtualBox acceptance gate.

## Project organization

```text
PARAMA/
  AGENTS.md                     single engineering source of truth
  CMakeLists.txt                Clang freestanding kernel build
  toolchain/*-none.cmake        Clang cross-targets, x86_64 and arm64
  kernel/                       implemented kernel entry + diagnostics + boot memory
    arch/x86_64, arch/arm64     the only CPU-specific code
  boot/limine.conf              boot loader entry
  third_party/limine_min.h      initial minimal protocol ABI, 0BSD
  tools/scripts/build.sh        reproducible ISO build: build.sh [x86_64|arm64]
  tools/scripts/make_iso.sh     ISO packaging (optional Limine resolution variant)
  tools/scripts/build.ps1       Windows -> named Ubuntu WSL bridge
  tools/scripts/build-docker.ps1 Windows -> Docker Desktop alternative
  toolchain/Dockerfile           Docker-based Linux toolchain
  tools/scripts/run_qa.ps1      Windows VirtualBox harness
  tools/scripts/run_qemu_qa.sh  QEMU boot gate for both CPUs (repeat runs, resolutions)
  tools/scripts/qemu_boot_qa.py one QEMU boot: COM1, screendump, pixel check
  tools/scripts/check.sh        host-side tests
  tools/tests/                  allocator, framebuffer, ELF tests, splash reference renderer
  .github/workflows/ci.yml     hosted build + boot regression
```

## License

Project code MIT; `third_party/limine_min.h` is 0BSD, derived from the Limine
protocol project. Third-party binaries, future Doom engine code, and game WADs
retain their **own** licenses. No WAD or Doom source is included in this release.
