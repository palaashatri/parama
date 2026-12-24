#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "limine_min.h"
#include "parama/arch.h"
#include "parama/serial.h"
#include "parama/display.h"
#include "parama/boot_alloc.h"
#include "parama/frames.h"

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
__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_end[] = LIMINE_REQUESTS_END_MARKER;

static boot_allocator_t boot_alloc_state;
static frames_t frames;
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
        if (boot_display_draw(fb)) serial_line("[kernel] Boot diagnostic framebuffer drawn");
        else serial_line("[kernel][WARN] Framebuffer mode unsupported; serial-only boot");
    } else {
        serial_line("[kernel][WARN] No framebuffer from bootloader");
    }
    serial_line("[kernel] BOOT_OK");
#ifdef PARAMA_FAULT_TEST
    /* Test builds only: prove that a bad access is caught and described. */
    serial_line("[kernel] Fault test: reading an address that is not mapped");
    arch_fault_test();
    fatal("Fault test read did not fault");
#endif
    /* This is the M1 diagnostic halt. init, the compositor and apps are NOT running. */
    arch_halt();
}
