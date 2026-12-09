local helpers = require("fab.helpers")
local toolchain = require("fab.toolchain")
local base_flags = {
    "-std=gnu23",
    "-ffreestanding",
    "-fno-strict-aliasing",
    "-Wimplicit-fallthrough",
    "-Wmissing-field-initializers",
    "-fdiagnostics-color=always",
    "-DUACPI_BAREBONES_MODE",
    "-DUACPI_FORMATTED_LOGGING",
}

local warning_flags
if toolchain["toolchain_is_clang"] then
    warning_flags = {
        "-Wall",
        "-Wextra",
        "-Wvla",
        "-Werror",
        "-Wno-language-extension-token",
        "-Wno-gnu-zero-variadic-macro-arguments",
        "-Wno-gnu-statement-expression-from-macro-expansion",
        "-Wno-extra-semi",
        "-Wno-error=unused-function",
        "-Wmissing-prototypes",
        "-Wdocumentation",
        "-Wno-error=documentation",
        "-Wmissing-noreturn",
    }
else
    warning_flags = {
        "-Wall",
        "-Wextra",
        "-Wvla",
        "-Werror",
        "-Wpedantic",
        "-Wno-error=pedantic",
        "-Wmissing-prototypes",
        "-Wmissing-noreturn",
    }
end

local optmization_flags
if opt_build_type == "debug" then
    table.insert(base_flags, "-D__DEBUG__")
    optmization_flags = { "-Og", "-g", "-fno-lto", "-fno-omit-frame-pointer" }
else
    table.insert(base_flags, "-D__RELEASE__")
    optmization_flags = { "-O3", "-flto", "-g" }
end

local kernel_target_flags
local efi_target_flags
if opt_arch == "x86_64" then
    local target_flags = {
        "--target=x86_64-none-elf",
        "-mno-red-zone",
        "-mgeneral-regs-only",
        "-mabi=sysv",
    }
    kernel_target_flags = helpers.with_flags(target_flags, { "-mcmodel=kernel" })
    efi_target_flags = helpers.with_flags(target_flags, { "-fpie" })
elseif opt_arch == "riscv64" then
    local target_flags = {
        "--target=riscv64-none-elf",
        "-march=rv64imac_zicsr_zifencei_zihintpause",
        "-mabi=lp64",
        "-mcmodel=medany",
        "-mno-relax",
        "-msmall-data-limit=8"
    }
    kernel_target_flags = target_flags
    efi_target_flags = helpers.with_flags(target_flags, { "-fpie" })
else
    local target_flags = {
        "--target=x86_64-none-elf",
        "-mno-red-zone",
        "-mgeneral-regs-only",
        "-mabi=sysv",
    }
    kernel_target_flags = helpers.with_flags(target_flags, { "-mcmodel=kernel" })
    efi_target_flags = helpers.with_flags(target_flags, { "-fpie" })
end

local kernel_base_flags = helpers.with_flags(base_flags, kernel_target_flags)
local efi_base_flags = helpers.with_flags(base_flags, efi_target_flags)

local dependency_flags = helpers.with_flags(kernel_base_flags, optmization_flags)
local efi_dependency_flags = helpers.with_flags(efi_base_flags, optmization_flags)

local hosted_flags = helpers.with_flags(kernel_base_flags, warning_flags)
local efi_flags = helpers.with_flags(efi_base_flags, warning_flags)
table.extend(efi_flags, { "-fno-stack-protector", "-DPREKERNEL_PLATFORM_EFI" })

return {
    ["base"] = kernel_base_flags,
    ["efi_base"] = efi_base_flags,
    ["dependency"] = dependency_flags,
    ["efi_dependency"] = efi_dependency_flags,
    ["efi"] = efi_flags,
    ["hosted"] = hosted_flags,
}
