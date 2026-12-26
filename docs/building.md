# Building and testing

How to build, run and test PARAMA on Windows and Linux.

## Build on Windows (VirtualBox + WSL2)

Recommended: Windows 11, PowerShell 7+, Ubuntu under WSL2, VirtualBox 7.2.
VirtualBox runs as a native **Windows** application. WSL only runs the Linux
cross-compilation and ISO packaging tools. Avoid mounting the ISO through WSL
VirtualBox; use the Windows `VBoxManage.exe` wrapper.

In Ubuntu/WSL2, install dependencies (a supported LLVM Clang/LLD toolchain,
CMake >=3.28, Ninja, curl, tar, xorriso, GCC/make, Python 3 with markdown-it for the documentation check):

```bash
sudo apt-get update
sudo apt-get install -y clang lld libclang-rt-dev cmake ninja-build curl xorriso \
  build-essential python3 python3-markdown-it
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

## Build and test on Linux or inside WSL

```bash
bash tools/scripts/build.sh            # x86-64: build/kernel.elf, build/parama.iso
bash tools/scripts/build.sh arm64      # ARM64: build/arm64/
bash tools/scripts/check.sh            # unit tests and checks on whatever was built
```

`check.sh` checks the documentation and the workflows last, and CI requires both. The
nightly workflow sets `PARAMA_SKIP_REPO_CHECKS=1`, so neither can hold back an ISO.

Each build also makes a second kernel that crashes on purpose, under `build/<CPU>-fault/`.
The boot test boots it once for each kind of bad access, picked by the boot command
line: reading nothing, writing its own code (directly and through the direct map),
running data, overflowing its stack, and using a page after unmapping it.

Boot tests need QEMU and its firmware: `qemu-system-x86 ovmf` for x86-64,
`qemu-system-arm qemu-efi-aarch64` for ARM64.

```bash
bash tools/scripts/run_qemu_qa.sh                       # one boot, default screen mode
bash tools/scripts/run_qemu_qa.sh --runs 10 \
  --resolution 800x600 --resolution 640x480             # the full x86-64 gate
bash tools/scripts/run_qemu_qa.sh --arch arm64 --runs 10 \
  --resolution 800x600 --resolution 640x480             # the full ARM64 gate
```

Each boot is a fresh QEMU process. It must show the serial markers in order with no
fatal error (the fault-test boot below instead reports the one it causes), report the
screen mode that was asked for (Limine silently falls back when a mode is unavailable,
so a mismatch fails), and match a host render of the same display code pixel for pixel.
Both gates check that a deliberate bad read is caught and described, with its address
and registers, and the ARM64 gate also starts at EL2. Logs, screenshots and a summary
are kept under `build/qa/`.
The firmware offers no mode below 640x480, so `320x200` is covered only by a unit test.

CI runs both gates on every pull request with three boots per mode, and ten on `main`.

In one checkout, one build runs at a time and a boot run waits for a build to finish, so
it never tests files from two builds. The boots themselves do not hold up a build.
Every boot run writes to a new folder, `build/qa/qemu/<UTC time>.<random>/`
(`qemu-arm64/` for ARM64), and moves or removes nothing already there, so clear old runs
by hand. A refused run leaves no folder; one that stops after it starts booting keeps its
logs, with no complete `summary.txt`. An ISO given by hand must be built from the same
revision as the scripts; check an older one with its own revision's scripts
(`git worktree add <folder> <revision>`).

## See the Start screen on a PC

The Start screen runs in a window on Linux, or inside WSL2 on Windows 11, where the
window opens on the Windows desktop. It needs two more packages, `libfreetype-dev` and
`libsdl2-dev`.

```bash
bash tools/scripts/preview.sh                 # at the PC's own time
bash tools/scripts/preview.sh --scale 1.5     # larger
bash tools/scripts/preview.sh --hour 21       # at a chosen time
```

| Do | With |
|---|---|
| Unlock | drag up |
| Back | the Back button, swipe in from a side edge, or `Esc` |
| Start | the Start button, swipe up from the bottom, or `Home` |
| Open apps | hold Back, swipe up from the bottom and rest there, or `F7` |
| App list | drag left, or just type |
| Move or resize a tile | press and hold it |
| Move about and choose without a mouse | arrow keys, `Enter` |
| Quick settings and notifications | drag down from the status bar, or `F6` |
| Reduce motion, next hour, next wallpaper | `F2`, `F3`, `F4` |
| Power button: screen off and locked, or on again | `F5` |
| Volume buttons | `Page Up`, `Page Down` |
| Phone or monitor, over the same running apps | `F8` |
| Stop the Notes app, to see a stopped tile | `F9` |
| A call comes in, a text comes in (on the practice line) | `F10`, `F11` |

The lock screen asks for no PIN unless one is given with `--pin 2580`.

Music and Videos come with tunes and clips made by the program. To try your own,
give `--music FILE.wav` (16-bit) or `--video FILE.y4m` (uncompressed, up to 640
pixels a side), each as often as you like. FFmpeg makes both:

```bash
ffmpeg -i song.mp3 -c:a pcm_s16le song.wav
```

```bash
ffmpeg -i clip.mp4 -t 20 -vf scale=320:-2 -pix_fmt yuv420p clip.y4m
```

`bash tools/scripts/test_ui.sh` tests it without a window, under AddressSanitizer and
UndefinedBehaviorSanitizer, then builds it as it is used and proves the protections of
that build ([status.md](status.md#security-on-the-pc-build)). `--boards FOLDER` writes a
picture of each designed screen. The same program can write its scripted tours as raw
frames (`--desktop-tour` for the monitor, at 1440x900), and with `--audio FILE` what
was heard on the phone tour (16-bit stereo, 44.1 kHz):

```bash
build/preview/parama-preview --tour 60 | ffmpeg -f rawvideo -pixel_format rgb24 \
  -video_size 390x844 -framerate 60 -i - -pix_fmt yuv420p tour.mp4
```

## Windows and virtual machine rules

- Windows host controls **native** VirtualBox via `VBoxManage.exe`.
- WSL2/Ubuntu or the provided Docker Desktop toolchain performs compilation
  and ISO generation via CMake/Ninja/Clang/LLD and xorriso. Don't attempt to run a Linux VBox binary inside WSL to
  control the host hypervisor. Keep filesystem writes limited to the repo's
  `build/` and the dedicated PARAMA-QA VM configuration.
- The ISO tool pins and checksums the upstream Limine binary asset and does
  not require writing bootloader assembly or building Limine from unknown HEAD. Docker base image/package
  versions are not yet digest/apt-pinned, so strict cross-host toolchain
  reproducibility is a later gate.
- CI Linux QEMU/OVMF supplements but does not replace native VirtualBox tests.
- Never delete, alter or take over a preexisting unmarked VirtualBox machine;
  never install a boot sector on a physical host disk or change host firmware.
- Preserve `build/com1.log`, `build/qa_screen.png`, core/trap diagnostics and
  a failed-run reproduction command. Keep serial messages deterministic.

## Compiler and ABI rules

Kernel: `-std=c2x -ffreestanding -fno-pic -fno-pie -fno-stack-protector
-Wall -Wextra -Werror`, plus `-mcmodel=kernel -mno-red-zone -mno-mmx -mno-sse
-mno-sse2 -mno-80387` on x86-64 and `-mgeneral-regs-only -mstrict-align` on ARM64; preserve symbols and avoid linking host CRT/libc.
The linker script uses a higher-half ELF with separate R/W, R/X, R segments.
No hosted malloc, printf, exceptions, TLS or hidden GNU extensions in the kernel.

User-space services, **when implemented**, use C++23 freestanding compilation:
`-std=c++23 -ffreestanding -fno-exceptions -fno-rtti`, with explicit runtime
support. Pointer ownership should use RAII wrappers; kernel must remain
cautious with compiler-emitted runtime helpers.

Use ASCII filesystem paths (e.g., `memory`, `compositor`, `parama.iso`) and
name each part after what it does ([architecture.md](architecture.md)). This avoids Windows shell/path
portability failures, and nobody needs a glossary to read a boot log.

## Nightly ISO

Each push to `main` (and a daily schedule) builds the ISO, boots it under QEMU/OVMF, and publishes it to the [`nightly` pre-release](https://github.com/palaashatri/parama/releases/tag/nightly) with checksums. It shows the kernel boot diagnostic; there is no interface yet. Only x86-64 is published.

```bash
qemu-system-x86_64 -machine q35 -m 512M \
  -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
  -cdrom parama-nightly-<sha>.iso -serial stdio
```
