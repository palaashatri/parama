# Security

**Status: PLAN on PARAMA itself**, where the kernel only boots. What the interface
and its build already do on a PC is listed in
[status.md](status.md#security-on-the-pc-build). PARAMA must not be described as
secure until the matching gates in [milestones.md](milestones.md) have passed.

## Goal

The aim is a phone where a bad app, a bad file or a bad network cannot reach anything
the owner did not allow, and where one broken part does not break the rest.
[GrapheneOS](https://grapheneos.org/features) is the reference for what good looks
like (owner decision, 2026-12-23). PARAMA borrows its goals, not its code.

**Not claimed:** PARAMA will not match GrapheneOS overall for a long time, if ever.
GrapheneOS hardens a mature system, is attacked and patched continuously, and runs on
phones chosen for their security hardware.

## What the design gives us

- **A small kernel.** Drivers, storage, networking and the compositor are separate
  programs, so a bug in one does not hand over the whole phone.
- **Nothing is reachable by default.** A program can use only what it was given a
  capability for, and a capability can be taken back at once.
- **Restarting instead of trusting.** A crashed service starts again clean.

This isolation is only as good as the kernel under it and the hardware around it. See
the hardening rules below.

## Protections, and when they arrive

| For the owner | How | When |
|---|---|---|
| Apps cannot see each other's memory or files | separate address spaces, capabilities | M3 to M5 |
| Every app starts with no internet, sensors, microphone, camera, contacts or files | no capability until the owner grants it | M12 |
| Give an app some photos, files or contacts, not all of them | a picker grants only what was chosen | M12 |
| Turning something off stops it immediately | capability revocation | M4, M12 |
| An app that is refused sees an ordinary "nothing here" | the service answers with empty results | M12 |
| See what each app can use and when it last did | one permissions page fed by the services themselves | M12 |
| Apps cannot read the clipboard unless the owner pastes | the compositor hands it over on a paste | M7 |
| Apps cannot draw over others, read the screen or fake system prompts | the compositor owns the screen; system prompts use a surface apps cannot copy or cover | M7 |
| Android apps get no more than native ones | the Linux layer holds only that app's grants | M13, M15 |
| Memory bugs are harder to exploit | hardened allocator, fresh random layout for every process, W^X, guard pages | M5 on |
| Data is unreadable when the phone is off or freshly restarted | encryption with keys tied to the PIN | after M12 |
| A locked phone restarts itself after a while, returning to that state | a timer in `init` | after M12 |
| No new USB connections while locked | USB driver policy | with the USB driver |
| PIN pad in random order, and slowing down guesses | lock screen and key service | after M12 |
| Updates that cannot be faked or rolled back | signed images, two copies, version counter | before any daily use |

No telemetry, no advertising identifier and no account needed to use the phone.

## What needs the right phone

Software cannot supply these. A phone without them cannot be called secure, whatever
PARAMA does.

| Needed | Why |
|---|---|
| Verified boot that accepts our own key | otherwise a modified system can start unnoticed |
| A secure chip that limits PIN guesses | otherwise a short PIN can be guessed offline |
| An IOMMU confining the modem, Wi-Fi, graphics and storage | otherwise a hacked modem can read all memory |
| Firmware updates from the maker | flaws below the system are not ours to fix |
| Memory tagging, pointer authentication, branch protection | catches or blocks many memory attacks |

**The iPhone 7 is a development phone only.** Its boot ROM flaw is what lets PARAMA run
on it, and the same flaw means it can never have a trustworthy boot. Never present a
build for it as secure or keep private data on it. A phone for daily use must be
chosen against this table.

## Hardening the kernel and drivers

**Proposed requirements, recorded 2026-10-25. Each applies at the milestone named; [status.md](status.md) says which are implemented.** They exist because a microkernel's isolation claims are only as strong as the CPU features, DMA confinement and parser safety beneath them.

- **CPU protection features (M2/M3):** enable NX, CR0.WP, SMEP, SMAP and UMIP when the CPU reports them. With SMAP on, user-memory access happens only inside explicit copy-in/copy-out helpers that use `stac`/`clac`. Log at boot which features are active. A missing feature is recorded, never assumed.
- **Speculative-execution side channels (before any isolation claim on real hardware):** the higher-half kernel is mapped in every user address space ([kernel.md](kernel.md)), so on CPUs affected by Meltdown, user code could read kernel memory. Read `IA32_ARCH_CAPABILITIES`. If the CPU lacks `RDCL_NO`, use separate user and kernel page tables (KPTI-style) or label the isolation claim as not holding on that CPU. Choose and document Spectre v1/v2 mitigations (retpoline or eIBRS/IBRS, plus `lfence` and bounds masking on user-controlled indices) before M10.
- **Control-flow protection (post-M5 goal):** evaluate Intel CET, meaning kernel IBT through `-fcf-protection=branch` and `ENDBR`, and user-mode shadow stacks once the context-switch path saves CET state. Until then, record the absence.
- **Compiler hardening:** the kernel currently builds with `-fno-stack-protector`, which is acceptable for M1. Once the kernel has a per-CPU canary source (M3), switch to a stack protector, and evaluate `-ftrivial-auto-var-init=zero`. Ring-3 runtimes get the stack protector from their first release.
- **DMA isolation (required before any DMA-capable user-space driver):** a ring-3 driver that can program a DMA-capable device (virtio, NVMe, xHCI, network, GPU) can read and write any physical memory unless an IOMMU confines the device. Such a driver therefore needs its own IOMMU domain (Intel VT-d or AMD-Vi, discovered through the ACPI DMAR/IVRS tables), mapping only buffers it was granted through capabilities. Without a working IOMMU the driver is **trusted**, and the documentation must say so. M6's framebuffer and PS/2 services need no DMA, so this does not block M6. QEMU can emulate an Intel IOMMU (`-device intel-iommu`); VirtualBox's IOMMU emulation must be verified before it is relied on.
- **Memory safety for C23/C++23:** parsers of untrusted input (the ELF loader, IPC payload validation, capability-table operations, future filesystem and asset parsing) get host-side fuzz harnesses (libFuzzer or equivalent) run with AddressSanitizer and UndefinedBehaviorSanitizer, plus negative tests in the existing M2–M5 gates. **Owner decision (2026-10-25): no Rust.** The kernel stays C23 and services stay C++23. Memory safety comes from the fuzzing and sanitizer rules here, the compiler hardening above, RAII capability wrappers (`UniqueCap<T>`), bounds-checked views (`std::span` with checked access in services) and the capability isolation itself.
- **Secure and measured boot (post-M10 research):** UEFI Secure Boot through a signed loader chain, and TPM 2.0 measured boot of the kernel and its init modules. VirtualBox 7 and QEMU with OVMF/swtpm can emulate both for testing. No trust claim is made until the chain is verified.
