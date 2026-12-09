local c = require("lang_c")
local toolchain_flags = require("fab.flags")
local helpers = require("fab.helpers")
local theia_efi = fab.dependency("theia-efi")

local includes = { c.include_dir(theia_efi / "include") }

local efi_objects = helpers.compile_sources({
    sources(theia_efi / ("src/entry-" .. opt_arch .. ".S"))[1],
    sources(theia_efi / "src/relocate.c")[1],
}, toolchain_flags["efi_dependency"], includes, "theia_efi_")

return {
    efi_objects = efi_objects,
    includes = includes,
    linker_script = fab.resolve_source(theia_efi / ("support/" .. opt_arch .. ".lds"))
}
