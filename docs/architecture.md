# Architecture

What PARAMA is, how it is layered, and what each part may do. These rules are not
negotiable in a pull request; changing one is the owner's decision.

## Goal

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
opens and stopped afterwards ([compatibility.md](compatibility.md)). A Linux-derived driver is a last resort,
runs alone in its own process, and needs a licence review first ([compatibility.md](compatibility.md)).

## Layering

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

## Names and bounded responsibilities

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
