# PARAMA OS — Authoritative Engineering Specification / AGENTS.md

**Status date:** 2026-12-23  
**Repository:** a mobile operating system on its own microkernel, at research stage  
**Target:** ARM64 and x86-64, both booting through UEFI and Limine with 4-level paging (§5.3)  
**Kernel:** C23, supervisor/ring 0  
**Services:** freestanding C++23, eventually unprivileged/ring 3  
**Primary dev host:** Windows 11 + WSL2 Ubuntu or Docker Desktop for compilation + VirtualBox native Windows QA  
**Alternative CI host:** Linux + OVMF/QEMU  
**License:** MIT for owned code, per-component license compliance for dependencies

> **Truth policy:** This document is the sole source of architectural plans,
> milestone statuses, completion criteria, and multi-agent instructions. README
> may describe how to build and run but must never contradict this file. The
> initial C23 kernel and boot allocator are *not* a complete microkernel.

---

## 0. Executable state and evidence (update with each merged milestone)

Legend: `PASS` means actually exercised and evidence retained; `CODE` means
implemented and host checks pass but hardware acceptance has not been executed;
`PLAN` means not implemented; `FAIL` means observed regression.

| Gate | State | Verified evidence | Still required |
|---|---|---|---|
| M0 source/toolchain | PASS | 2026-12-23, Ubuntu 24.04 (cloud container, not WSL), Clang/LLD 18.1.3: `build.sh` downloads Limine v12.9.3, SHA-256 verifies, ISO built with checksum printed; `check.sh` passes; three clean builds give identical kernel SHA-256 `1a47d916…f1deee` (x86-64) and `21d0e618…2b928a` (ARM64). First passed 2026-10-24 with kernel `5d38aa69…456ee` | Re-run on a WSL2 host to confirm the Windows path (no change expected) |
| M1 boot diagnostic — QEMU/OVMF | PASS | 2026-12-23, QEMU 8.2.2 + OVMF `OVMF_CODE_4M.fd`, kernel `1a47d916…f1deee`: `run_qemu_qa.sh --runs 10 --resolution 800x600 --resolution 640x480` → 30/30 cold boots; each has ordered COM1 markers, no fatal, granted mode equal to requested, PNG captured, and screen pixel-identical to a host render of `boot_display.c`; PNGs at 1280x800 and 640x480 manually reviewed (text reads correctly). CI runs the same gate and uploads `build/qa/qemu/` | — (320x200: OVMF offers no mode below 640x480; covered only by host unit test) |
| M1 boot diagnostic — VirtualBox 7.2 (primary) | CODE | Same kernel; `run_qa.ps1` updated for the renamed serial tags but not executed | `run_qa.ps1 -TargetMilestone BOOT` on Windows; repetition option in `run_qa.ps1`; 320x200 if the VirtualBox GOP offers it |
| M2 memory and exceptions | PLAN | Early monotonic frame source exists, but no fully managed PMM/IDT | fault tests, allocator reclaim, VMM and paging |
| M3 kernel threading and Ring 3 | PLAN | none | context switch, privilege boundary, isolated tasks |
| M4 capabilities and IPC | PLAN | interface proposals only | security test matrix, transfer/revoke semantics |
| M5 ELF user loader and runtime | PLAN | none | independent ELF launched in ring 3 |
| M6 user-space device services | PLAN | none | framebuffer/input driver task isolation |
| M7 compositor and Start screen | PLAN | none | `init` supervision, two isolated apps, touch and pointer input |
| M8 asset store | PLAN | none | read-only CONTENT service from application |
| M9 isolated Doom (optional) | PLAN | none | gameplay with input, WAD, frame changes |
| M10 crash/recovery | PLAN | none | fault containment and automated recovery |
| M11 desktop mode | PLAN | none | the same running apps in windows |
| M12 storage, network, basic apps | PLAN | none | six working apps, data survives a power cut |
| M13 Linux layer | PLAN | none | one unmodified Linux command-line program |
| M14 first phone | PLAN | none | boot, screen and touch on an iPhone 7 |
| M15 Android apps and browser | PLAN | none | one open-source Android app, one Chromium-based browser |
| M16 phone calls | PLAN | none | a call placed and received on a real network |
| ARM-00 ARM64 boot — QEMU `virt` | PASS | 2026-12-26, QEMU 8.2.2 + `QEMU_EFI.fd`, kernel `04102a41…0a0b6f`: `run_qemu_qa.sh --arch arm64 --runs 10 --resolution 800x600 --resolution 640x480` → 50/50 cold boots: default, both resolutions, entry at EL2, and a fault-test kernel whose bad read is caught and described. Same serial and pixel checks as x86-64. With no device tree it still boots to the correct screen, without a log (checked once by hand) | No real ARM64 hardware has been tried |
| ARM64 from M2 on | PLAN | none | every gate from M2 on both CPUs (§5.3) |

**Strict ban on status inflation.** A BIOS/UEFI splash is not a desktop;
painting directly from kernel is not a user-space graphics driver; running Doom
linked into the kernel is not a successful Doom user-process milestone. Logs alone
never prove graphics, user input, security isolation, or crash recovery.

### 0.1 What M1 currently does

`kernel/main.c` contains the actual Limine higher-half kernel entry, required
boot-data checks, serial messages (COM1 at 115200 8N1 on x86-64, the PL011 port
named by the device tree on ARM64), LIMINE usable memory-map
inspection, a monotonic 4 KiB frame allocation smoke test using HHDM, a direct
framebuffer diagnostic splash, and a deliberate halt. Everything specific to one
CPU is behind `kernel/include/parama/arch.h`. On ARM64 a CPU fault is caught, and
it is described only once the serial console is up, which needs a PL011 directly
under the device tree root; otherwise the kernel just halts. A port that faults
when read or written is dropped and the kernel carries on with the screen only;
an access error that hardware reports late, as an SError, is not caught. On x86-64
fault handling arrives with the IDT in M2. A
read-only bootloader-provided memory map is not a persistent allocator state;
only `LIMINE_MEMMAP_USABLE` regions may be allocated. No interrupts are enabled
in M1, no Ring 3 process exists, and no bootloader-reclaimable memory is freed.

Accepted M1 serial messages: `[memory] Boot frame smoke test passed`, followed by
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

---

## 1. Non-negotiable system architecture

### 1.1 Goal

PARAMA is a mobile operating system with a desktop mode (owner decision,
2026-12-23). The phone interface is a Start screen of live tiles; connected to
a monitor, the same running apps appear in windows. It targets ARM64 and x86-64.

It must ultimately support genuinely isolated user applications and
user-space services on its **own** kernel; it must not use a Linux kernel,
Linux host compositor, or compatibility shell disguised as a native OS.
Limine is only an external bootloader. Initial GUI support may be slow 2D
software rendering and PS/2 input; acceleration and general hardware support
come later and must not block basic correct isolation.

**Linux only if needed.** The base system contains no Linux kernel and no Linux
code, and must boot and be useful without either. Android and Linux programs run
through `linux-layer`, an optional user-space service started when such an app
opens and stopped afterwards (§5.2.1). A Linux-derived driver is a last resort,
runs alone in its own process, and needs a licence review first (§5.2).

### 1.2 Layering

```
UEFI firmware -> Limine v12.9.3 -> kernel (ring 0)
                                       |
      +--------------------------------+-----------------------------+
      | memory / interrupts / syscall ABI / scheduler / caps / IPC   |
      +--------------------------------+-----------------------------+
                                       |
           /---------------------------+----------------------\
          /                            |                       \
   init (supervisor)             drivers                    assets
     (ring 3)                 (video/input; ring 3)       (ring 3)
          |                            |                       |
          +----------> compositor <----------------------- apps
                     (ring 3)                       (ring 3)
```

A driver may access only explicitly mapped hardware resources and notification
channels created by the kernel. The kernel owns raw IRQ plumbing, I/O permission
policy, page tables, capability tables and process-address-space transitions.
Only `init` receives the initial capability graph delegated by the kernel. The
kernel must not hide service-specific behaviors in permanent ring 0 code.

### 1.3 Names and bounded responsibilities

Each part is named after what it does. The "Formerly" column decodes the
codenames used in commits, PRs and logs before 2026-12-23; do not use them in
new work. PARAMA itself is always written in capitals.

| Name | Formerly | Where | Allowed responsibilities | Explicitly not responsible for |
|---|---|---|---|---|
| PARAMA | — | project | release, cross-toolchain, policy | pretending to be a runnable subsystem |
| `kernel` | BRAHMA | ring 0 | trap entry, protected address spaces, minimal object kernel | UI, file semantics, Doom engine |
| `scheduler` | KĀLA | kernel core | thread scheduling, timers, sleep/wakeup, CPU-local queues | application event loops |
| `memory` | BHŪMI | kernel core | PMM, kernel VMM, mapping checks, per-task address spaces | user heap policy |
| `capabilities` | DHARMA | kernel core | typed objects, rights, handle tables, revoke/transfer | global service name discovery |
| `ipc` | VĀYU | kernel core, libparama | IPC endpoints, blocking notifications, shared-memory mapping | pretending a ring buffer alone provides isolation |
| `arch/x86_64` | VAJRA | kernel | GDT/TSS, IDT, exception handling, IRQ dispatch, syscall entry | C++ service callbacks in ring 0 |
| `arch/arm64` | — | kernel | exception vectors, page tables, interrupt controller, timer, syscall entry | the same; also any policy that differs from x86-64 |
| `drivers` | VISHWAKARMA | services | hardware/resource-specific user-space drivers | arbitrary physical map access |
| `init` | GARUDA | service | initial process supervision, restarts, capability handoff | direct kernel-object modification |
| `assets` | CHITRAGUPTA | service | immutable asset store, optional later persistence | unmediated kernel storage parsing |
| `app-policy` | KAVACHA | service/lib | app policy, manifest and isolated launch requests | substitute for kernel enforcement |
| `compositor` | SURYA | service | window surfaces, composition, focus, event routing | direct unmanaged PCI or port I/O |
| `start` | — | shell | Start screen, live tiles, app switching on a phone | drawing other apps' content, special kernel rights |
| `desktop` | — | shell | windows, taskbar and launcher when a monitor is connected | restarting or duplicating running apps |
| `linux-layer` | — | optional service | answering Linux system calls for Android and Linux programs | being required to boot, any ambient device or file access |
| `doom` | YAMA | app | doomgeneric port and game event loop | ring 0 or linker-integrated rendering |
| process | JĪVA | concept | user process/task entity | a separate daemon without code |

---

## 2. Target ABIs, security boundaries and interface proposals

**All designs in this section are _proposed interfaces_, not existing code.**
Before M3/M4 implementation, freeze a `PARAMA_ABI_VERSION=1` shared public
header in `include/parama/abi/`, write both positive and negative tests, then
make all services consume it. ABI changes after freeze require versioning and
compatibility tests; never silently rename existing opcodes.

### 2.1 Process and thread design

- Each user process has a distinct CR3 root, user virtual address space,
  non-executable stack, bounded initial capability table and at least one
  Ring 3 thread. No user mappings may contain kernel secrets.
- x86-64 initial mode: single-core, 4-level page tables; no dependence on
  identity mapping. SMP comes only after uniprocessor is proven correct.
- The arch layer owns GDT, TSS with valid `RSP0`, IDT with fault handlers and IRQ vectors,
  `syscall` entry (or documented `int 0x80` for initial bootstrap). Never use
  `sysret` without canonical-address handling; fall back to a safe `iretq` path.
- A kernel trap frame records callee-saved register state, general registers,
  CS/SS/RFLAGS/RIP/RSP and error code where applicable. x86 exceptions that
  push an error code must not be decoded like exceptions that do not.
- The scheduler initially uses preemptive round-robin with a bounded tick, later
  priority/wakeup-based work stealing; tickless mode is an optimization, not
  an M2 prerequisite. Prove blocking does not spin indefinitely.
- Kernel memory management must check alignments, overflow, user/kernel
  boundaries and execute/write protections. Do not enable interrupts until
  the arch layer has a working IDT and safe kernel stacks.

### 2.2 Capability model

- Capabilities are unforgeable **within the threat model** by keeping object
  pointers and metadata inside protected kernel memory. The API exposes
  per-process opaque 64-bit handles, proposed encoding `(generation << 32) |
  slot_index` (neither field is a global object identifier).
- Every table slot has `{object, type, rights, generation, parent/revoke link}`.
  Object lifetime uses refcount/ownership, and stale generation cannot resolve.
- Permissions must be explicit and minimal: e.g. `READ`, `WRITE`, `MAP`,
  `SEND`, `RECEIVE`, `GRANT`, `CONTROL`, `IRQ_WAIT`, `PORT_IO`. Arbitrary
  combinations are invalid for incompatible object types.
- The kernel validates rights on each syscall; client libraries cannot bypass
  checks. `TRANSFER` creates a descendant capability with a subset of rights.
  Explicit revoke removes descendants before reuse; no ambient root handle.
- Provisioning physical MMIO/PIO or IRQ authority must require a privileged
  boot capability; never allow users to guess physical addresses and map them.
- Document in tests: forged handle, wrong type, stale handle, grant escalation,
  double revoke, transfer race, process crash during transfer, cross-process
  resource exhaustion and refcount underflow.

### 2.3 IPC

- **First implementation:** bounded kernel-mediated synchronous messages with
  explicit endpoint capabilities, payload cap and timeouts. Do not attempt
  zero-copy until M4 core IPC semantics pass.
- Proposed IPC header (little endian on x86-64):
  `version:u16, opcode:u16, flags:u32, request_id:u64, payload_bytes:u32,
  handle_count:u16, reserved:u16`. Keep fixed 24-byte header, 8-byte alignment.
- Max inline payload initially 4 KiB; handle transfers bounded to 8 per
  message. Kernel validates all buffers and capabilities before commit and
  provides all-or-nothing transfer, never partial-capability leaks.
- Messages are transport envelopes; services must version and validate their
  payload schemas and reject unexpected opcodes/lengths.
- Large data (framebuffer, asset data) uses separately allocated shareable
  VM objects. Map only through explicit capabilities with least privilege.
  IPC notification carries buffer handle, frame sequence and damage region.
  Do not assume "zero-copy" means CPU/cache coherence is automatic.
- Ring-buffer fast path later needs producer/consumer indices, memory ordering,
  overflow handling, wraparound, reclamation and a kernel wake mechanism.

### 2.4 Proposed syscall ABI v1 (not implemented)

x86-64 `syscall` proposal: `RAX` opcode, `RDI, RSI, RDX, R10, R8, R9` args,
return `RAX` signed status/value (negative error). `RCX` and `R11` clobbered;
all other clobbers explicitly documented. Kernel must validate canonical user
pointers, lengths, permissions and page fault recoverability. Never directly
trust a pointer from Ring 3, including a pointer inside a supposedly mapped
shared buffer. The tentative syscall set for architectural planning:

| ID | Operation | Essential checks |
|---|---|---|
| 0 | ABI_QUERY | supported version/capabilities |
| 1 | TASK_EXIT | release handles, wakes supervisor |
| 2 | THREAD_YIELD | scheduler ready queue |
| 3 | THREAD_SLEEP_UNTIL | monotonic deadline, overflow |
| 4 | CAP_CLONE_RESTRICT | rights attenuation, generation |
| 5 | CAP_REVOKE | descendants, races, refcounts |
| 6 | ENDPOINT_CREATE | quota, initial rights |
| 7 | IPC_SEND | bounds, receiver, rights, timeout |
| 8 | IPC_RECV | bounds, message schema neutrality |
| 9 | VM_OBJECT_CREATE | page quota, zero-init |
| 10 | VM_MAP | alignment, W^X, user permissions |
| 11 | VM_UNMAP | owner/rights, TLB invalidation |
| 12 | TASK_SPAWN | image provenance, cap manifest |
| 13 | IRQ_WAIT | IRQ capability, acknowledgement |

Opaque capability rights must be enforced regardless of application manifest.
IO/MMIO access is never implicit in `TASK_SPAWN`. Boot-time driver/resource
provisioning can use internal kernel calls, not ambient syscalls.

### 2.5 Runtime and ELF loader

- User-space ELF64 ET_EXEC initially; ET_DYN/ASLR later. Loader validates
  ELF magic/machine/segment offsets, integer overflow, file bounds,
  W^X, entrypoint executable mapping and stack guard pages.
- Accept only explicitly supported relocation classes; do not `memcpy()` an
  untrusted ELF into kernel mappings. Load from verified Limine modules initially;
  the asset store evolves into a service after usable user-space IPC exists.
- `libparama` in freestanding C supplies syscall stubs, `memcpy/memset`,
  basic allocator, monotonic time and bounded IPC. A tiny C++23 runtime adds
  placement new, `new/delete` where supported, constructor initialization,
  panic and `UniqueCap<T>` RAII; no exceptions/RTTI until intentionally added.
- Avoid claiming that doomgeneric runs with only five hooks: it also depends
  on engine support, memory and file I/O. The five DG_* callbacks are a
  **porting API**, not the entire libc/OS contract.

### 2.6 Memory and graphics ownership

- Limine framebuffer is initially used *only* by the kernel for early diagnostics.
- A display driver later obtains a framebuffer/MMIO capability from `init` and
  serves a surface-present protocol; the compositor owns window layout and composition.
  An app only writes to its granted surface and sends damage notifications.
- Pixel ABI must specify width/height/pitch, format (ARGB8888 initially),
  coordinate origin, 64-bit overflow checks and explicit frame sequencing.
- Display protocol becomes shared only after M6 device service and the M7 compositor
  exist. Tests must check no out-of-bounds writes, window stacking, input focus,
  pointer clipping, event queue overflow and rendering while a client crashes.
- USB, GPU acceleration and more than one external monitor are post-M10 work.

### 2.7 Hardening, DMA isolation and memory-safety baseline (2027 review)

**Proposed requirements, recorded 2026-10-25. Each applies at the milestone named, and none of them is implemented yet.** They exist because a microkernel's isolation claims are only as strong as the CPU features, DMA confinement and parser safety beneath them.

- **CPU protection features (M2/M3):** enable NX, CR0.WP, SMEP, SMAP and UMIP when the CPU reports them. With SMAP on, user-memory access happens only inside explicit copy-in/copy-out helpers that use `stac`/`clac`. Log at boot which features are active. A missing feature is recorded, never assumed.
- **Speculative-execution side channels (before any isolation claim on real hardware):** the higher-half kernel is mapped in every user address space (§2.1), so on CPUs affected by Meltdown, user code could read kernel memory. Read `IA32_ARCH_CAPABILITIES`. If the CPU lacks `RDCL_NO`, use separate user and kernel page tables (KPTI-style) or label the isolation claim as not holding on that CPU. Choose and document Spectre v1/v2 mitigations (retpoline or eIBRS/IBRS, plus `lfence` and bounds masking on user-controlled indices) before M10.
- **Control-flow protection (post-M5 goal):** evaluate Intel CET, meaning kernel IBT through `-fcf-protection=branch` and `ENDBR`, and user-mode shadow stacks once the context-switch path saves CET state. Until then, record the absence.
- **Compiler hardening:** the kernel currently builds with `-fno-stack-protector`, which is acceptable for M1. Once the kernel has a per-CPU canary source (M3), switch to a stack protector, and evaluate `-ftrivial-auto-var-init=zero`. Ring-3 runtimes get the stack protector from their first release.
- **DMA isolation (required before any DMA-capable user-space driver):** a ring-3 driver that can program a DMA-capable device (virtio, NVMe, xHCI, network, GPU) can read and write any physical memory unless an IOMMU confines the device. Such a driver therefore needs its own IOMMU domain (Intel VT-d or AMD-Vi, discovered through the ACPI DMAR/IVRS tables), mapping only buffers it was granted through capabilities. Without a working IOMMU the driver is **trusted**, and the documentation must say so. M6's framebuffer and PS/2 services need no DMA, so this does not block M6. QEMU can emulate an Intel IOMMU (`-device intel-iommu`); VirtualBox's IOMMU emulation must be verified before it is relied on.
- **Memory safety for C23/C++23:** parsers of untrusted input (the ELF loader, IPC payload validation, capability-table operations, future filesystem and asset parsing) get host-side fuzz harnesses (libFuzzer or equivalent) run with AddressSanitizer and UndefinedBehaviorSanitizer, plus negative tests in the existing M2–M5 gates. **Owner decision (2026-10-25): no Rust.** The kernel stays C23 and services stay C++23. Memory safety comes from the fuzzing and sanitizer rules here, the compiler hardening above, RAII capability wrappers (`UniqueCap<T>`), bounds-checked views (`std::span` with checked access in services) and the capability isolation itself.
- **Secure and measured boot (post-M10 research):** UEFI Secure Boot through a signed loader chain, and TPM 2.0 measured boot of the kernel and its init modules. VirtualBox 7 and QEMU with OVMF/swtpm can emulate both for testing. No trust claim is made until the chain is verified.

---

## 3. Coding, build, quality and repository contracts

### 3.1 Compiler and ABI rules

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
name each part after what it does (§1.3). This avoids Windows shell/path
portability failures, and nobody needs a glossary to read a boot log.

### 3.2 Folder ownership

```text
PARAMA/
  AGENTS.md                        authoritative docs and state
  README.md                        installation/build quickstart
  CMakeLists.txt                   top-level kernel target
  boot/                            Limine config, future init modules
  toolchain/                       deterministic architecture toolchain
  third_party/                     vendored interfaces with license notices
  kernel/
    arch/x86_64/                  COM1, halt, linker script; IDT, traps, syscalls planned
    arch/arm64/                   entry, fault report, PL011, linker script
    core/console/                 text output shared by both CPUs
    core/devicetree/              finds the serial port in a device tree
    core/memory/                  PMM/VMM (boot allocator currently)
    core/scheduler/               planned scheduler
    core/capabilities/            planned capability management
    core/ipc/                     planned kernel IPC
    core/display/                 M1 diagnostic framebuffer only
    include/parama/               kernel-owned public internal headers
  include/parama/abi/              planned frozen cross-process ABI
  lib/libparama/                   planned Ring 3 runtime library
  services/init/                   planned init/supervisor
  services/drivers/                planned user-space hardware services
  services/assets/                 planned asset store
  services/compositor/             planned compositor
  services/app-policy/             planned launcher/policy
  services/linux-layer/            planned, optional: Linux system calls
  shells/start/                    planned phone Start screen
  shells/desktop/                  planned desktop mode
  apps/doom/                       planned Doom port
  tools/tests/                     host unit tests and ELF checks
  tools/scripts/                   ISO build, host unit tests, VM QA
  .github/workflows/              build + emulator CI
```

Directories marked `planned` are deliberately not fake-populated in M1. Add
only when an independently buildable target and corresponding test exist.

### 3.3 Windows build policy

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

### 3.4 Agent review checklist for every PR

1. Declare milestone and subsystem ownership; include a one-paragraph
   behavioral contract and failure cases before coding.
2. Implement the smallest vertical slice that proves that contract. No placeholder
   success logs, fake screenshots, unconnected declarations or dead stubs.
3. Run the cross-target kernel build with warnings treated as errors; no
   accidental libc or host linker startup. Run `bash tools/scripts/check.sh`.
4. For boot/runtime changes, run `pwsh .../run_qa.ps1 -TargetMilestone BOOT`
   on Windows VirtualBox (or QEMU/OVMF CI with explicit environment labeling).
5. Inspect full COM1, screenshot where applicable, kernel faults. A COM1 text
   milestone is NOT equivalent to graphics or event-input verification.
6. Add negative tests: invalid pointers, malformed IPC, deliberately thrown
   #PF/#GP, OOM, concurrent handle transfer, service crash as relevant.
7. Update the status table in Section 0 with *actual executed* tests and
   evidence references. Report unverified steps explicitly.
8. No merge with failing checks; no success labels for simulation-only tests.

### 3.5 Agent concurrency rules

Parallel agents work on atomic files/directories with one integration owner.
No independent agent may simultaneously edit global linker/CMake/AGENTS ABI
without the integration owner's approval. Assign work packages such as:

| Agent | Ownership slice | Required output |
|---|---|---|
| A: Build/CI | `tools/`, `.github/`, `toolchain/` | reproducible build, fixed SHA, VM gates |
| B: Memory | `kernel/core/memory/` | alloc/free, guards, self-tests |
| C: Arch/traps | `kernel/arch/` | trap frame, exception unit/integration tests |
| D: ABI | `include/parama/abi/` | layout static asserts, error and rights model |
| E: Scheduler | `kernel/core/scheduler/` | scheduler queue tests after trap contract frozen |
| F: Runtime | `lib/libparama/` | user startup and clean ELF once ABI frozen |
| G: User services | `services/` | separate targets, only after runtime/IPC gates |
| H: Shells/apps | `apps/`, `shells/`, `services/compositor/` | only after graph/asset/input protocols frozen |
| Integrator | `AGENTS.md`, root build and linker changes | review, merge, end-to-end VM proof |

Do not split across permanent git branches as a substitute for component
ownership. Use short-lived PRs/branches and integrate to main. If a contract
is unresolved, write the tests and request a review; do not have multiple
agents invent incompatible headers.

---

## 4. Milestones and acceptance gates

M0 to M7 lead to the first demo. M8 adds the asset service, M9 is optional, and
M10 is the reliability gate for everything before it. M11 to M16 add the rest of the phone.

**Both CPUs.** From M2 on, a gate passes only when it passes on x86-64 and on
ARM64 in QEMU. Gates below use x86 terms; §5.3 gives the ARM64 equivalents. If
only one CPU has been tested, record that CPU as `PASS` and the other as `PLAN`.

No phone is needed before M14.

### M0 — Reproducible kernel build (first prerequisite)

**Implementation:** Clang C23 freestanding ELF, higher-half linker script,
Limine request table, pinned Limine v12.9.3 artifact in ISO packaging.

**Gate:** host compile `-Werror`, ELF checker verifies ELF64/x86-64, four
non-overlapping W^X load segments, valid entry and request markers. ISO creation
must pass in a fresh WSL Ubuntu environment; SHA mismatch aborts. No unpinned
network downloads. Store `build/parama.iso` checksum in build output.

### M1 — Kernel first light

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

### M2 — Memory and exceptions

- Physical frame manager from normalized Limine map; frame allocate/free;
  no double free, never allocate non-usable/reserved types; zero all newly
  exposed memory; bitmaps/buddy or free lists with defined ownership.
- Kernel page tables independent from bootloader; temporary HHDM preserved,
  W^X, no user mappings of kernel; map/unmap, TLB invalidation; guard pages.
- GDT, IDT, TSS, IRQ and exception stubs. Print #PF CR2 + full saved context;
  recover/kill Ring 3 faults later; fatal kernel faults stop with diagnostics.

**Gate:** allocator random stress + exhaustion, hostile malformed memory maps,
allocation/free uniqueness, deliberate exception log verifies vector and
registers, no triple-fault/reboot; no interrupts enabled prematurely. The boot log lists which §2.7 CPU protection features (NX, WP, SMEP, SMAP, UMIP) are active.

### M3 — Scheduling and Ring 3

- Thread struct and CPU state; timer source/calibration and safe preemption.
- Address-space split, TSS `RSP0`, user transition, cooperative yield then
  preemption. Two independently mapped tasks with one task deliberately
  reading the other's private page.

**Gate:** bounded fairness, task isolation #PF without kernel crash, no shared
kernel stack, reliable idle path, 1000 context switches with register checks.

### M4 — Capabilities and IPC

- Typed per-process capability tables and rights checks, copy/attenuate,
  transfer, revoke and robust object lifetime.
- Bounded kernel endpoints, blocking send/recv, kernel wakeups/timeouts,
  atomic transferred capability delivery, no queue corruption on overflow.

**Gate:** malicious receiver and sender test matrix; stale handle denied,
forged and escalated rights denied, revoked grant inaccessible, data isolation,
service kill while message blocked, no leaks after 10k transfers.

### M5 — `init` bootstrap + ELF64 process runtime

- Boot module list and verified read-only init images (Limine modules).
- ELF64 loader and user heap/runtime (`libparama` C and C++23). Initial
  process gets only declared capabilities; no ambient root privilege.
- `init` is a **genuine Ring 3 ELF** launched by the kernel, not a kernel
  function; it supervises two other independent ELF processes.

**Gate:** ELF fuzz corpus invalid file rejects safely; stdlib minimum tests;
C++ global initialization when claimed; crash one child, `init` survives and
restart policy works; serial process PID/CR3 traces are corroborated with
address-space inspection.

### M6 — Driver services

- Kernel-brokered video framebuffer mapping and PS/2 input access to isolated
  driver tasks. IRQ notification capabilities and bounded event queues.
- No user-space hardware authority without capability; port permissions
  must be precisely scoped. Display/video protocol v1 defined.
- Touch: in QEMU, a virtio touch device. It uses DMA, so the next rule applies.
- The framebuffer and PS/2 drivers use no DMA. A DMA-capable driver is accepted
  as isolated only under §2.7's IOMMU rule; otherwise it is documented as trusted.

**Gate:** simulated touch/pointer/key events originate from VM-injected input,
driver tasks are in ring 3, killing input driver leaves kernel alive, and
invalid driver accesses cause only that driver to fail.

### M7 — Compositor and Start screen (first demo)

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

### M8 — Immutable asset server

- Hash-verified blob catalog and read-only named lookup protocol, backed by
  mapped initrd initially; no storage device dependence for Doom proof.
- Path/key normalization, size limits, hash agreement, denial of unauthorized
  or missing assets. Use persistent filesystem only in later milestones.

**Gate:** valid blob read, forged/mismatched hash and oversized blob rejected,
asset I/O does not require Ring 0 file parsing, client cannot write server
memory and service can restart.

### M9 — Isolated Doom (optional)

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

### M10 — Production-direction reliability gate (not "production OS" claim)

**Gate:** 100 cold boots, 10k IPC operations under fault injection, repeatable
app start/exit, process leak checks, negative rights tests, service restart
and screenshot parity. No privileged escalation in tests. Persistent-storage,
network, USB, sound, accelerated graphics and hardening are **separate future
milestones**; do not call M10 a production-complete general-purpose OS.

### M11 — Desktop mode

- `desktop` is a second shell over the same compositor and the same processes.
  Each app has one layout that adapts: full screen on the phone, a window on a
  monitor.

**Gate:** connect and disconnect a second QEMU display 100 times with two apps
open; process IDs and unsaved app state survive; keyboard and mouse drive the
windows; the phone screen stays usable.

### M12 — Storage, networking and basic apps

- A user-space filesystem service on virtio block storage and a user-space
  network stack on virtio networking, each with its own capabilities.
- Settings, Files, Notes, Clock, Calculator and Photos. Settings only shows
  controls that work.

**Gate:** power cut during a save leaves the old file or the new one, never a
damaged one; killing the network service does not affect offline apps; each app
passes a real create, close, restart, reopen workflow.

### M13 — Linux layer

- See §5.2.1. Gates COMPAT-01 and COMPAT-02.

**Gate:** one unmodified Linux command-line program runs correctly on each CPU,
the system boots and M7 passes with `linux-layer` absent, and the layer's
process exits when its last program does.

### M14 — First phone

- iPhone 7, loaded over USB from a computer after every restart (§5.3). Boot,
  screen and touch, then storage and Wi-Fi if practical. Can start once M5
  passes on ARM64.

**Gate:** 10 loads in a row reach the Start screen and accept touch; the phone
still starts iOS afterwards.

### M15 — Android apps and a browser

- See §5.2.2. Android's own runtime on `linux-layer`, then one simple
  open-source app in a PARAMA window, then wider support.
- A Chromium-based browser: decide here between a native port and running its
  Linux build on `linux-layer`, by which is easier to keep patched.

**Gate:** the app installs, opens, saves, closes and reopens in both shells
without access to files or devices it was not granted. The browser keeps its
sandbox on; a browser with the sandbox off does not pass.

### M16 — Phone calls

- Start with a USB modem on a PC, so no phone is needed. Then SIM handling, call
  audio, waking from sleep for an incoming call, and VoLTE for 4G-only networks.

**Gate:** place, receive and end calls on a real network, including an incoming
call while asleep, with the modem, network and call length recorded. Until this
is reliable, documentation must say PARAMA cannot be anyone's only phone, and
must not suggest that emergency calls work.

---

## 5. Visual quality and future platform direction

After M7, implement a reusable primitive/component library before first-party
apps. Both shells and all apps use one theme/layout/component contract
instead of many incompatible hardcoded widgets. The first apps are the six in
M12. Notifications, a terminal, a task monitor and screenshots come after them.
Only expose controls that work against real system services. HDR, VRR,
accelerated compositing, USB, Wi-Fi, hardware compatibility, suspend/resume,
accessibility, localization, software installation and secure updates are
later foundational work, not decorative checkboxes.

Hardware scope is **QEMU on both CPUs, plus VirtualBox for x86-64**. Real PCs need firmware,
ACPI/APIC/IOMMU support, PCI enumeration and drivers, plus safety/recovery
strategies. Never encourage installing this unfinished kernel onto a primary
disk, erasing partitions or changing Secure Boot settings for the experiment.

### 5.1 Phone and desktop interface

**Status: PLAN.** Nothing here exists yet.

- **Look:** Windows Phone 8 in spirit: live tiles, large type, black background,
  content before decoration. Use original icons and an openly licensed font. Do
  not copy Microsoft's icons, fonts, sounds, names or screens.
- **One compositor, two shells.** The compositor owns display, input routing and
  focus. `start` and `desktop` are ordinary clients with no special kernel
  rights, and either can restart without closing apps.
- **One app, one process, one adaptive layout.** Switching between phone and
  desktop mode resizes an app. It never restarts it or opens a second copy.
- **Tiles are data.** An app gives `start` a small, bounded description to draw.
  Tile content cannot run code or draw outside its tile.
- **Input:** touch, pointer and keyboard all work in both shells. Text can be
  enlarged, and nothing depends on colour alone.

**SLOPOS is a separate project** (owner decision, 2026-12-23).
[SLOPOS](https://github.com/palaashatri/rust-slopos) stays a Linux desktop. It is
no longer PARAMA's planned desktop, and PARAMA takes no themes, icons, toolkit or
apps from it. This retires the former PRM-SLOPOS-01 to -04 gates. SLOPOS's and
Loom's own documents may still point to them until they are updated.

### 5.2 Driver portability, Windows compatibility and evidence discipline

**Engineering rule effective now; compatibility features are FUTURE / NOT IMPLEMENTED.** The Windows-runtime approach explored by projects such as [Raven](https://useraven.org/news/introducing-raven/) is inspiration for separating execution personalities from host services, **not** a native PARAMA port, a Raven dependency, or approval to divert work from M0/M1. The executable evidence, ABI contracts, capability boundaries and M0–M10 gates remain authoritative.

**Reuse tested foundations where sound; don't equate Linux source with portable drivers.**

- Before authoring a kernel subsystem, graphics driver, runtime, parser, OS abstraction or full protocol implementation, compare existing upstream implementations, exact versions, platform assumptions, licenses and long-term maintenance. Define a **minimal versioned abstraction** and an actual failing use case before choosing to rewrite. A reuse decision must survive security, determinism and the C23 kernel/C++23 user-service boundary; third-party reuse does not excuse unverified behavior.
- Linux DRM/KMS/Mesa and Intel/AMD/NVIDIA driver research is relevant, but Linux drivers depend on kernel-specific memory allocators, DMA/IOMMU, interrupts, synchronization, worker queues, power management, GEM/TTM, firmware and driver-model contracts. **Source access does not make them drop-in drivers for PARAMA.** Prefer a native driver. A Linux-derived one is allowed only when it is the only realistic choice (Wi-Fi and GPU are the likely cases), alone in its own process, after its licence obligations are reviewed. First verify software framebuffer → VirtIO GPU and the compositor's client protocol in QEMU/VirtualBox; only then design a versioned compatibility or adapter strategy for one selected hardware family, with hardware/firmware-specific proof. Keep user-mode drivers in `services/drivers/` and hardware rights behind kernel capabilities. Evaluate permissive/compatible code and fully document any GPL-derived driver obligation.
- Wine/Proton, Raven or another PE/Windows-API runtime might inform a **future user-space Windows personality**: PE image loading, Windows user-mode APIs, objects/handles, processes/threads, registry/filesystem and graphics translation behind capability-checked PARAMA service adapters. No Windows emulation logic belongs in the kernel merely to run applications. PARAMA must independently implement required process/VM/IPC/runtime/filesystem/graphics facilities, and its security architecture must not be bypassed to satisfy Win32 compatibility.
- Define **separate compatibility gates** for minimal PE loader, basic console GUI, install/uninstall and persistence, window interaction, real graphics API use, and full real-world application workflows. A loaded executable, framebuffer splash or DLL symbol resolving does not prove Windows compatibility, GPU acceleration or game support. Raven's host dependencies must be ported or replaced, never assumed available.
- For any upstream component: retain the exact source commit/hash, documented license for every relevant component, firmware/microcode license and provenance, redistribution obligations, update owner and negative test cases. MIT applies to PARAMA's authored code only; do not label a combined GPL-derived kernel/runtime binary MIT without an explicit reviewed licensing decision.

**Experimental evidence contract, even for early boot milestones:**

| Gate class | Minimum defensible evidence |
|---|---|
| Build | Pinned toolchain/bootloader, reproducible binary hashes, ELF/ABI validation, source SHA and full failure logs |
| Kernel correctness | Fault injection, invalid capability/IPC inputs, memory safety invariants, process isolation, revocation, resource cleanup and controlled service restart when that functionality exists |
| Graphical client | Real independent user process, actual input→surface→frame change in an isolated VM; focus, lifecycle, keyboard, multi-window and permission-denied tests |
| Driver/hardware | Emulator model/firmware, real device IDs, IOMMU/DMA/interrupt behavior, API compatibility, driver version and separate hardware QA; emulator screenshots do **not** establish physical GPU support |
| Windows runtime (future) | Per-runtime and application version: install, launch, UI interaction, persistence, relaunch, rollback/uninstall, negative cases, exact unsupported APIs and truthful per-stage results |
| Benchmark | Exact build/hardware/VM configuration, fixed workload, multiple trials, median/tail latency, boot timing, throughput, resource use, faults/crashes and side-by-side baseline under matched conditions |

- Compare systems only with matching capabilities and workload. Faster launch of a tiny partial implementation cannot demonstrate superiority to Wine or a full Windows runtime. Preserve test failures and explicitly label `NOT_RUN`, `BLOCKED` or `PARTIAL` rather than declaring completion through test stubs or unconditional serial messages.
- AI agents implement bounded approved interfaces and independently tested invariants; do not let a generated code plan redefine kernel architecture. Each PR includes scope/non-goals, reused dependency evaluation, ABI/security/license impact, reproducible commands, artifacts and hashes, negative cases, failure traces and unmet acceptance gates. Integrator retains single-source truth ownership under §§0/3/6. Production/hardware/Windows/Android promises require actual evidence, not speculative architecture prose.

### 5.2.1 The Linux layer

**Status: PLAN (M13).** `linux-layer` is an optional user-space service that
answers Linux system calls, so unmodified Linux programs can run without a Linux
kernel. It is written for PARAMA; it does not contain Linux.

References, none of them imported: [Starnix](https://fuchsia.dev/docs/contribute/governance/rfcs/0082_starnix)
does this on Fuchsia, and [Vinix](https://vinix-os.org/) runs selected Alpine
programs on its own kernel. Neither is evidence about PARAMA.

**Approaches considered**

| Approach | For | Against |
|---|---|---|
| **Linux layer (chosen)** | no Linux kernel; fits a microkernel; needs no hypervisor mode | very large, so Android apps arrive late |
| Android in a small virtual machine (fallback) | real Android, less work | ships a Linux kernel, uses more memory, needs hypervisor mode, which many phones lock |
| Reimplementing Android's APIs | lightest | immature even on Linux, and still needs a Linux layer |

Switch to the fallback only by owner decision, and only if the layer stalls at
running Android's runtime without a screen.

**Rules**

- Native programs come first. The layer starts after M12.
- A Linux program gets no input, screen, device or file access by default. The
  layer holds only the capabilities granted to the app it runs.
- Linux behaviour stays in the layer. A new kernel primitive needs a separate
  review and must be useful to native programs too.
- Refuse unsupported sandbox requests; never silently ignore them. Unsupported
  calls return a correct Linux error and are listed.
- Support x86-64 and ARM64 programs, each on its own CPU. Do not claim general
  Linux compatibility from a few working programs.

| Gate | Prerequisite | First proof (NOT_RUN) |
|---|---|---|
| COMPAT-01 | M5 | small C program built from source against `libparama`; full loader and denied-resource tests |
| COMPAT-02 | COMPAT-01, M12 | unmodified tiny Linux program; correct error, futex and signal cases; no privilege escape |
| COMPAT-03 | COMPAT-02 | Android's runtime starts and runs a program without a screen |
| COMPAT-04 | COMPAT-03, M11 | one simple open-source Android app in a PARAMA window, in both shells |

### 5.2.2 Android apps and Chromium

**Status: PLAN (M15).** Android apps matter because few people will write PARAMA
apps until many people use it.

- Use components from the Android Open Source Project, each with its exact
  revision and licence recorded. Do not bundle Google's own apps or services.
- **Known limits, to be stated to users:** apps that check for a Google-approved
  device, which includes many banking and payment apps, will often refuse to
  run. On x86-64, apps with ARM-only native code need a translator, which is not
  planned.
- Record every app claim with app version, CPU, what was tested and what failed.
- **Chromium** needs threads, shared memory, a sandbox and fast graphics. The
  ongoing cost is security updates, so do not ship a browser without a plan and
  an owner for keeping it patched.

### 5.3 ARM64, efficiency and phone hardware

**Status: boots in QEMU (ARM-00).** ARM64 is a main target alongside x86-64
(owner decision, 2026-12-23), not a later port. Everything from M2 on is still
to be written for both.

- CPU-specific code stays in `kernel/arch/`, behind one interface shared by both
  CPUs: `kernel/include/parama/arch.h`. Everything above it is common code, and
  `check.sh` fails if assembly, the base address of a PC serial port written in
  hexadecimal (`0x3f8`, `0x2f8`, `0x3e8` or `0x2e8`) or `COM1 +` appears there.
  It cannot recognise other spellings or every device address, so review for
  those. Extend the interface at the start of each milestone, before
  writing either CPU's side.
- Limine may enter at EL1, or at EL2 with VHE. Both must keep working; the boot
  gate covers both.
- Never hard-code the page size. Support 4 KB and 16 KB.
- Hardware layout comes from the bootloader, ACPI or a device tree, not from
  constants in common code.
- The capability, IPC, `init` and compositor contracts are identical on both.

| x86-64 term used in this document | ARM64 equivalent |
|---|---|
| Ring 0 / Ring 3 | EL1 / EL0 |
| CR3 | TTBR0_EL1, with the kernel in TTBR1_EL1 |
| IDT, GDT, TSS | exception vector table (VBAR_EL1), SP_EL1 |
| `syscall` | `svc` |
| #PF, CR2 | data/instruction abort, ESR_EL1, FAR_EL1 |
| APIC, I/O APIC | GIC in QEMU; Apple phones use their own controller |
| SMEP, SMAP | PXN, PAN |
| CET | PAC, BTI |
| VT-d, AMD-Vi | SMMU, or the phone's own IOMMU |
| COM1 | PL011 in QEMU |

**Kernel/service efficiency contracts applicable to current code reviews:**

- Keep the kernel minimal and predictable: no high-frequency busy-polling or periodic redraw when idle; interrupt/timer-driven waits, bounded IPC queues, bounded handles and object pools, lazy provisioning, zero-copy/shared-memory *only when security and ownership are correct*, lightweight context switches, explicit OOM handling and bounded crash recovery.
- Allocate memory based on **available physical RAM**, preserving a system reserve for kernel, services and framebuffer. Prevent user-space services, compositor, background jobs or AI features from monopolizing memory. Measure high-water marks, fragmentation, internal allocator overhead and shared-memory accounting; `alloc success` does not establish sustainability.
- Slow storage or networking may delay a task but must never freeze input or
  report a result that did not happen.
- Batteries: with the screen off and nothing to do, no timer, driver or service
  may keep the CPU awake. Count wake-ups in tests from M7 on.
- The Raspberry Pi Zero 2 W (512 MB) is no longer a planned port. Its memory
  size stays as a stress setting: M7 must also pass in QEMU with 512 MB.

**Test hardware, in order**

1. **QEMU** on both CPUs, for M2 to M13.
2. **An x86-64 PC**, booted from USB without installing. Never write to its disk.
3. **iPhone 7**, for M14. Its boot ROM has a published flaw (checkm8) that
   cannot be patched, and Linux ports for it are open to learn from. It must be
   loaded over USB after every restart. It is not a target for calls.
4. **Another phone** for M16, chosen then. Prefer one with an unlockable
   bootloader, public documentation and a modem that others have working.

Never test on a phone someone depends on. Back up any phone first, use only
hardware the tester owns, and never write to modem or calibration storage.

| Gate | Required evidence |
|---|---|
| ARM-00 | The interface in `kernel/arch/` agreed; a minimal ARM64 kernel boots in QEMU `virt` with serial output, a deliberate fault reported correctly, and the M1 boot screen. |
| ARM-01 | Each gate from M2 to M13 passes on ARM64 in QEMU, recorded separately from x86-64. |
| ARM-02 | M14 on a real iPhone 7. QEMU results never stand in for it. |

A gate with no hardware to run on is `NOT_RUN` or `BLOCKED`, never passed by
emulation.

### 5.4 2027 hardware, host and toolchain realities

**Planning notes recorded 2026-10-25; not milestones.** They keep later gates honest about what 2027 machines and hosts actually look like.

- **Input and buses on real hardware:** most current laptops and many desktops have no PS/2 controller, or only firmware emulation of one. Real-hardware input therefore needs an xHCI USB host driver and USB HID. PS/2 stays the VM path for M6. Interrupt routing, SMP bring-up and timers need ACPI (MADT, I/O APIC, HPET or the TSC deadline timer). Evaluate an existing ACPI implementation, such as ACPICA or uACPI, under §5.2's license and reuse rules rather than writing an AML interpreter from scratch.
- **First standard drivers:** in QEMU, virtio devices (virtio-gpu, virtio-input, virtio-blk, virtio-net) are small, well-specified, DMA-capable targets. They are good first proofs for capability-scoped drivers once §2.7's DMA rule can be met. NVMe is the common real-hardware storage target. VirtualBox offers different virtual devices (for example VMSVGA graphics), so each host's device set is recorded separately.
- **Windows 11 QA host:** when Hyper-V, WSL2 or Windows "memory integrity" (VBS) is enabled, VirtualBox runs on top of the Windows Hypervisor Platform. This changes timing and performance, and sometimes behavior. Record which mode the QA host used with every VirtualBox result.
- **Toolchain pinning:** M0 currently uses the Clang/LLD 18 shipped by Ubuntu 24.04. Ubuntu 26.04 LTS ships newer compilers. Pin the exact LLVM version and the container image digest for CI and Docker builds (§3.3 already notes the digest gap), and treat a compiler upgrade as its own change, verified with the reproducible-hash check from M0. Clang 18 accepts `-std=c23`, so moving the kernel flag from `-std=c2x` is a small, separate build change.
- **Boot path:** Limine stays pinned and checksummed (§6). Before relying on Limine features beyond the base protocol, such as Secure Boot support (§2.7), verify them for the pinned version.

## 6. Dependency, testing and governance rules

- Keep Limine binary **pinned** and verified. The bundled minimal protocol
  header is 0BSD; replacing it with the full official `limine.h` is encouraged
  when making protocol features more extensive, with a pinned source snapshot
  and preserved notice.
- MIT applies only to authored PARAMA code. `doomgeneric` is GPL-licensed;
  determine redistribution and linkage obligations, provenance and alternatives
  before combining it with other sources. Freedoom WADs have separate licensing.
- Use generated interfaces only if checked in and versioned. Explicitly verify
  third-party source checksum and license in any future build asset fetch.
- Maintain deterministic startup milestones and fail-closed validation. Do not
  pass VM tests by modifying regexes, ignoring errors or printing unconditional
  success while the associated work is missing.
- Security reports use GitHub private vulnerability reporting (enabled; Security tab → Report a vulnerability).
- Nightly: `.github/workflows/nightly.yml` publishes `parama-nightly-<sha>.iso`, the kernel ELF and checksums to the rolling `nightly` pre-release, but only after the QEMU/OVMF M1 boot gate passes. PR CI boots each mode 3 times; main runs the full 10-boot gate.
- Any agent must state `DONE`, `PARTIAL`, `BLOCKED` against real evidence.
  The integrator, not an isolated module author, updates the project truth table.

## 7. Next implementation request for parallel agents

**First mission:** complete M0/M1 VirtualBox gate. Run the pinned Limine ISO
build on Windows/WSL, fix only actual observed boot/build defects, keep COM1
logs and screenshot, then repeat 10 cold boots. Once green, partition M2 into
`PMM free/reclaim`, `paging`, `GDT/IDT + fault diagnostics`, and `timer plumbing`
with interface-first PRs and independent host unit tests. ARM-00 has
passed (§5.3); extend `arch.h` for paging and traps before writing M2 code. Do not work on the
compositor or Doom until the Ring 3 and IPC gates are real.

---

## Future optional intelligence service (2026-10-28 addition)

**Status: PLAN. Not a PARAMA feature at M1.** The authoritative detailed
integration contract is [docs/intelligence-integration.md](docs/intelligence-integration.md).
The provisional host-testable C23 frame contract is
[`include/parama/abi/intelligence.h`](include/parama/abi/intelligence.h).
Its framing validator checks lengths and versions **only**; neither the model
nor this header grants authority. This extension does not change the current
kernel build or promote the M3–M7 milestones.

At the earliest after M4/M5, `init` can supervise an unprivileged, opt-in
assistant service using IPC and a separate action broker holding attenuated
capabilities. The model may propose a typed app intent, but the broker
must validate target identity, per-app scopes, user consent, cancellation,
revocation and result boundaries. Sensitive context sources (files, microphone,
screen, messages, notifications) each require independent grants. Personal
content must not be sent to cloud backends without explicit permission.
Never let a model supply executable paths, arbitrary commands, raw pointers,
capability handles, or system calls. No AI inference, LFM weights, audio runtime
or large model allocator belongs in the kernel. On low-memory
devices the service must remain absent or use an explicit external backend.

Host ABI unit tests are a **CODE-only** result; the M4 kernel IPC, Ring 3 broker,
trusted confirmation UI, and end-to-end action tests remain entirely unbuilt.
