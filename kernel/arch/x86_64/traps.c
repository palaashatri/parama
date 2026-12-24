/* PARAMA's own descriptor tables and the report for CPU faults. Nothing here
 * enables interrupts. */
#include "parama/arch.h"
#include "parama/serial.h"
#include <stddef.h>
#include <stdint.h>
/* As vectors.S lays it out, lowest address first. */
typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector, error;
    uint64_t rip, cs, rflags, rsp, ss;
} x86_frame_t;
typedef struct __attribute__((packed)) { uint16_t limit; uint64_t base; } table_pointer_t;
typedef struct __attribute__((packed)) {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint8_t reserved2[10];
    uint16_t io_map;
} task_state_t;
typedef struct { uint16_t offset_low, selector; uint8_t stack, type; uint16_t offset_mid; uint32_t offset_high, zero; } gate_t;
_Static_assert(sizeof(task_state_t) == 104, "task state segment layout");
_Static_assert(sizeof(gate_t) == 16, "interrupt gate layout");

extern uint8_t x86_vectors[];
void x86_load_tables(const table_pointer_t *gdt, const table_pointer_t *idt);
void x86_trap(const x86_frame_t *frame);

/* Faults run on their own stack, so a broken kernel stack is still reported. */
static _Alignas(16) uint8_t fault_stack[16384];
static task_state_t task_state;
static uint64_t gdt[5] = {
    0,
    UINT64_C(0x00af9a000000ffff), /* 0x08: 64-bit kernel code */
    UINT64_C(0x00cf92000000ffff), /* 0x10: kernel data */
    0, 0                          /* 0x18: task state, filled in below */
};
static gate_t idt[256];

void arch_traps_init(void) {
    task_state.ist[0] = (uint64_t)(uintptr_t)(fault_stack + sizeof fault_stack);
    task_state.io_map = sizeof task_state; /* no I/O permission map */
    uint64_t base = (uint64_t)(uintptr_t)&task_state;
    gdt[3] = (sizeof task_state - 1) | (base & 0xffffffu) << 16 | UINT64_C(0x89) << 40 | ((base >> 24) & 0xffu) << 56;
    gdt[4] = base >> 32;
    for (unsigned i = 0; i < 256; ++i) {
        uint64_t entry = (uint64_t)(uintptr_t)(x86_vectors + 16u * i);
        idt[i] = (gate_t){
            .offset_low = (uint16_t)entry, .selector = 0x08, .stack = 1,
            .type = 0x8e, /* present, ring 0, interrupts stay off */
            .offset_mid = (uint16_t)(entry >> 16), .offset_high = (uint32_t)(entry >> 32)
        };
    }
    const table_pointer_t gdt_pointer = { sizeof gdt - 1, (uint64_t)(uintptr_t)gdt };
    const table_pointer_t idt_pointer = { sizeof idt - 1, (uint64_t)(uintptr_t)idt };
    x86_load_tables(&gdt_pointer, &idt_pointer);
}

static const char *vector_name(uint64_t vector) {
    static const char *const names[] = {
        "divide error", "debug", "non-maskable interrupt", "breakpoint", "overflow",
        "bound range", "invalid instruction", "no floating point", "double fault",
        "coprocessor overrun", "invalid task state", "segment not present",
        "stack fault", "general protection", "page fault", "reserved",
        "x87 error", "alignment check", "machine check", "SIMD error"
    };
    return vector < sizeof names / sizeof names[0] ? names[vector] : "unexpected interrupt";
}

void x86_trap(const x86_frame_t *frame) {
    static bool reporting;
    if (reporting) arch_halt(); /* the report itself faulted */
    reporting = true;
    uint64_t cr2;
    __asm__ volatile ("movq %%cr2, %0" : "=r"(cr2));
    serial_write("[kernel][FATAL] CPU fault: "); serial_write(vector_name(frame->vector));
    serial_write(", vector "); serial_dec64(frame->vector);
    serial_write("\n[kernel] ERR "); serial_hex64(frame->error);
    serial_write(" CR2 "); serial_hex64(cr2);
    serial_write(" RIP "); serial_hex64(frame->rip);
    serial_write("\n[kernel]"); serial_register("CS", frame->cs); serial_register("SS", frame->ss);
    serial_register("RSP", frame->rsp); serial_register("RFLAGS", frame->rflags);
    serial_write("\n[kernel]"); serial_register("RAX", frame->rax); serial_register("RBX", frame->rbx);
    serial_register("RCX", frame->rcx); serial_register("RDX", frame->rdx);
    serial_write("\n[kernel]"); serial_register("RSI", frame->rsi); serial_register("RDI", frame->rdi);
    serial_register("RBP", frame->rbp); serial_register("R8", frame->r8);
    serial_write("\n[kernel]"); serial_register("R9", frame->r9); serial_register("R10", frame->r10);
    serial_register("R11", frame->r11); serial_register("R12", frame->r12);
    serial_write("\n[kernel]"); serial_register("R13", frame->r13); serial_register("R14", frame->r14);
    serial_register("R15", frame->r15);
    serial_line("\n[kernel] Fault report complete");
    arch_halt();
}
