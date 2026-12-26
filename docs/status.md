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
| M2 memory and exceptions | PASS | 2026-12-24, both CPUs, QEMU only. Frame manager with reclaim: host tests under AddressSanitizer and UndefinedBehaviorSanitizer (200,000 random allocations and frees, exhaustion, 20,000 random memory maps, 4 and 16 KB pages, overlapping and wrapping maps refused) and a self-test at every boot. The kernel runs on its own page tables, built by code with host tests for both entry formats: code read and run only, nothing else runnable, no writable alias of code, a gap under each stack, nothing for user programs; the protections the CPU has are turned on and logged. A fault-test kernel reads an unmapped address, writes its code (directly and through the direct map), runs its data, overflows its stack and reads a page it has just unmapped; the gate checks the address and the kind of every report, 10/10 boots of each per CPU; three clean builds give identical kernels, `8e291165…9d1357` (x86-64) and `36dd19fc…c89bb4` (ARM64). Removing the TLB flush, the guard pages or the read-only alias made the matching boot fail on both CPUs (checked once) | no VirtualBox or real hardware run |
| M3 kernel threading and Ring 3 | PLAN | none | context switch, privilege boundary, isolated tasks |
| M4 capabilities and IPC | PLAN | interface proposals only | security test matrix, transfer/revoke semantics |
| M5 ELF user loader and runtime | PLAN | none | independent ELF launched in ring 3 |
| M6 user-space device services | PLAN | none | framebuffer/input driver task isolation |
| M7 compositor and Start screen | CODE | The toolkit, the phone shell and six apps run in a window on a PC only: see [The interface on a PC](#the-interface-on-a-pc) | the compositor, `init` supervision, two isolated apps, touch and pointer input, all on PARAMA |
| M8 asset store | PLAN | none | read-only CONTENT service from application |
| M9 isolated Doom (optional) | PLAN | none | gameplay with input, WAD, frame changes |
| M10 crash/recovery | PLAN | none | fault containment and automated recovery |
| M11 desktop mode | CODE | The desktop shell shows the same running apps in windows, on a PC only (`desktop-test`) | a compositor and a monitor on PARAMA |
| M12 storage, network, basic apps | PLAN | none | six working apps, data survives a power cut |
| M13 Linux layer | PLAN | none | one unmodified Linux command-line program |
| M14 first phone | PLAN | none | boot, screen and touch on an iPhone 7 |
| M15 Android apps and browser | PLAN | none | one open-source Android app, one Chromium-based browser |
| M16 phone calls | PLAN | none | a call placed and received on a real network |
| ARM-00 ARM64 boot — QEMU `virt` | PASS | 2026-12-26, QEMU 8.2.2 + `QEMU_EFI.fd`, kernel `b2fef95a…31d8c7`: `run_qemu_qa.sh --arch arm64 --runs 10 --resolution 800x600 --resolution 640x480` → 50/50 cold boots: default, both resolutions, entry at EL2, and a fault-test kernel whose bad read is caught and described with every general register. Same serial and pixel checks as x86-64. With no device tree it still boots to the correct screen, without a log (checked once by hand) | No real ARM64 hardware has been tried |
| ARM64 from M2 on | PARTIAL | M2 passes on both CPUs in QEMU | every later gate on both CPUs ([hardware.md](hardware.md)) |

**Strict ban on status inflation.** A BIOS/UEFI splash is not a desktop;
painting directly from kernel is not a user-space graphics driver; running Doom
linked into the kernel is not a successful Doom user-process milestone. Logs alone
never prove graphics, user input, security isolation, or crash recovery.

## The interface on a PC

Recorded 2026-12-24 on a cloud x86-64 server (Ubuntu 24.04, Clang 18.1.3).
`bash tools/scripts/test_ui.sh` passes under AddressSanitizer and
UndefinedBehaviorSanitizer, including random grid changes and random touches on
both shells. CI runs it on x86-64 and ARM64. Nothing here runs on PARAMA itself,
and nothing has run on a phone or a touchscreen.

The screens follow the owner's design canvas: 13 phone screens at 390x844 and two
desktop screens at 1440x900. `parama-preview --boards` renders all 15, and they
were compared with the canvas by eye. Where they differ on purpose: the app list
and Start menu also list Browser, Music and Videos; the app list has a control to sort by name,
recent use or most used; the quick panel opens from the status bar and the open
apps from holding Back or a swipe; Settings can put the three buttons away; the desktop's Notes window has a "New note" button; and
`Tickets.pdf`, which one canvas screen shows and another does not, is left out.

| Item ([interface.md](interface.md)) | Proof |
|---|---|
| Tiles: four sizes, two faces taking turns, never all at once | `test_tiles_take_turns`, `test_design_layout` |
| Tile look says normal, new or stopped, not by colour alone | `test_tile_looks`, `test_stopped` |
| Tiles are bounded data and cannot draw outside their tile | `test_hostile_tile`, `test_tile_stays_inside` |
| Hold to edit, move, resize, unpin; no overlap, none lost | `test_edit`, `test_grid`, `test_monkey` |
| App list: letter headings, jump, type to search, hold to pin | `test_list`, `test_edit`, `test_drawer_order`, `test_search_ranking` |
| Sorting by name, recent use or most used; search finds settings and files | `test_drawer_order`, `test_search_everywhere` |
| Motion follows the finger, can be interrupted, and runs by the clock | `test_finger_tracking`, `test_interrupt`, `test_clock_not_frames` |
| Apps open from their tile; tiles tilt; the list slides | `test_app_motion`, `test_tilt`, `test_drawer_motion` |
| Reduce motion | `test_reduce_motion`, desktop `test_motion` |
| Back, Start and open apps by button and by swipe | `test_gestures`, `test_switcher` |
| Power and volume buttons (keys on a PC) | `test_side_buttons` |
| Four live wallpapers: time of day, shift, low frame rate, stop when hidden | `test_wallpaper`, `test_rest` |
| Lock screen, quick panel, open apps | `test_lock_screen`, `test_panel`, `test_switcher` |
| Desktop: windows, taskbar, Start menu, search | desktop `test_board`, `test_windows`, `test_menu` |
| One app, one process: switching shells never restarts it | desktop `test_one_instance`, `test_restart_shell`, `test_back_to_phone` |
| Keyboard, pointer, larger text, names for screen readers | `test_keyboard_focus`, `test_text_size`, desktop `test_keys`, `test_text_size` |
| Phone and Messages over a line the machine hands in; names only with contacts access | `comms-test`, `test_new_apps` |
| Calendar: months, events, today | `organiser-test` |
| Camera holds access only while allowed; a picture arrives in Photos | `organiser-test`, `test_new_apps` |
| Music plays WAV, goes on with the screen off, stops when closed or removed | `media-test`, `test_new_apps`, desktop `test_sound` |
| Videos plays uncompressed Y4M and pauses when not seen | `media-test`, `test_new_apps` |
| WAV and Y4M readers refuse damaged and oversized files | `media-test`, under the sanitizers |

What is not real:

- Tiles, messages, events, files, notes and photos are sample data. Nothing is
  stored: everything is lost when the program ends.
- **PARAMA cannot be anyone's only phone, and nothing here can make an emergency
  call.** There is no modem. Phone and Messages talk to a practice line that
  answers its own calls and replies to its own texts, and the screens say so.
- There is no camera. The Camera app sees a drawn test picture and says so.
- Sound comes out of the PC, through SDL. Music reads 16-bit WAV only and Videos
  reads YUV4MPEG2 only, without sound: there is no MP3, AAC or video codec.
- Wi-Fi, Bluetooth, flight mode, brightness and ringer volume change only what
  the interface shows. No radio or screen is driven. Nothing rings aloud.
- Android apps are only a label. There is no browser: the engine is still to be
  chosen ([milestones.md](milestones.md), M15).
- Text is not kerned or shaped (no HarfBuzz yet), so Hindi and similar scripts
  would not read correctly. No screen reader exists to read the names.
- Stopping the live wallpaper when the screen is off or in battery saver has code
  but no phone to show it saves power.

### Frame cost

Time to draw one frame, single-threaded, no graphics driver, lowest and highest
average of three runs of `start-test FONT --measure` on an idle machine, hardened
Release build.

| Scene | 390x844 | 780x1688 |
|---|---|---|
| Resting, still picture | 0.8 ms | 3.4 to 3.7 ms |
| Resting, live wallpaper | 1.3 to 2.2 ms | 5.6 to 7.8 ms |
| Scrolling | 1.5 to 1.7 ms | 9.0 to 9.4 ms |
| Opening an app | 1.8 to 1.9 ms | 7.2 to 8.3 ms |
| Camera viewfinder | 1.4 to 2.1 ms | 3.6 to 5.8 ms |
| Video playing | 0.7 to 0.8 ms | 2.3 to 4.3 ms |
| Music playing | 0.4 to 0.5 ms | 1.2 to 2.7 ms |
| A conversation | 0.2 ms | 0.6 to 1.3 ms |

The budgets are 2.5 ms and 12 ms. These are not phone figures, and they move with
the machine. The first four rows are from before the apps below them existed.
Measured again with those apps in, the same server gave medians of five runs from
0.9 to 2.4 ms and 4 to 12 ms for those four, with single runs up to 3.1 and 16 ms.
The build from before the apps, run turn about with it, spread as widely.

## Security on the PC build

What [security.md](security.md) asks for, as far as the interface on a PC can show
it. None of this protects one app from another: all apps and both shells are one
process.

| Rule | State | Proof or reason |
|---|---|---|
| Apps start with no access; a change takes effect at once | CODE, as a model | `policy-test`; the app access screens |
| A picker grants only the chosen photos | CODE, as a model | `policy-test`; no real picker service |
| The permissions page shows the last use | CODE | `policy-test` records it, `apps-test` sees the page change; uses are sample data |
| PIN pad in random order; wrong guesses are delayed | CODE | `policy-test`, `test_pin`. The delay is forgotten on restart: it needs stored state and a secure clock |
| A locked phone shows nothing on either screen | CODE | `test_lock_and_apps`, desktop `test_locked` |
| Warnings stop the build | CODE | `check_hardening.py` compiles a warning and expects failure |
| Stack protector, fortified copies, checked containers | CODE | `hardening-test` overflows each and expects the program to be killed |
| No executable heap or stack, no writable code | CODE | `hardening-test` tries all three; `check_hardening.py` reads the programs |
| Kernel W^X | PASS in QEMU | the boot gate writes to kernel code, directly and through the direct map, and runs kernel data: each is stopped. `check_elf.py` rejects a writable and executable segment |
| Kernel stacks cannot grow into other data | PASS in QEMU | the boot gate overflows the stack and the fault lands on the unmapped page under it |
| The kernel cannot use user memory by accident (SMEP, SMAP, UMIP, PAN) | CODE | turned on where the CPU has them and read back; there are no user programs to test them against |
| Kernel stack protector | PLAN | needs a per-CPU canary (M3) |
| Apps isolated from each other | PLAN | needs address spaces and capabilities (M3 to M5) |
| Clipboard only on paste | PLAN | there is no clipboard |
| Apps cannot draw over others or copy system prompts | PLAN | needs the compositor (M7) |
| Encrypted storage, restart when locked for long, USB off when locked | PLAN | needs storage, `init` and a USB driver |
| Verified boot, signed updates | PLAN | needs a phone that accepts our key |

## What the kernel does today

`kernel/main.c` is the Limine higher-half entry point. It first installs PARAMA's
own fault handlers, then checks the boot data, starts the serial console (COM1 at
115200 8N1 on x86-64, the PL011 port named by the device tree on ARM64) and reads
LIMINE's usable memory map. A boot allocator hands out the first frames, then the
frame manager takes over and proves it can allocate and free.

The kernel then builds its own page tables and moves onto them. Its code can be
read and run, its constants only read, and everything else read and written but
never run. The direct map holds the RAM and firmware regions of the memory map,
with the code and constants read only there too. Each of the two kernel stacks has
an unmapped page under it. Nothing is mapped in the lower half. It turns on NX,
WP, SMEP, SMAP and UMIP on x86-64, and WXN and PAN on ARM64, as far as the CPU has
them, and logs which. It refuses a CPU without NX, five level paging, and on
ARM64 anything but 48-bit addresses with 4 KiB pages.

Then it draws a diagnostic screen and halts. Everything specific to one CPU is
behind `kernel/include/parama/arch.h`. A CPU fault is reported once the serial
console is up, which on ARM64 needs a PL011 directly under the device tree root;
otherwise the kernel just halts. A serial port that faults when read or written is
dropped and the kernel carries on with the screen only; an access error that
hardware reports late, as an SError, is not caught.
Only `LIMINE_MEMMAP_USABLE` memory is ever allocated, and a map whose usable
memory overlaps another entry is refused. No interrupts are enabled, no Ring 3
process exists, and no bootloader-reclaimable memory is freed. Nothing yet
protects against speculative execution attacks or a device writing to memory.

Accepted boot serial messages: `[memory] Boot frame smoke test passed` and
`[memory] Frame manager self-test passed`, followed by
`[memory] Kernel page tables in use`,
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
2. Start M3 on both CPUs: a timer, two isolated programs and switching between them.

The interface already runs on a PC ([interface.md](interface.md)). The compositor and apps on PARAMA itself wait until isolated programs and messages
(M3 to M5) are real.
