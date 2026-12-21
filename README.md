# PARAMA OS

PARAMA OS is a capability-oriented x86-64 operating-system research project: a freestanding C23 microkernel (**BRAHMA**) and, ultimately, isolated C++23 services and applications. It is **not a Linux distribution**.

The project is at the M0/M1 stage: the kernel builds reproducibly and passes the QEMU/OVMF boot gate, while Ring 3 processes, IPC, drivers, the SURYA compositor and applications are planned milestones.

## Features

- Higher-half x86-64 kernel booted through Limine v12.9.3 (UEFI first), with the bootloader pinned and SHA-256 verified.
- COM1 serial diagnostics, Limine memory-map inspection, a monotonic 4 KiB frame-allocation smoke test and a direct framebuffer boot diagnostic.
- Reproducible builds: independent build directories produce bit-identical kernel binaries, and the hybrid BIOS/UEFI ISO is assembled from the pinned Limine release.
- Pixel-exact QEMU/OVMF boot QA with repeated cold boots at multiple resolutions, plus a VirtualBox QA harness for Windows.
- A documented capability/IPC/service architecture for the planned BRAHMA microkernel, GARUDA supervisor, VISHWAKARMA drivers, SURYA compositor and YAMA Doom port.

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
bash tools/scripts/build.sh
bash tools/scripts/check.sh
```

The build produces `build/brahma.elf` and the hybrid BIOS/UEFI `build/parama.iso`; the first run downloads Limine unless the exact release archive is already cached.

## Run

VirtualBox QA on Windows (creates or reuses only the specially marked `PARAMA-QA` VM):

```powershell
pwsh -File tools/scripts/run_qa.ps1 -TargetMilestone BOOT
```

QEMU/OVMF boot test on Linux, repeating cold boots and resolutions the way CI does:

```bash
bash tools/scripts/run_qemu_qa.sh --runs 10 --resolution 800x600 --resolution 640x480
```

Or boot the ISO manually:

```bash
qemu-system-x86_64 -machine q35 -m 512M \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -cdrom build/parama.iso -serial stdio
```

## Usage

The current ISO shows the M1 kernel boot diagnostic: ordered COM1 serial markers and a framebuffer splash. It is a kernel boot diagnostic, not a desktop environment. QA evidence (serial log, screenshot, summary) is written under `build/qa/`.

## License

MIT for PARAMA's own code; third-party components retain their own licenses (for example `third_party/limine_min.h` is 0BSD). See [LICENSE](LICENSE).
