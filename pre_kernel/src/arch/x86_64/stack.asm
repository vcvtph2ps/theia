; [[noreturn]] void arch_switch_stack_and_address_space(uintptr_t stack_top, uintptr_t page_tables, void (*entry)(void));
; rdi = stack_top
; rsi = page tables (cr3)
; rdx = entry
global arch_switch_stack_and_address_space
arch_switch_stack_and_address_space:
    cli
    cld
    mov rsp, rdi
    xor rbp, rbp
    mov cr3, rsi
    call rdx
    ud2
