# Drivers, Android and other systems

Reusing outside code, running Linux and Android programs, and the browser.

## Driver portability, Windows compatibility and evidence discipline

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
- AI agents implement bounded approved interfaces and independently tested invariants; do not let a generated code plan redefine kernel architecture. Each PR includes scope/non-goals, reused dependency evaluation, ABI/security/license impact, reproducible commands, artifacts and hashes, negative cases, failure traces and unmet acceptance gates. Integrator retains single-source truth ownership over [status.md](status.md) and [AGENTS.md](../AGENTS.md). Production/hardware/Windows/Android promises require actual evidence, not speculative architecture prose.

## The Linux layer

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

## Android apps and Chromium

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
