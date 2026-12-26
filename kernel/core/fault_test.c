#include "parama/fault_test.h"
#include "parama/arch.h"
#include "parama/serial.h"
#include <stddef.h>
/* Free kernel addresses, above the image and the device window. */
#define TEST_PAGE UINT64_C(0xffffffffd0000000)

static bool same(const char *a, const char *b) {
    while (*a != '\0' && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static void announce(const char *kind, uint64_t at) {
    serial_write("[kernel] Fault test: "); serial_write(kind);
    serial_write(" at "); serial_hex64(at); serial_write("\n");
}
static uint32_t not_code; /* data that the run test jumps to */

void fault_test_run(const char *cmdline, vm_t *vm, uint64_t text, uint64_t text_alias) {
    if (cmdline == NULL) cmdline = "";
    if (same(cmdline, "fault=write") || same(cmdline, "fault=alias")) {
        bool alias = same(cmdline, "fault=alias");
        uint64_t at = alias ? text_alias : text;
        announce(alias ? "alias" : "write", at);
        *(volatile uint32_t *)(uintptr_t)at = 0;
    } else if (same(cmdline, "fault=run")) {
        announce("run", (uint64_t)(uintptr_t)&not_code);
        ((void (*)(void))(uintptr_t)&not_code)();
    } else if (same(cmdline, "fault=stack")) {
        announce("stack", (uint64_t)(uintptr_t)arch_boot_stack_guard);
        arch_overflow_stack();
    } else if (same(cmdline, "fault=stale")) {
        /* Use a page, so that the CPU remembers it, then take it away. */
        uint64_t frame = 0;
        if (!frames_alloc(vm->frames, &frame) || !vm_map(vm, TEST_PAGE, frame, VM_PAGE, VM_WRITE)) return;
        volatile uint32_t *page = (volatile uint32_t *)(uintptr_t)TEST_PAGE;
        *page = 1;
        if (*page != 1 || !vm_unmap(vm, TEST_PAGE)) return;
        announce("stale", TEST_PAGE);
        (void)*page;
    } else {
        announce("read", UINT64_C(0x00005ead00000000));
        arch_fault_test();
    }
}
