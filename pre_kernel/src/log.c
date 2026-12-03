#include <arch.h>
#include <flanterm.h>
#include <flanterm_backends/fb.h>
#include <globals.h>
#include <lib/math.h>
#include <log.h>
#include <memory/pmm.h>
#include <memory/ptm.h>
#include <nanoprintf/nanoprintf.h>
#include <spinlock.h>
#include <stddef.h>
#include <stdint.h>

#ifdef PREKERNEL_PLATFORM_EFI
#include <boot/bootinfo.h>
#include <boot/efi.h>
#endif

static void* log_fb_alloc(size_t size) {
    size_t pages = MATH_ALIGN_UP(size, PTM_PAGE_GRANULARITY) / PTM_PAGE_GRANULARITY;
    return (void*) ((uintptr_t) pmm_alloc(pages) + g_globals_boot_info->hhdm_offset);
}

static void log_fb_free(void* pointer, size_t size) {
    size_t pages = MATH_ALIGN_UP(size, PTM_PAGE_GRANULARITY) / PTM_PAGE_GRANULARITY;
    pmm_free((void*) ((uintptr_t) pointer - g_globals_boot_info->hhdm_offset), pages);
}

struct flanterm_context* g_log_framebuffer_context = nullptr;

static void log_framebuffer_start(
    void* address,
    size_t width,
    size_t height,
    size_t pitch,
    uint8_t red_size,
    uint8_t red_position,
    uint8_t green_size,
    uint8_t green_position,
    uint8_t blue_size,
    uint8_t blue_position,
    void* (*alloc)(size_t),
    void (*free)(void*, size_t)
) {
    struct flanterm_context* ft_ctx = flanterm_fb_init(
        alloc,
        free,
        (uint32_t*) address,
        width,
        height,
        pitch,
        red_size,
        red_position,
        green_size,
        green_position,
        blue_size,
        blue_position,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        0,
        0,
        1,
        0,
        0,
        0,
        0
    );
    if(ft_ctx != nullptr) { g_log_framebuffer_context = ft_ctx; }
}

void log_framebuffer_init() {
    if(g_globals_boot_info->framebuffer_count == 0) { return; }
    bootinfo_framebuffer_t* framebuffer = &g_globals_boot_info->framebuffers[0];
    log_framebuffer_start(
        framebuffer->vaddr,
        framebuffer->width,
        framebuffer->height,
        framebuffer->pitch,
        framebuffer->red_size,
        framebuffer->red_position,
        framebuffer->green_size,
        framebuffer->green_position,
        framebuffer->blue_size,
        framebuffer->blue_position,
        log_fb_alloc,
        log_fb_free
    );
}

#ifdef PREKERNEL_PLATFORM_EFI
static void* log_efi_fb_alloc(size_t size) {
    void* buffer = nullptr;
    EFI_STATUS status = g_efi_system_table->BootServices->AllocatePool(EfiLoaderData, size, &buffer);
    if(EFI_ERROR(status)) { return nullptr; }
    return buffer;
}

static void log_efi_fb_free(void* pointer, size_t size) {
    (void) size;
    g_efi_system_table->BootServices->FreePool(pointer);
}

void log_framebuffer_init_early(const boot_framebuffer_t* framebuffer) {
    if(framebuffer == nullptr) { return; }
    log_framebuffer_start(
        (void*) (uintptr_t) framebuffer->paddr,
        framebuffer->width,
        framebuffer->height,
        framebuffer->pitch,
        framebuffer->red_size,
        framebuffer->red_position,
        framebuffer->green_size,
        framebuffer->green_position,
        framebuffer->blue_size,
        framebuffer->blue_position,
        log_efi_fb_alloc,
        log_efi_fb_free
    );
}
#endif

static void putc(int c, void* ctx) {
    (void) ctx;
    arch_debug_putc((char) c);
    if(g_log_framebuffer_context != nullptr) {
        if(c == '\n') { flanterm_write(g_log_framebuffer_context, "\r", 1); }
        flanterm_write(g_log_framebuffer_context, (const char*) &c, 1);
    }
}

spinlock_t g_log_lock = SPINLOCK_INIT;

void log_vprint_raw(const char* fmt, va_list val) {
    spinlock_lock(&g_log_lock);
    npf_vpprintf(putc, nullptr, fmt, val);
    spinlock_unlock(&g_log_lock);
}

void log_print_raw(const char* fmt, ...) {
    va_list val;
    va_start(val, fmt);
    spinlock_lock(&g_log_lock);
    npf_vpprintf(putc, nullptr, fmt, val);
    spinlock_unlock(&g_log_lock);
    va_end(val);
}


void log_vprint(const char* fmt, va_list val) {
    spinlock_lock(&g_log_lock);
    npf_vpprintf(putc, nullptr, "prekernel | ", nullptr);
    npf_vpprintf(putc, nullptr, fmt, val);
    spinlock_unlock(&g_log_lock);
}

void log_print(const char* fmt, ...) {
    va_list val;
    va_start(val, fmt);
    spinlock_lock(&g_log_lock);
    npf_vpprintf(putc, nullptr, "prekernel | ", nullptr);
    npf_vpprintf(putc, nullptr, fmt, val);
    spinlock_unlock(&g_log_lock);
    va_end(val);
}
