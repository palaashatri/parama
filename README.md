# PARAMA OS

PARAMA is a mobile operating system in the making, on its own microkernel. The plan is a Start screen with live tiles on a phone, and a desktop mode that shows the same running apps in windows. It is written in C23 and C++23 for ARM64 and x86-64, and it is **not a Linux distribution**.

**Today it is only a kernel that boots and draws a diagnostic screen**, on both CPUs, in a virtual machine. There is no phone interface and there are no apps yet.

The project is at the M0/M1 stage: the kernel builds reproducibly and passes the QEMU/OVMF boot gate, while Ring 3 processes, IPC, drivers, the compositor and applications are planned milestones.

## Features

- Higher-half kernel for x86-64 and ARM64, booted through Limine v12.9.3 (UEFI first), with the bootloader pinned and SHA-256 verified.
- Serial diagnostics, Limine memory-map inspection, a monotonic 4 KiB frame-allocation smoke test and a direct framebuffer boot diagnostic.
- Reproducible builds: independent build directories produce bit-identical kernel binaries, and the hybrid BIOS/UEFI ISO is assembled from the pinned Limine release.
- Pixel-exact QEMU/OVMF boot QA with repeated cold boots at multiple resolutions, plus a VirtualBox QA harness for Windows.
- A documented capability/IPC/service architecture for the planned microkernel, `init` supervisor, user-space drivers, compositor, phone and desktop shells, and an optional Linux layer for Android apps. See [AGENTS.md](AGENTS.md).

## Requirements

For the Windows workflow: Windows 11, PowerShell 7+, Ubuntu under WSL2 (or Docker Desktop), and VirtualBox 7.2 for VM QA.

In Ubuntu/WSL2, install a supported LLVM Clang/LLD toolchain, CMake >= 3.28, Ninja, curl, tar, xorriso, GCC/make and Python 3:

```bash
sudo apt-get update
sudo apt-get install -y clang lld libclang-rt-dev cmake ninja-build curl xorriso \
  build-essential python3
```

## Build

From the repository root in **Windows PowerShell 7**:

```powershell
pwsh -File tools/scripts/build.ps1 -Distro Ubuntu
```

If your WSL distribution is named `Ubuntu-24.04`, use `-Distro Ubuntu-24.04`. With Docker Desktop instead of an Ubuntu WSL distribution:

```powershell
pwsh -File tools/scripts/build-docker.ps1
```

Directly inside Ubuntu/WSL or another Linux host:

```bash
bash tools/scripts/build.sh          # x86-64
bash tools/scripts/build.sh arm64    # ARM64
bash tools/scripts/check.sh
```

The build produces `build/kernel.elf` and the hybrid BIOS/UEFI `build/parama.iso`; the ARM64 build goes to `build/arm64/`. The first run downloads Limine unless the exact release archive is already cached.

## Run

VirtualBox QA on Windows (creates or reuses only the specially marked `PARAMA-QA` VM):

```powershell
pwsh -File tools/scripts/run_qa.ps1 -TargetMilestone BOOT
```

QEMU/OVMF boot test on Linux, repeating cold boots and resolutions the way CI does:

```bash
bash tools/scripts/run_qemu_qa.sh --runs 10 --resolution 800x600 --resolution 640x480
```

For ARM64, install `qemu-system-arm` and `qemu-efi-aarch64`, then:

```bash
bash tools/scripts/run_qemu_qa.sh --arch arm64 --runs 10 --resolution 800x600 --resolution 640x480
```

Or boot the x86-64 ISO manually:

```bash
qemu-system-x86_64 -machine q35 -m 512M \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -cdrom build/parama.iso -serial stdio
```

## Usage

The current ISO shows the M1 kernel boot diagnostic: ordered serial markers and a framebuffer splash. It is a kernel boot diagnostic, not a phone interface or a desktop. QA evidence (serial log, screenshot, summary) is written under `build/qa/`.

## License

MIT for PARAMA's own code; third-party components retain their own licenses (for example `third_party/limine_min.h` is 0BSD). See [LICENSE](LICENSE).
