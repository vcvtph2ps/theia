#pragma once
#include <stdarg.h>

#ifdef PREKERNEL_PLATFORM_EFI
#include <boot/bootinfo.h>
#endif

void log_vprint_raw(const char* fmt, va_list val);
[[gnu::format(printf, 1, 2)]] void log_print_raw(const char* fmt, ...);

void log_vprint(const char* fmt, va_list val);
[[gnu::format(printf, 1, 2)]] void log_print(const char* fmt, ...);

void log_framebuffer_init();

#ifdef PREKERNEL_PLATFORM_EFI
/// @brief Bring up framebuffer logging while still running on the firmware identity map
void log_framebuffer_init_early(const boot_framebuffer_t* framebuffer);
#endif
