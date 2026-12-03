#pragma once
#include <boot/bootinfo.h>
#include <efi.h>
#include <protocol/bootinfo.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern EFI_SYSTEM_TABLE* g_efi_system_table;
extern EFI_HANDLE g_efi_image_handle;

typedef struct {
    EFI_MEMORY_DESCRIPTOR* descriptors;
    UINTN descriptor_size;
    UINTN entry_count;
    UINTN map_key;
} efi_memmap_t;

/// @brief Fetch and cache the UEFI memory map into a pool allocation
void efi_get_memory_map(efi_memmap_t* out);

/// @brief Refetch the memory map and exit boot services
/// @return EFI_SUCCESS or the firmware status
EFI_STATUS efi_exit_boot_services(EFI_HANDLE image_handle, efi_memmap_t* out);

void* efi_alloc_pool(size_t size);
void efi_free_pool(void* ptr);

/// @brief Allocate page-aligned memory from the firmware
/// @note Must be called before exiting boot services
/// @return physical base address, or 0 on failure
uintptr_t efi_alloc_pages(size_t page_count);

/// @brief Find a configuration table by GUID
uintptr_t efi_find_config_table(const EFI_GUID* guid);

/// @brief Get the physical base and size of the loaded EFI image
/// @return false if the loaded image protocol could not be queried
[[nodiscard]] bool efi_get_image_range(uintptr_t* out_base, size_t* out_size);

/// @brief Find the ACPI RSDP from configuration tables, preferring ACPI 2.0
uintptr_t efi_find_acpi_rsdp(void);

/// @brief Find the device tree from configuration tables
uintptr_t efi_find_dtb(void);

/// @brief Read an entire file into a allocated pool buffer
/// @note Allocates out_data
/// @note Panics if the file cannot be read
[[nodiscard]] bool efi_read_file(const CHAR16* path, void** out_data, size_t* out_size);

/// @brief efi_read_file but returns false without panicking if the file is absent
[[nodiscard]] bool efi_try_read_file(const CHAR16* path, void** out_data, size_t* out_size);

/// @brief enumerate every UEFI GOP and create a framebuffer description
/// @note allocates the returned array from the firmware pool
/// @return number of framebuffers written to out
size_t efi_gop_get_framebuffers(boot_framebuffer_t** out);

/// @brief Paging level count the firmware currently has enabled
/// @note The EFI boot path's page tables must match this until the kernel handoff
[[nodiscard]] size_t arch_efi_paging_level(void);

/// @brief Control register value that sets the boot page tables (CR3 on x86_64, SATP on riscv64)
uintptr_t arch_efi_get_page_tables(void);

#if defined(__riscv) && __riscv_xlen == 64
/// @brief Determine the boot hart id and store it in g_boot_bsp_arch_id
void arch_efi_discover_boot_hartid(void);
#endif

/// @brief Firmware entry point
[[noreturn]] EFI_STATUS efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE* system_table);

/// @brief Entry point into the generic EFI boot flow
[[noreturn]] void prekernel_efi_boot(void);
