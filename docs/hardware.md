# CPUs and hardware

ARM64 and x86-64, efficiency rules, and which machines to test on.

## ARM64 and x86-64

**Status: boots in QEMU (ARM-00).** ARM64 is a main target alongside x86-64
(owner decision, 2026-12-23), not a later port. Everything from M2 on is still
to be written for both.

- CPU-specific code stays in `kernel/arch/`, behind one interface shared by both
  CPUs: `kernel/include/parama/arch.h`. Everything above it is common code.
  `check.sh` fails if that code holds assembly files, inline assembly in any
  spelling, the base address of a PC serial port written in hexadecimal (`0x3f8`,
  `0x2f8`, `0x3e8` or `0x2e8`) or `COM1 +`; it cannot recognise other spellings or
  every device address, so review for those. Extend the interface at the start of
  each milestone, before writing either CPU's side.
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

## 2027 hardware, host and toolchain realities

**Planning notes recorded 2026-10-25; not milestones.** They keep later gates honest about what 2027 machines and hosts actually look like.

- **Input and buses on real hardware:** most current laptops and many desktops have no PS/2 controller, or only firmware emulation of one. Real-hardware input therefore needs an xHCI USB host driver and USB HID. PS/2 stays the VM path for M6. Interrupt routing, SMP bring-up and timers need ACPI (MADT, I/O APIC, HPET or the TSC deadline timer). Evaluate an existing ACPI implementation, such as ACPICA or uACPI, under [compatibility.md](compatibility.md)'s license and reuse rules rather than writing an AML interpreter from scratch.
- **First standard drivers:** in QEMU, virtio devices (virtio-gpu, virtio-input, virtio-blk, virtio-net) are small, well-specified, DMA-capable targets. They are good first proofs for capability-scoped drivers once [security.md](security.md)'s DMA rule can be met. NVMe is the common real-hardware storage target. VirtualBox offers different virtual devices (for example VMSVGA graphics), so each host's device set is recorded separately.
- **Windows 11 QA host:** when Hyper-V, WSL2 or Windows "memory integrity" (VBS) is enabled, VirtualBox runs on top of the Windows Hypervisor Platform. This changes timing and performance, and sometimes behavior. Record which mode the QA host used with every VirtualBox result.
- **Toolchain pinning:** M0 currently uses the Clang/LLD 18 shipped by Ubuntu 24.04. Ubuntu 26.04 LTS ships newer compilers. Pin the exact LLVM version and the container image digest for CI and Docker builds ([building.md](building.md) already notes the digest gap), and treat a compiler upgrade as its own change, verified with the reproducible-hash check from M0. Clang 18 accepts `-std=c23`, so moving the kernel flag from `-std=c2x` is a small, separate build change.
- **Boot path:** Limine stays pinned and checksummed ([AGENTS.md](../AGENTS.md)). Before relying on Limine features beyond the base protocol, such as Secure Boot support ([security.md](security.md)), verify them for the pinned version.

## Scope

QEMU on both CPUs, plus VirtualBox for x86-64. Real PCs need firmware, ACPI, APIC and
IOMMU support, PCI enumeration and drivers, plus safety and recovery strategies. Never
encourage installing this unfinished kernel onto a primary disk, erasing partitions or
changing Secure Boot settings for the experiment.
