// [[noreturn]] void arch_switch_stack_and_address_space(uintptr_t stack_top, uintptr_t page_tables, void (*entry)(void));
// a0 = stack_top
// a1 = page tables (satp)
// a2 = entry
.section .text
.balign 4
.global arch_switch_stack_and_address_space
.type arch_switch_stack_and_address_space, @function
arch_switch_stack_and_address_space:
    mv sp, a0
    li s0, 0
    csrw satp, a1
    sfence.vma zero, zero
    jr a2
.size arch_switch_stack_and_address_space, . - arch_switch_stack_and_address_space
