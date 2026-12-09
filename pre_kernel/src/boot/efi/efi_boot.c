#include <arch.h>
#include <boot/bootinfo.h>
#include <boot/efi.h>
#include <efi.h>
#include <init.h>
#include <lib/math.h>
#include <log.h>
#include <memory/pmm.h>
#include <memory/ptm.h>
#include <panic.h>
#include <runtime/mem.h>
#include <stddef.h>
#include <stdint.h>

#define EFI_HHDM_OFFSET ((uintptr_t) MEMORY_KERNELSPACE_START)

#define BOOT_STACK_SIZE (128 * 1024)
static uint8_t* g_boot_stack = nullptr;
static uintptr_t g_boot_stack_top = 0;

static bootinfo_t* g_post_switch_boot_info = nullptr;

static uintptr_t g_image_base = 0;
static size_t g_image_size = 0;

EFI_SYSTEM_TABLE* g_efi_system_table;
EFI_HANDLE g_efi_image_handle;

static void prekernel_efi_boot_after_switch(void) __attribute__((noreturn, noinline));
static void prekernel_efi_boot_after_switch(void) {
    log_print("boot page tables active\n");
    prekernel_init((bootinfo_t*) ((uintptr_t) g_post_switch_boot_info + EFI_HHDM_OFFSET));
    __builtin_unreachable();
}

typedef struct {
    const CHAR16* efi_path;
    const char* boot_name;
} efi_module_def_t;

static const efi_module_def_t g_module_defs[] = {
    { u"\\boot\\initramfs.rdk.zst", "/boot/initramfs.rdk.zst" },
    { u"\\boot\\kernel.ksym",       "/boot/kernel.ksym"       },
};
#define EFI_MODULE_COUNT (sizeof(g_module_defs) / sizeof(g_module_defs[0]))

static boot_module_t g_modules[EFI_MODULE_COUNT];

static char* g_cmdline_data = nullptr;
static size_t g_cmdline_size = 0;

static size_t g_framebuffer_count = 0;
static boot_framebuffer_t* g_framebuffers = nullptr;

static pmm_map_type_t efi_type_to_pmm(uint32_t type) {
    switch(type) {
        case EfiConventionalMemory: return PMM_MAP_TYPE_FREE;
        case EfiLoaderCode:         [[fallthrough]];
        case EfiLoaderData:         [[fallthrough]];
        case EfiBootServicesCode:   [[fallthrough]];
        case EfiBootServicesData:   return PMM_MAP_TYPE_BOOTLOADER_RECLAIMABLE;
        case EfiACPIReclaimMemory:  return PMM_MAP_TYPE_ACPI_RECLAIMABLE;
        case EfiACPIMemoryNVS:      return PMM_MAP_TYPE_ACPI_NVS;
        case EfiUnusableMemory:     return PMM_MAP_TYPE_BAD;
        default:                    return PMM_MAP_TYPE_RESERVED;
    }
}

static void build_memory_map(const efi_memmap_t* map) {
    for(size_t i = 0; i < map->entry_count; i++) {
        EFI_MEMORY_DESCRIPTOR* descriptor = (EFI_MEMORY_DESCRIPTOR*) ((uintptr_t) map->descriptors + i * map->descriptor_size);
        uint64_t base = descriptor->PhysicalStart;
        uint64_t length = descriptor->NumberOfPages * PTM_PAGE_GRANULARITY;
        if(length == 0) { continue; }

        // @note: Firmware reports the low memory as usable (including 0!!), all lunar needs atleast 1 page below 1MiB
        const uint64_t low_limit = 0x1000;
        if(base < low_limit) {
            uint64_t delta = low_limit - base;
            if(delta >= length) { continue; }
            base += delta;
            length -= delta;
        }

        pmm_map_add(base, length, efi_type_to_pmm(descriptor->Type));
    }
}

static void load_modules(void) {
    for(size_t i = 0; i < EFI_MODULE_COUNT; i++) {
        void* data = nullptr;
        size_t size = 0;
        (void) efi_read_file(g_module_defs[i].efi_path, &data, &size);

        g_modules[i] = (boot_module_t) {
            .name = g_module_defs[i].boot_name,
            .data = data,
            .size = size,
            .destination_offset = 0,
        };
    }
}

static void read_cmdline(void) {
    void* data = nullptr;
    size_t size = 0;
    if(!efi_try_read_file(u"\\boot\\cmdline.txt", &data, &size)) {
        log_print("cmdline: could not find \\boot\\cmdline.txt\n");
        return;
    }

    // Trim trailing whitespace/newlines
    while(size > 0 && (data != nullptr) && (((char*) data)[size - 1] == '\n' || ((char*) data)[size - 1] == '\r' || ((char*) data)[size - 1] == ' ' || ((char*) data)[size - 1] == '\t')) { size--; }

    g_cmdline_data = (char*) data;
    g_cmdline_size = size;
    log_print("cmdline: %zu byte(s)\n", g_cmdline_size);
}

extern uint8_t __image_end[];

/// @brief record the loaded image range while boot services are still available
static void capture_image_range(void) {
    if(!efi_get_image_range(&g_image_base, &g_image_size) || g_image_size == 0) {
        g_image_base = 0;
        g_image_size = (size_t) (uintptr_t) __image_end;
        return;
    }

    uintptr_t runtime_end = (uintptr_t) __image_end;
    if(runtime_end > g_image_base && runtime_end > g_image_base + g_image_size) { g_image_size = (size_t) (runtime_end - g_image_base); }
}

static uint64_t boot_mapping_limit(const efi_memmap_t* map) {
    uint64_t limit = 0;
    for(size_t i = 0; i < map->entry_count; i++) {
        EFI_MEMORY_DESCRIPTOR* descriptor = (EFI_MEMORY_DESCRIPTOR*) ((uintptr_t) map->descriptors + i * map->descriptor_size);
        pmm_map_type_t type = efi_type_to_pmm(descriptor->Type);
        if(type == PMM_MAP_TYPE_RESERVED || type == PMM_MAP_TYPE_BAD) { continue; }

        uint64_t end = descriptor->PhysicalStart + descriptor->NumberOfPages * PTM_PAGE_GRANULARITY;
        limit = MATH_MAX(limit, end);
    }

    return limit;
}

/// @brief identity map a range and mirror it in the higher half direct map
static void map_boot_range(uintptr_t base, size_t size, uint8_t flags) {
    if(size == 0) { return; }

    uintptr_t start = MATH_ALIGN_DOWN(base, PTM_PAGE_GRANULARITY);
    uintptr_t end = MATH_ALIGN_UP(base + size, PTM_PAGE_GRANULARITY);
    if(end <= start) { return; }

    ptm_map(start, start, end - start, flags);
    ptm_map(EFI_HHDM_OFFSET + start, start, end - start, PTM_FLAG_READ | PTM_FLAG_WRITE);
}

/// @brief build page tables with identity and higher half direct map
static void create_boot_mappings(const efi_memmap_t* map) {
    uint64_t max_phys = MATH_ALIGN_UP(boot_mapping_limit(map), PTM_PAGE_GRANULARITY);

    log_print("boot mappings: image=0x%lx-0x%lx stack=0x%lx-0x%lx limit=0x%lx\n", g_image_base, g_image_base + g_image_size, (uintptr_t) g_boot_stack, g_boot_stack_top, max_phys);

    if(max_phys != 0) {
        log_print("creating boot mappings for 0x0-0x%lx\n", max_phys);

        ptm_map(0, 0, max_phys, PTM_FLAG_READ | PTM_FLAG_WRITE | PTM_FLAG_EXEC);
        ptm_map(EFI_HHDM_OFFSET, 0, max_phys, PTM_FLAG_READ | PTM_FLAG_WRITE);
    }

    // @note: the image is not guaranteed to sit below the top of usable memory (firmware can load us into a region above it), so map it explicitly
    if(g_image_size != 0) { map_boot_range(g_image_base, g_image_size, PTM_FLAG_READ | PTM_FLAG_WRITE | PTM_FLAG_EXEC); }

    if(g_boot_stack != nullptr) {
        log_print("mapping boot stack: 0x%lx-0x%lx\n", (uintptr_t) g_boot_stack, g_boot_stack_top);
        map_boot_range((uintptr_t) g_boot_stack, BOOT_STACK_SIZE, PTM_FLAG_READ | PTM_FLAG_WRITE);
    }

    uintptr_t rsdp = efi_find_acpi_rsdp();
    if(rsdp != 0) {
        log_print("mapping acpi rsdp: 0x%lx\n", rsdp);
        map_boot_range(rsdp, 0x40, PTM_FLAG_READ);
    }

    for(size_t i = 0; i < g_framebuffer_count; i++) {
        uintptr_t base = MATH_ALIGN_DOWN(g_framebuffers[i].paddr, PTM_PAGE_GRANULARITY);
        uintptr_t end = MATH_ALIGN_UP(g_framebuffers[i].paddr + g_framebuffers[i].size, PTM_PAGE_GRANULARITY);
        log_print("mapping framebuffer %zu: 0x%lx-0x%lx\n", i, base, end);
        ptm_map(base, base, end - base, PTM_FLAG_READ | PTM_FLAG_WRITE | PTM_FLAG_WRITE_COMBINE);
    }
}

static bootinfo_t* build_bootinfo(void) {
    size_t module_name_bytes = 0;
    for(size_t i = 0; i < EFI_MODULE_COUNT; i++) { module_name_bytes += strlen(g_modules[i].name) + 1; }

    const size_t command_line_bytes = g_cmdline_size + 1;
    size_t block_size = bootinfo_block_size(g_framebuffer_count, EFI_MODULE_COUNT, module_name_bytes, command_line_bytes);
    uintptr_t physical = (uintptr_t) pmm_alloc(block_size / PTM_PAGE_GRANULARITY);

    // @note: we are still running on firmware page tables, so write through the identity mapping. we only store direct map addresses inside the block
    bootinfo_builder_t builder;
    bootinfo_builder_init(&builder, physical, EFI_HHDM_OFFSET, 0, g_framebuffer_count, EFI_MODULE_COUNT, command_line_bytes);
    bootinfo_init(builder.info, 0, EFI_HHDM_OFFSET, efi_find_acpi_rsdp(), efi_find_dtb());

    builder.info->framebuffer_count = g_framebuffer_count;
    builder.info->framebuffers = g_framebuffer_count == 0 ? nullptr : (bootinfo_framebuffer_t*) bootinfo_builder_store(&builder, builder.framebuffer_cursor);
    for(size_t i = 0; i < g_framebuffer_count; i++) { bootinfo_builder_add_framebuffer(&builder, &g_framebuffers[i]); }

    builder.info->module_count = EFI_MODULE_COUNT;
    builder.info->modules = (bootinfo_module_t*) bootinfo_builder_store(&builder, builder.module_cursor);
    for(size_t i = 0; i < EFI_MODULE_COUNT; i++) {
        uintptr_t phys = bootinfo_builder_add_module(&builder, &g_modules[i]);
        log_print("module %s: phys=0x%lx size=0x%lx\n", g_modules[i].name, phys, g_modules[i].size);
    }

    bootinfo_builder_set_command_line(&builder, g_cmdline_data == nullptr ? "" : g_cmdline_data, g_cmdline_size);

    return builder.info;
}

[[noreturn]] EFI_STATUS efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE* system_table) {
    g_efi_image_handle = image_handle;
    g_efi_system_table = system_table;

    arch_init_early();

    g_framebuffer_count = efi_gop_get_framebuffers(&g_framebuffers);
    log_framebuffer_init_early(g_framebuffer_count == 0 ? nullptr : &g_framebuffers[0]);

#if defined(__x86_64__)
    log_print("Theia EFI (x86_64)\n");
#elif defined(__riscv) && __riscv_xlen == 64
    log_print("Theia EFI (riscv64)\n");
#endif
    for(size_t i = 0; i < g_framebuffer_count; i++) {
        boot_framebuffer_t* framebuffer = &g_framebuffers[i];
        log_print("gop[%zu]: paddr=0x%lx %ux%u pitch=0x%x\n", i, framebuffer->paddr, framebuffer->width, framebuffer->height, framebuffer->pitch);
    }

#if defined(__riscv) && __riscv_xlen == 64
    arch_efi_discover_boot_hartid();
#endif


    g_boot_stack = (uint8_t*) efi_alloc_pages(BOOT_STACK_SIZE / PTM_PAGE_GRANULARITY);
    g_boot_stack_top = (uintptr_t) g_boot_stack + BOOT_STACK_SIZE;

    load_modules();
    read_cmdline();
    capture_image_range();

    log_print("exiting boot services\n");

    efi_memmap_t final_map;
    EFI_STATUS status = efi_exit_boot_services(g_efi_image_handle, &final_map);
    if(EFI_ERROR(status)) { panic("failed to exit boot services (status=0x%lx)", (uintptr_t) status); }

    // *some* firmware, may not enable features we use (pge, nx, pat)
    machine_setup_control_registers(0);

    log_print("boot services exited\n");

    pmm_init(0);
    build_memory_map(&final_map);

    ptm_init_at_level(arch_efi_paging_level(), EFI_HHDM_OFFSET, 0);
    create_boot_mappings(&final_map);

    bootinfo_t* boot_info = build_bootinfo();

    g_post_switch_boot_info = boot_info;
    log_print("activating boot page tables\n");
    arch_switch_stack_and_address_space(g_boot_stack_top, arch_efi_get_page_tables(), prekernel_efi_boot_after_switch);
    __builtin_unreachable();
}
