local c = require("lang_c")
local toolchain_flags = require("fab.flags")
local helpers = require("fab.helpers")

local uacpi = fab.dependency("uacpi")

local includes = { c.include_dir(uacpi / "include"), c.include_dir(fab.project_dir / "kernel/include") }
local uacpi_sources = sources(uacpi:glob("source/*.c"))

local objects = helpers.compile_sources(uacpi_sources, toolchain_flags["dependency"], includes, "")
local efi_objects = helpers.compile_sources(uacpi_sources, toolchain_flags["efi_dependency"], includes, "efi_")

return {
    objects = objects,
    efi_objects = efi_objects,
    includes = { c.include_dir(uacpi / "include") },
}
