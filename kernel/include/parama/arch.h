#ifndef PARAMA_ARCH_H
#define PARAMA_ARCH_H
/* The only interface between shared kernel code and one CPU's code. Each
 * directory under kernel/arch/ implements all of it; shared code contains no
 * CPU instructions, port numbers or device addresses. Grows with each
 * milestone (docs/hardware.md). */
#include <stdint.h>
#include <stdbool.h>
#include "parama/boot_alloc.h"
#include "parama/vm.h"
/* Frames left for shared startup code after the console has been set up: enough
 * for the smoke test, the frame bitmap and its self-test on a 128 MB machine.
 * A larger machine has far more free memory than the console takes. */
#define ARCH_BOOT_FRAMES_RESERVED 4u
/* What the bootloader told us. Any part may be missing. */
typedef struct {
    uint64_t hhdm_offset;      /* add to a physical RAM address to reach it */
    const void *device_tree;   /* flattened device tree, or null */
    boot_allocator_t *frames;  /* source of zeroable RAM frames, or null */
} arch_boot_info_t;
/* Makes CPU faults arrive in this kernel, which reports them and stops. Call
 * first; a fault before the console is up halts without a report. */
void arch_traps_init(void);
/* Size of a page of kernel memory: a power of two, at least 4096. */
uint64_t arch_page_size(void);
/* Finds and starts the serial console, leaving ARCH_BOOT_FRAMES_RESERVED
 * frames. False means there is none; the
 * kernel then runs without a log and arch_console_putc does nothing. */
bool arch_console_init(const arch_boot_info_t *boot);
void arch_console_putc(char ch);
/* Short text for the boot log, such as "ARM64, EL1". */
const char *arch_description(void);
/* Stops this CPU for good, with interrupts off. */
__attribute__((noreturn)) void arch_halt(void);
/* One page under each kernel stack, to be left unmapped so that running off the
 * stack faults. Each CPU's entry code lays the stacks out. */
extern char arch_boot_stack_guard[], arch_fault_stack_guard[];
/* Null if this CPU, as the bootloader set it up, can run on PARAMA's tables;
 * otherwise why not. */
const char *arch_paging_problem(void);
/* Maps into vm what this CPU's code uses besides the kernel and RAM. */
bool arch_map_devices(vm_t *vm);
/* Moves this CPU onto vm's tables and turns on the protections it has. */
void arch_activate(const vm_t *vm);
/* Logs "[cpu] Protections: ..." from what the CPU says is on. */
void arch_report_protections(void);
/* For fault test builds: pushes onto the stack until something stops it. */
__attribute__((noreturn)) void arch_overflow_stack(void);
/* For fault test builds: puts known values in two registers, then reads an
 * address that is not mapped. Returns only if nothing faulted. */
void arch_fault_test(void);
#endif
