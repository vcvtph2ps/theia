#include <arch/cr.h>
#include <boot/efi.h>
#include <memory/ptm.h>
#include <stddef.h>
#include <stdint.h>

size_t arch_efi_paging_level(void) {
    return (arch_cr_read_cr4() & (1u << 12)) ? 5 : 4;
}

uintptr_t arch_efi_get_page_tables(void) {
    return g_ptm.tplt;
}
