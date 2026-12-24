# Status

What works today and the evidence for it. This page is the only place that says
a milestone has passed. Update it in the same pull request as the work.

Legend: `PASS` means actually exercised and evidence retained; `CODE` means
implemented and host checks pass but hardware acceptance has not been executed;
`PARTIAL` means part of the gate is met, and the row says which; `PLAN` means not
implemented; `FAIL` means observed regression.

| Gate | State | Verified evidence | Still required |
|---|---|---|---|
| M0 source/toolchain | PASS | 2026-12-23, Ubuntu 24.04 (cloud container, not WSL), Clang/LLD 18.1.3: `build.sh` downloads Limine v12.9.3, SHA-256 verifies, ISO built with checksum printed; `check.sh` passes; three clean builds give identical kernel SHA-256 `4f0a7283…2222ae` (x86-64) and `7ed30960…7625d0` (ARM64). First passed 2026-10-24 with kernel `5d38aa69…456ee` | Re-run on a WSL2 host to confirm the Windows path (no change expected) |
| M1 boot diagnostic — QEMU/OVMF | PASS | 2026-12-23, QEMU 8.2.2 + OVMF `OVMF_CODE_4M.fd`, kernel `4f0a7283…2222ae`: `run_qemu_qa.sh --runs 10 --resolution 800x600 --resolution 640x480` → 40/40 cold boots, ten of them of the fault-test kernel; each has ordered COM1 markers, no other fatal, granted mode equal to requested, PNG captured, and screen pixel-identical to a host render of `boot_display.c`; PNGs at 1280x800 and 640x480 manually reviewed (text reads correctly). CI runs the same gate and uploads `build/qa/qemu/` | — (320x200: OVMF offers no mode below 640x480; covered only by host unit test) |
| M1 boot diagnostic — VirtualBox 7.2 (primary) | CODE | Same kernel; `run_qa.ps1` updated for the renamed serial tags but not executed | `run_qa.ps1 -TargetMilestone BOOT` on Windows; repetition option in `run_qa.ps1`; 320x200 if the VirtualBox GOP offers it |
| M2 memory and exceptions | PARTIAL | 2026-12-23, both CPUs. Frame manager with reclaim: host tests under AddressSanitizer and UndefinedBehaviorSanitizer (200,000 random allocations and frees, 20,000 random memory maps, 4 and 16 KB pages, overlapping and wrapping maps refused) and a self-test at every boot. Fault reports: PARAMA's own handlers name the fault, its address and every general register; a fault-test kernel plants two register values and reads an unmapped address, and the gate checks all of it, 10/10 boots per CPU. A broken kernel stack was still reported (checked once by hand on each) | kernel page tables of PARAMA's own in use (the table code has host tests for both entry formats but the kernel does not load it: `CODE`), W^X mappings, unmap with TLB invalidation, guard pages, interrupt controller and timer stubs, turning on and logging the CPU protection features |
| M3 kernel threading and Ring 3 | PLAN | none | context switch, privilege boundary, isolated tasks |
| M4 capabilities and IPC | PLAN | interface proposals only | security test matrix, transfer/revoke semantics |
| M5 ELF user loader and runtime | PLAN | none | independent ELF launched in ring 3 |
| M6 user-space device services | PLAN | none | framebuffer/input driver task isolation |
| M7 compositor and Start screen | CODE | 2026-12-23: the Start screen runs in a window on a PC only. `test_ui.sh` passes under AddressSanitizer and UndefinedBehaviorSanitizer: 48,000 random grid changes with no tile lost or overlapping, and 24,000 random touches, always with a way back to Start. The window was also driven with mouse and keyboard on a virtual display. One 390x844 frame took 1.4 to 2.5 ms on average on a cloud server core and 780x1688 took 5.4 to 12 ms, single-threaded; no phone has been measured | the compositor, `init` supervision, two isolated apps, touch and pointer input, all on PARAMA |
| M8 asset store | PLAN | none | read-only CONTENT service from application |
| M9 isolated Doom (optional) | PLAN | none | gameplay with input, WAD, frame changes |
| M10 crash/recovery | PLAN | none | fault containment and automated recovery |
| M11 desktop mode | PLAN | none | the same running apps in windows |
| M12 storage, network, basic apps | PLAN | none | six working apps, data survives a power cut |
| M13 Linux layer | PLAN | none | one unmodified Linux command-line program |
| M14 first phone | PLAN | none | boot, screen and touch on an iPhone 7 |
| M15 Android apps and browser | PLAN | none | one open-source Android app, one Chromium-based browser |
| M16 phone calls | PLAN | none | a call placed and received on a real network |
| ARM-00 ARM64 boot — QEMU `virt` | PASS | 2026-12-23, QEMU 8.2.2 + `QEMU_EFI.fd`, kernel `7ed30960…7625d0`: `run_qemu_qa.sh --arch arm64 --runs 10 --resolution 800x600 --resolution 640x480` → 50/50 cold boots: default, both resolutions, entry at EL2, and a fault-test kernel whose bad read is caught and described with every general register. Same serial and pixel checks as x86-64. With no device tree it still boots to the correct screen, without a log (checked once by hand) | No real ARM64 hardware has been tried |
| ARM64 from M2 on | PARTIAL | the M2 row covers both CPUs | every gate from M2 on both CPUs ([hardware.md](hardware.md)) |

**Strict ban on status inflation.** A BIOS/UEFI splash is not a desktop;
painting directly from kernel is not a user-space graphics driver; running Doom
linked into the kernel is not a successful Doom user-process milestone. Logs alone
never prove graphics, user input, security isolation, or crash recovery.

## What the kernel does today

`kernel/main.c` is the Limine higher-half entry point. It first installs PARAMA's
own fault handlers, then checks the boot data, starts the serial console (COM1 at
115200 8N1 on x86-64, the PL011 port named by the device tree on ARM64) and reads
LIMINE's usable memory map. A boot allocator hands out the first frames, then the
frame manager takes over and proves it can allocate and free. The kernel draws a
diagnostic screen and halts. Everything specific to one CPU is behind
`kernel/include/parama/arch.h`. A CPU fault is reported once the serial console is
up, which on ARM64 needs a PL011 directly under the device tree root; otherwise the
kernel just halts. Only `LIMINE_MEMMAP_USABLE` memory is ever allocated, and a map
whose usable memory overlaps another entry is refused. No interrupts are enabled,
no Ring 3 process exists, the page tables are still the bootloader's, and no
bootloader-reclaimable memory is freed.

Accepted boot serial messages: `[memory] Boot frame smoke test passed` and
`[memory] Frame manager self-test passed`, followed by
`[kernel] Boot diagnostic framebuffer drawn` and `[kernel] BOOT_OK`, and no `[kernel][FATAL]`. A valid VM test also preserves a
PNG. `run_qa.ps1 -TargetMilestone BOOT` checks only these narrow properties.
The kernel also prints `[kernel] Framebuffer: WxHxBPP pitch P` before drawing,
because Limine silently falls back when a configured `resolution:` is
unavailable; a resolution gate must compare against this line, not the request.
`run_qemu_qa.sh` additionally requires the markers in order and a screen that
matches a host render of `boot_display.c` (`tools/tests/render_splash.c`)
pixel-for-pixel.

**M1 is signed off on QEMU/OVMF only; the VirtualBox gate is still pending.**
The ISO packaging (`build.sh` → `make_iso.sh`) downloads Limine v12.9.3 only
from the official release, validates SHA-256
`9f42fe9ea2e84d71056529969b1d5c24ba9a2287ffcc01bcce58b0ef8aa98b1d`,
and follows upstream's hybrid ISO method; this was first executed on 2026-10-24.

First execution found two defects that every host check and serial marker had
passed: the glyph table had no `N` (screen read `KER EL O LI E`), and at 320x200
the title clipped at the right edge. Both are fixed, with unit tests.

## Next

1. Run the VirtualBox boot check on Windows ([building.md](building.md)).
2. Finish M2 on both CPUs: extend `arch.h` for paging, then build PARAMA's own page
   tables with W^X and guard pages, then turn on the CPU protection features.

The Start screen already runs on a PC ([interface.md](interface.md)). The compositor and apps on PARAMA itself wait until isolated programs and messages
(M3 to M5) are real.
