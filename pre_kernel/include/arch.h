#pragma once
#include <boot/core.h>
#include <protocol/bootinfo.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Called very early in BSP startup.
 */
void arch_init_early();

/**
 * @brief Architecture specific ID of the bootstrap processor (lapic id on x86_64, hart id on riscv64)
 */
uint64_t arch_smp_bsp_id();

/**
 * @brief Discover CPUs from the device tree
 * @note Only used when ACPI is unavailable
 */
void arch_smp_discover_dtb();

/**
 * @brief Output a character to the debug console (e.g. serial port).
 */
void arch_debug_putc(char c);

/**
 * @brief Machine initialisation for the bootstrap processor
 * @note Called on the BSP before handoff
 */
void arch_machine_init(core_start_info_t* core_info, bootinfo_kernel_info_t* kernel_info);

/**
 * @brief Prepare the kernel handoff trampoline.
 * @note Called once on the BSP after HHDM mappings have been created.
 */
void arch_prepare_handoff();

/**
 * @brief Handoff to the kernel
 * @param boot_info only passed to the kernel on the BSP
 */
[[noreturn]] void arch_handoff_to_kernel(bootinfo_kernel_entry_point_t entry, uintptr_t stack, bootinfo_t* boot_info);

/**
 * @brief Hint to the CPU that we are in a spin wait loop.
 */
void arch_spin_hint();

/**
 * @brief Switch to a new stack and address space, then jump to entry
 * @param stack_top top of the new stack
 * @param page_tables architecture page table value (CR3 on x86_64, SATP on riscv64)
 */
[[noreturn]] void arch_switch_stack_and_address_space(uintptr_t stack_top, uintptr_t page_tables, void (*entry)(void));

/**
 * @brief Bring up architecture specific cpu state
 * @note Safe to call more than once
 * @param core_id the current core id
 */
void machine_setup_control_registers(uint64_t core_id);

#ifdef __x86_64__
/**
 * @brief Setup PAT, needs to happen before any write combining mappings are used
 */
void arch_setup_page_table_attributes();

/**
 * @brief Probes for a serial device the kernel can use when ACPI did not describe one
 */
bool arch_probe_serial(bootinfo_serial_t* out);
#endif

#if defined(__riscv) && __riscv_xlen == 64
/**
 * @brief Parse architecture specific information from the FDT/ACPI and store it in the bootinfo struct for the kernel.
 */
bool arch_parse_extentions();
#endif
