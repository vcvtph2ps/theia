#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BOOTINFO_SEGMENT_FLAG_READ (1 << 0)
#define BOOTINFO_SEGMENT_FLAG_WRITE (1 << 1)
#define BOOTINFO_SEGMENT_FLAG_EXECUTE (1 << 2)

typedef struct [[gnu::packed]] {
    size_t pagedb_entry_size;
    size_t cpu_local_size;
#if defined(__riscv) && __riscv_xlen == 64
    uintptr_t global_pointer;
#endif
} bootinfo_kernel_info_t;

typedef struct [[gnu::packed]] {
    uint64_t vaddr;
    uint64_t paddr;
    uint64_t size;
    uint8_t flags;
} bootinfo_segment_t;

typedef struct [[gnu::packed]] {
    void* vaddr;
    uintptr_t paddr;
    size_t size;

    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;

    uint8_t red_position;
    uint8_t red_size;
    uint8_t green_position;
    uint8_t green_size;
    uint8_t blue_position;
    uint8_t blue_size;
} bootinfo_framebuffer_t;

typedef struct [[gnu::packed]] {
    uint64_t paddr;
    uint64_t vaddr;
    uint64_t size;
    uint8_t flags;
} bootinfo_core_t;

typedef struct [[gnu::packed]] {
    char* name;
    uintptr_t phys_addr;
    size_t size;
} bootinfo_module_t;

/// Physical memory map entry type
typedef enum : uint64_t {
    /// Usable and free memory
    BOOTINFO_MM_TYPE_USABLE,

    /// Usable but currently used memory by the kernel or prekernel
    BOOTINFO_MM_TYPE_USED,

    /// Usable memory used by modules that the kernel can take back once it's done with it
    BOOTINFO_MM_TYPE_MODULE,

    /// Usable memory used by the prekernel that the kernel can take back once it's done with it
    BOOTINFO_MM_TYPE_RECLAIMABLE,

    /// Usable memory used by ACPI
    BOOTINFO_MM_TYPE_ACPI_RECLAIMABLE,

    /// ACPI NVS memory
    BOOTINFO_MM_TYPE_ACPI_NVS,

    /// Reserved by firmware
    BOOTINFO_MM_TYPE_RESERVED,

    /// Memory marked as bad by firmware
    BOOTINFO_MM_TYPE_BAD
} bootinfo_mm_type_t;

typedef struct [[gnu::packed]] {
    bootinfo_mm_type_t type;
    uintptr_t phys_base;
    size_t length;
} bootinfo_mm_entry_t;

typedef struct [[gnu::packed]] {
    /// architecture specific id (lapic id on x86_64, hart id on riscv64).
    uint64_t arch_id;

    /// whether this processor is the bootstrap processor.
    bool is_bsp;
} bootinfo_cpu_t;

/// @brief The kind of bus a serial device lives on
typedef enum : uint8_t {
    /// No serial device provided
    BOOTINFO_SERIAL_TYPE_NONE = 0,
    /// @ref bootinfo_serial::base is a physical address
    BOOTINFO_SERIAL_TYPE_MMIO,
    /// @ref bootinfo_serial::base is a port number
    BOOTINFO_SERIAL_TYPE_PIO,
} bootinfo_serial_type_t;

/// @brief A serial device, discovered from ACPI / Device tree
typedef struct [[gnu::packed]] {
    bootinfo_serial_type_t type;
    /// Port number or physical base address
    uint64_t base;
    /// Size of the register block in bytes (0 for PIO)
    uint64_t size;
} bootinfo_serial_t;

typedef struct [[gnu::packed]] {
    uint64_t boot_timestamp;

    // @note: can be 0 if not provided
    uintptr_t rdsp_physical;

    // @note: can be 0 if not provided.
    uintptr_t dtb_physical;

    uintptr_t hhdm_offset;
    uintptr_t hhdm_size;

    uintptr_t pfndb_start;
    uintptr_t pfndb_size;

    uintptr_t pfndb_bitmap_start;
    uintptr_t pfndb_bitmap_size;

    uintptr_t cpulocal_start;
    uintptr_t cpulocal_size;

    /// @note: the bootstrap processor is always the first entry, you can use indexes into this array for core ids
    uint64_t core_count;
    bootinfo_cpu_t* cpus;

    size_t mm_entry_count;
    bootinfo_mm_entry_t* mm_entries;

    size_t kernel_segment_count;
    bootinfo_segment_t* kernel_segments;

    size_t framebuffer_count;
    bootinfo_framebuffer_t* framebuffers;

    size_t module_count;
    bootinfo_module_t* modules;

    // @note: can be nullptr if not provided
    char* command_line;

    /// @note: type is BOOTINFO_SERIAL_TYPE_NONE if not provided.
    bootinfo_serial_t serial;

#if defined(__riscv) && __riscv_xlen == 64
    char* riscv_base_isa_string;
    size_t riscv_extension_count;
    char* (*riscv_extentions)[];

    uint64_t riscv_timebase_frequency;
#endif

#if defined(__ia64__)
    uintptr_t ia64_io_port_base;
    uintptr_t ia64_pal_entry;
#endif
} bootinfo_t;

typedef void (*bootinfo_kernel_entry_point_t)(bootinfo_t* boot_info);
