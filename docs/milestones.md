# Milestones

What each step must do, and the test it must pass. See [status.md](status.md) for
which have passed.

M0 to M7 lead to the first demo. M8 adds the asset service, M9 is optional, and
M10 is the reliability gate for everything before it. M11 to M16 add the rest of the phone.

**Both CPUs.** From M2 on, a gate passes only when it passes on x86-64 and on
ARM64 in QEMU. Gates below use x86 terms; [hardware.md](hardware.md) gives the ARM64 equivalents. If
only one CPU has been tested, record that CPU as `PASS` and the other as `PLAN`.

No phone is needed before M14.

## M0 — Reproducible kernel build (first prerequisite)

**Implementation:** Clang C23 freestanding ELF, higher-half linker script,
Limine request table, pinned Limine v12.9.3 artifact in ISO packaging.

**Gate:** host compile `-Werror`, ELF checker verifies ELF64/x86-64, four
non-overlapping W^X load segments, valid entry and request markers. ISO creation
must pass in a fresh WSL Ubuntu environment; SHA mismatch aborts. No unpinned
network downloads. Store `build/parama.iso` checksum in build output.

## M1 — Kernel first light

**Implementation:** serial 115200 8N1, base-revision check, `HHDM` and
memory-map requests, early boot frame smoke test, initial framebuffer splash.

**Gate:** under VirtualBox 7.2 UEFI, `COM1` has ordered markers plus no fatal,
PNG screenshot shows **PARAMA OS / KERNEL BOOT / KERNEL ONLINE**, no unexpected
exceptions, deterministic repeated power-on/power-off 10 times. Verify at
320x200 and at one resolution >=800x600. Capture PNG and COM1 for each run.
`run_qemu_qa.sh --runs N --resolution WxH` provides controlled repetition and
mode selection for QEMU/OVMF; `run_qa.ps1` still runs one boot and needs the
same option before ten-run VirtualBox stability can be declared. OVMF offers no
mode below 640x480, and UEFI GOP firmware generally may not offer 320x200 either;
a mode the firmware cannot provide is recorded as unavailable, never as passed.

## M2 — Memory and exceptions

- Physical frame manager from normalized Limine map; frame allocate/free;
  no double free, never allocate non-usable/reserved types; zero all newly
  exposed memory; bitmaps/buddy or free lists with defined ownership.
- Kernel page tables independent from bootloader; temporary HHDM preserved,
  W^X, no user mappings of kernel; map/unmap, TLB invalidation; guard pages.
- GDT, IDT, TSS, IRQ and exception stubs. Print #PF CR2 + full saved context;
  recover/kill Ring 3 faults later; fatal kernel faults stop with diagnostics.

**Gate:** allocator random stress + exhaustion, hostile malformed memory maps,
allocation/free uniqueness, deliberate exception log verifies vector and
registers, no triple-fault/reboot; no interrupts enabled prematurely. The boot log lists which [security.md](security.md) CPU protection features (NX, WP, SMEP, SMAP, UMIP) are active.

## M3 — Scheduling and Ring 3

- Thread struct and CPU state; timer source/calibration and safe preemption.
- Address-space split, TSS `RSP0`, user transition, cooperative yield then
  preemption. Two independently mapped tasks with one task deliberately
  reading the other's private page.

**Gate:** bounded fairness, task isolation #PF without kernel crash, no shared
kernel stack, reliable idle path, 1000 context switches with register checks.

## M4 — Capabilities and IPC

- Typed per-process capability tables and rights checks, copy/attenuate,
  transfer, revoke and robust object lifetime.
- Bounded kernel endpoints, blocking send/recv, kernel wakeups/timeouts,
  atomic transferred capability delivery, no queue corruption on overflow.

**Gate:** malicious receiver and sender test matrix; stale handle denied,
forged and escalated rights denied, revoked grant inaccessible, data isolation,
service kill while message blocked, no leaks after 10k transfers.

## M5 — `init` bootstrap + ELF64 process runtime

- Boot module list and verified read-only init images (Limine modules).
- ELF64 loader and user heap/runtime (`libparama` C and C++23). Initial
  process gets only declared capabilities; no ambient root privilege.
- `init` is a **genuine Ring 3 ELF** launched by the kernel, not a kernel
  function; it supervises two other independent ELF processes.

**Gate:** ELF fuzz corpus invalid file rejects safely; stdlib minimum tests;
C++ global initialization when claimed; crash one child, `init` survives and
restart policy works; serial process PID/CR3 traces are corroborated with
address-space inspection.

## M6 — Driver services

- Kernel-brokered video framebuffer mapping and PS/2 input access to isolated
  driver tasks. IRQ notification capabilities and bounded event queues.
- No user-space hardware authority without capability; port permissions
  must be precisely scoped. Display/video protocol v1 defined.
- Touch: in QEMU, a virtio touch device. It uses DMA, so the next rule applies.
- The framebuffer and PS/2 drivers use no DMA. A DMA-capable driver is accepted
  as isolated only under [security.md](security.md)'s IOMMU rule; otherwise it is documented as trusted.

**Gate:** simulated touch/pointer/key events originate from VM-injected input,
driver tasks are in ring 3, killing input driver leaves kernel alive, and
invalid driver accesses cause only that driver to fail.

## M7 — Compositor and Start screen (first demo)

- Window/surface registry, software compositor, focus, clipping and damage
  tracking; the basic UI component toolkit starts here.
- `start` runs as an ordinary client of the compositor and shows live tiles.
- Two independent apps, opened from their tiles by touch or pointer.
- A tile is data the app hands over, so its app can sleep while the tile shows.

**Gate:** crash one app: the other app and Start keep running, and the crashed
app opens again from its tile. Screenshot image-content checks; an input test
changes a pixel region and the focused app; client buffer bounds enforced;
repeated open/close leaks no capabilities; killing the compositor triggers a
supervised clean restart; an idle Start screen does not redraw.

## M8 — Immutable asset server

- Hash-verified blob catalog and read-only named lookup protocol, backed by
  mapped initrd initially; no storage device dependence for Doom proof.
- Path/key normalization, size limits, hash agreement, denial of unauthorized
  or missing assets. Use persistent filesystem only in later milestones.

**Gate:** valid blob read, forged/mismatched hash and oversized blob rejected,
asset I/O does not require Ring 0 file parsing, client cannot write server
memory and service can restart.

## M9 — Isolated Doom (optional)

- Incorporate a properly licensed doomgeneric revision and document its
  source provenance. Include required runtime/file/memory/timing/input APIs;
  do not pretend DG_* hooks eliminate libc dependencies.
- `DG_Init` opens video, asset and input endpoints; `DG_DrawFrame` publishes a
  sequence-numbered ARGB8888 surface and damage notification; `DG_GetKey`
  reads input events; `DG_GetTicksMs` uses monotonic kernel time; `DG_SleepMs`
  uses scheduler blocking rather than a busy-spin.
- Prefer separately licensed Freedoom WAD for distributable CI and demos.
  Do not commit commercial DOOM1.WAD or unreviewed proprietary assets.

**Gate:** actual independently loaded user Doom executable; menu visible in
screenshot, successive frames advance, keyboard controls change gameplay,
WAD validated by the asset store, disabling Doom capability prevents unauthorized
read, quitting returns to the compositor, kernel remains alive.

## M10 — Production-direction reliability gate (not "production OS" claim)

**Gate:** 100 cold boots, 10k IPC operations under fault injection, repeatable
app start/exit, process leak checks, negative rights tests, service restart
and screenshot parity. No privileged escalation in tests. Persistent-storage,
network, USB, sound, accelerated graphics and hardening are **separate future
milestones**; do not call M10 a production-complete general-purpose OS.

## M11 — Desktop mode

- `desktop` is a second shell over the same compositor and the same processes.
  Each app has one layout that adapts: full screen on the phone, a window on a
  monitor.

**Gate:** connect and disconnect a second QEMU display 100 times with two apps
open; process IDs and unsaved app state survive; keyboard and mouse drive the
windows; the phone screen stays usable.

## M12 — Storage, networking and basic apps

- A user-space filesystem service on virtio block storage and a user-space
  network stack on virtio networking, each with its own capabilities.
- Settings, Files, Notes, Clock, Calculator and Photos. Settings only shows
  controls that work.

**Gate:** power cut during a save leaves the old file or the new one, never a
damaged one; killing the network service does not affect offline apps; each app
passes a real create, close, restart, reopen workflow.

## M13 — Linux layer

- See [compatibility.md](compatibility.md). Gates COMPAT-01 and COMPAT-02.

**Gate:** one unmodified Linux command-line program runs correctly on each CPU,
the system boots and M7 passes with `linux-layer` absent, and the layer's
process exits when its last program does.

## M14 — First phone

- iPhone 7, loaded over USB from a computer after every restart ([hardware.md](hardware.md)). Boot,
  screen and touch, then storage and Wi-Fi if practical. Can start once M5
  passes on ARM64.

**Gate:** 10 loads in a row reach the Start screen and accept touch; the phone
still starts iOS afterwards.

## M15 — Android apps and a browser

- See [compatibility.md](compatibility.md). Android's own runtime on `linux-layer`, then one simple
  open-source app in a PARAMA window, then wider support.
- A Chromium-based browser: decide here between a native port and running its
  Linux build on `linux-layer`, by which is easier to keep patched.

**Gate:** the app installs, opens, saves, closes and reopens in both shells
without access to files or devices it was not granted. The browser keeps its
sandbox on; a browser with the sandbox off does not pass.

## M16 — Phone calls

- Start with a USB modem on a PC, so no phone is needed. Then SIM handling, call
  audio, waking from sleep for an incoming call, and VoLTE for 4G-only networks.

**Gate:** place, receive and end calls on a real network, including an incoming
call while asleep, with the modem, network and call length recorded. Until this
is reliable, documentation must say PARAMA cannot be anyone's only phone, and
must not suggest that emergency calls work.
