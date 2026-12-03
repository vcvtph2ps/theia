#include <arch.h>
#include <arch/cpuid.h>
#include <arch/cr.h>
#include <arch/gdt.h>
#include <arch/msr.h>
#include <globals.h>
#include <log.h>
#include <memory/pmm.h>
#include <memory/ptm.h>
#include <panic.h>
#include <runtime/mem.h>
#include <stdint.h>

#include "boot/core.h"

#define CORE_STACK_PGCNT 16

#define PAT_UNCACHEABLE 0ULL
#define PAT_WRITE_COMBINING 1ULL
#define PAT_WRITE_THROUGH 4ULL
#define PAT_WRITE_PROTECT 5ULL
#define PAT_WRITE_BACK 6ULL
#define PAT_UNCACHED 7ULL

void arch_setup_page_table_attributes() {
    if(!arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_PAT)) { return; }

    uint8_t pat0 = PAT_WRITE_BACK;
    uint8_t pat1 = PAT_WRITE_THROUGH;
    uint8_t pat2 = PAT_UNCACHED;
    uint8_t pat3 = PAT_UNCACHEABLE;
    uint8_t pat4 = PAT_WRITE_COMBINING;
    uint8_t pat5 = PAT_UNCACHEABLE; // UNUSED
    uint8_t pat6 = PAT_UNCACHEABLE; // UNUSED
    uint8_t pat7 = PAT_UNCACHEABLE; // UNUSED
    uint64_t pat = pat0 | ((uint64_t) pat1 << 8) | ((uint64_t) pat2 << 16) | ((uint64_t) pat3 << 24) | ((uint64_t) pat4 << 32) | ((uint64_t) pat5 << 40) | ((uint64_t) pat6 << 48) | ((uint64_t) pat7 << 56);
    arch_msr_write(ARCH_MSR_PAT_MSR, pat);
}

void machine_setup_control_registers(uint64_t core_id) {
    __asm__ volatile("cli" ::: "memory");

    if(!arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_FXSR)) { panic("FXSR not supported on this CPU!"); }

    // PE, MP, ET, WP, PG
    arch_cr_write_cr0(0x80010013);

    uint64_t cr4 = arch_cr_read_cr4();
    bool la57 = cr4 & (1 << 12);

    // PAE
    cr4 = 0x20;
    if(la57) {
        cr4 |= 1 << 12; // CR4.LA57
    }

    if(core_id == 0) log_print("Enabling optional features %lu: [", core_id);
    if(arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_UMIP)) {
        cr4 |= (1 << 11); // CR4.UMIP
        if(core_id == 0) log_print_raw("UMIP, ");
    }

    if(arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_SMEP)) {
        cr4 |= (1 << 20); // CR4.SMEP
        if(core_id == 0) log_print_raw("SMEP, ");
    }

    if(arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_SMAP)) {
        cr4 |= (1 << 21); // CR4.SMAP
        if(core_id == 0) log_print_raw("SMAP, ");
    }

    if(arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_PAT)) {
        arch_setup_page_table_attributes();
        if(core_id == 0) log_print_raw("PAT, ");
    }

    if(arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_GLOBAL_PAGES)) {
        cr4 |= (1ul << 7); // CR4.PGE
        if(core_id == 0) log_print_raw("PGE, ");
    }

    if(arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_NX_PAGES))
        if(core_id == 0) log_print_raw("NX, ");
    if(core_id == 0) log_print_raw("\b\b]\n");

    arch_cr_write_cr4(cr4);

    if(arch_cpuid_is_feature_supported(ARCH_CPUID_FEATURE_NX_PAGES)) arch_msr_write(ARCH_MSR_EFER, arch_msr_read(ARCH_MSR_EFER) | (1 << 11)); // EFER.NXE
}

void arch_ldt_load_ldt(uint16_t ldtr);

static void machine_setup_gdt(arch_core_start_info_t* block) {
    memcpy(&block->gdt, &g_arch_gdt_static_data, sizeof(arch_gdt_t));

    uintptr_t tss_base = (uintptr_t) &block->tss;
    uint32_t tss_limit = (uint32_t) (sizeof(arch_gdt_tss_t) - 1);
    block->gdt.tss.entry.limit_low = (uint16_t) (tss_limit & 0xFFFF);
    block->gdt.tss.entry.base_low = (uint16_t) (tss_base & 0xFFFF);
    block->gdt.tss.entry.base_mid = (uint8_t) ((tss_base >> 16) & 0xFF);
    block->gdt.tss.entry.access = 0x89; // P=1, DPL=0, available 64-bit TSS
    block->gdt.tss.entry.limit_high_flags = (uint8_t) ((tss_limit >> 16) & 0xF);
    block->gdt.tss.entry.base_high = (uint8_t) ((tss_base >> 24) & 0xFF);
    block->gdt.tss.base_extended = (uint32_t) (tss_base >> 32);
    block->gdt.tss.reserved0 = 0;

    arch_gdt_ptr_t gdtr;
    gdtr.base = (uintptr_t) &block->gdt;
    gdtr.limit = sizeof(arch_gdt_t) - 1;

    uint16_t cs = __builtin_offsetof(arch_gdt_t, code_64);
    uint16_t ds = __builtin_offsetof(arch_gdt_t, data_64);
    uint16_t tr = __builtin_offsetof(arch_gdt_t, tss);

    arch_gdt_load_gdt(&gdtr, cs, ds, tr);
    arch_ldt_load_ldt(0x00);
}

void arch_machine_init(core_start_info_t* core_info, bootinfo_kernel_info_t* kernel_info) {
    (void) kernel_info;

    core_info->stack = ((uintptr_t) pmm_alloc(CORE_STACK_PGCNT) + g_globals_boot_info->hhdm_offset) + (CORE_STACK_PGCNT * PTM_PAGE_GRANULARITY);

    // Only the bsp is brought up by the prekernel, the kernel is responsible for allocating the machine state of the application processors.
    arch_core_start_info_t* core_arch_info = (arch_core_start_info_t*) ((uintptr_t) pmm_alloc(1) + g_globals_boot_info->hhdm_offset);
    memset(core_arch_info, 0, PTM_PAGE_GRANULARITY);
    core_info->arch_pointer = core_arch_info;

    machine_setup_control_registers(core_info->core_id);
    machine_setup_gdt(core_arch_info);
    arch_msr_write(ARCH_MSR_ACTIVE_GS_BASE, core_info->cpu_local);
    arch_msr_write(ARCH_MSR_INACTIVE_GS_BASE, 0);
}
