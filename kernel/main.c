#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "limine_min.h"
#include "parama/arch.h"
#include "parama/serial.h"
#include "parama/display.h"
#include "parama/boot_alloc.h"
#include "parama/frames.h"
#include "parama/vm.h"
#ifdef PARAMA_FAULT_TEST
#include "parama/fault_test.h"
#endif

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_start[] = LIMINE_REQUESTS_START_MARKER;
__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);
__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_bootloader_info_request bootloader_request = {
    .id = LIMINE_BOOTLOADER_INFO_REQUEST_ID, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_dtb_request dtb_request = {
    .id = LIMINE_DTB_REQUEST_ID, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_executable_address_request address_request = {
    .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID, .revision = 0
};
#ifdef PARAMA_FAULT_TEST
__attribute__((used, section(".limine_requests")))
static volatile struct limine_executable_cmdline_request cmdline_request = {
    .id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID, .revision = 0
};
#endif
__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_end[] = LIMINE_REQUESTS_END_MARKER;

static boot_allocator_t boot_alloc_state;
static frames_t frames;
static vm_t kernel_space;
/* The parts of the kernel image, from the linker script. */
extern char __requests_start[], __text_start[], __rodata_start[], __data_start[], __data_end[];
static __attribute__((noreturn)) void fatal(const char *message) {
    serial_write("[kernel][FATAL] "); serial_line(message);
    arch_halt();
}
/* A short proof on the real memory map; the host tests do the thorough work. */
static void check_frames(void) {
    uint64_t first = 0, second = 0, free_before = frames.free_count;
    if (!frames_alloc(&frames, &first) || !frames_alloc(&frames, &second) || first == second)
        fatal("Frame allocation failed");
    if (!frames_free(&frames, first) || frames_free(&frames, first) || !frames_free(&frames, second))
        fatal("Frame reclaim failed");
    if (frames.free_count != free_before) fatal("Frame count is wrong after reclaim");
}
static uint64_t address_of(const char *symbol) { return (uint64_t)(uintptr_t)symbol; }
/* Builds the kernel's page tables and moves onto them: its code read and run
 * only, its constants read only, everything else never run, a gap under each
 * stack, and nothing for user programs. */
static void take_over_paging(void) {
    if (!address_request.response) fatal("Kernel load address missing");
    const char *problem = arch_paging_problem();
    if (problem != NULL) fatal(problem);
    const vm_segment_t parts[] = {
        { address_of(__requests_start), address_of(__text_start), 0 },
        { address_of(__text_start), address_of(__rodata_start), VM_EXEC },
        { address_of(__rodata_start), address_of(__data_start), 0 },
        { address_of(__data_start), address_of(__data_end), VM_WRITE },
    };
    const uint64_t guards[] = { address_of(arch_boot_stack_guard), address_of(arch_fault_stack_guard) };
    const vm_image_t image = {
        .segments = parts, .segment_count = sizeof parts / sizeof parts[0],
        .guards = guards, .guard_count = sizeof guards / sizeof guards[0],
        .virt_base = address_request.response->virtual_base,
        .phys_base = address_request.response->physical_base,
        .hhdm_offset = hhdm_request.response->offset
    };
    uint64_t free_before = frames.free_count;
    if (!vm_init(&kernel_space, &frames) || !vm_map_image(&kernel_space, &image)
        || !vm_map_memory(&kernel_space, memmap_request.response, image.hhdm_offset)
        || !arch_map_devices(&kernel_space))
        fatal("Could not build the kernel page tables");
    arch_activate(&kernel_space);
    serial_write("[memory] Kernel page tables in use: ");
    serial_dec64(free_before - frames.free_count);
    serial_line(" frames");
    arch_report_protections();
}
/* Whether the screen is still where the bootloader said, on our tables. */
static bool screen_is_mapped(const struct limine_framebuffer *fb) {
    uint64_t first = (uint64_t)(uintptr_t)fb->address, phys = 0;
    unsigned flags = 0;
    if (fb->pitch == 0 || fb->height == 0 || fb->height > UINT64_MAX / fb->pitch) return false;
    for (uint64_t at = 0; at < fb->pitch * fb->height; at += VM_PAGE)
        if (!vm_lookup(&kernel_space, first + at, &phys, &flags) || !(flags & VM_WRITE)) return false;
    return true;
}
void kmain(void);
void kmain(void) {
    arch_traps_init();
    /* Some CPUs need memory and the device tree to reach their serial port, so
     * gather what there is first; anything missing is reported just below. */
    bool have_frames = LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision)
        && memmap_request.response && hhdm_request.response
        && boot_allocator_init(&boot_alloc_state, memmap_request.response, arch_page_size());
    const arch_boot_info_t boot = {
        .hhdm_offset = hhdm_request.response ? hhdm_request.response->offset : 0,
        .device_tree = dtb_request.response ? dtb_request.response->dtb_ptr : NULL,
        .frames = have_frames ? &boot_alloc_state : NULL
    };
    arch_console_init(&boot); /* without a console the screen still works */
    serial_line("[kernel] PARAMA OS starting");
    serial_write("[kernel] CPU: "); serial_line(arch_description());
    if (!LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision))
        fatal("Unsupported Limine base revision");
    if (!memmap_request.response || !hhdm_request.response)
        fatal("Memory map or higher-half direct map missing");
    if (bootloader_request.response && bootloader_request.response->name) {
        serial_write("[kernel] Loader: ");
        serial_line(bootloader_request.response->name);
    }
    serial_write("[kernel] HHDM offset: ");
    serial_hex64(hhdm_request.response->offset); serial_write("\n");
    if (!have_frames)
        fatal("Boot frame allocator initialization failed");
    serial_write("[memory] Usable boot frames: ");
    serial_dec64(boot_alloc_state.free_pages); serial_write("\n");
    uint64_t frame_phys = 0;
    if (!boot_alloc_frame(&boot_alloc_state, &frame_phys)) fatal("No test frame");
    if (frame_phys > UINT64_MAX - hhdm_request.response->offset)
        fatal("HHDM address overflow");
    volatile uint64_t *frame = (volatile uint64_t *)(uintptr_t)(frame_phys + hhdm_request.response->offset);
    /* Allocated USABLE pages are mapped through the bootloader HHDM. */
    for (size_t i = 0; i < boot_alloc_state.page_size / sizeof(uint64_t); ++i) frame[i] = 0;
    frame[0] = UINT64_C(0x504152414d413031); /* PARAMA01 */
    if (frame[0] != UINT64_C(0x504152414d413031)) fatal("Boot frame write/read failed");
    frame[0] = 0;
    serial_line("[memory] Boot frame smoke test passed");
    if (!frames_init(&frames, &boot_alloc_state, hhdm_request.response->offset))
        fatal("Frame manager initialization failed");
    serial_write("[memory] Free frames: "); serial_dec64(frames.free_count);
    serial_write(" of "); serial_dec64(frames.total_count);
    serial_write(", page size "); serial_dec64(frames.page_size); serial_write("\n");
    check_frames();
    serial_line("[memory] Frame manager self-test passed");
    take_over_paging();
    if (framebuffer_request.response && framebuffer_request.response->framebuffer_count > 0) {
        struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
        if (fb) {
            /* Record the mode actually granted: Limine silently falls back if
             * the configured resolution is unavailable. */
            serial_write("[kernel] Framebuffer: ");
            serial_dec64(fb->width); serial_write("x");
            serial_dec64(fb->height); serial_write("x");
            serial_dec64(fb->bpp); serial_write(" pitch ");
            serial_dec64(fb->pitch); serial_write("\n");
        }
        if (fb && !screen_is_mapped(fb)) fatal("The screen is not in the memory map");
        if (boot_display_draw(fb)) serial_line("[kernel] Boot diagnostic framebuffer drawn");
        else serial_line("[kernel][WARN] Framebuffer mode unsupported; serial-only boot");
    } else {
        serial_line("[kernel][WARN] No framebuffer from bootloader");
    }
    serial_line("[kernel] BOOT_OK");
#ifdef PARAMA_FAULT_TEST
    /* Test builds only: prove that a bad access is caught and described. */
    uint64_t text = address_of(__text_start);
    fault_test_run(cmdline_request.response ? cmdline_request.response->cmdline : NULL, &kernel_space, text,
                   hhdm_request.response->offset + address_request.response->physical_base
                       + (text - address_request.response->virtual_base));
    fatal("Fault test access did not fault");
#endif
    /* This is the M1 diagnostic halt. init, the compositor and apps are NOT running. */
    arch_halt();
}
