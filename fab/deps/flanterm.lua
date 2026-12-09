local c = require("lang_c")
local toolchain_flags = require("fab.flags")
local helpers = require("fab.helpers")

local flanterm = fab.dependency("flanterm")

local includes = { c.include_dir(flanterm / "src") }
local flanterm_sources = sources(flanterm:glob("src/*.c"))

local hosted_flags = helpers.with_flags(toolchain_flags["dependency"], { "-DFLANTERM_FB_DISABLE_BUMP_ALLOC" })
local efi_flags = helpers.with_flags(toolchain_flags["efi_dependency"], { "-DFLANTERM_FB_DISABLE_BUMP_ALLOC" })

local objects = helpers.compile_sources(flanterm_sources, hosted_flags, includes, "")
local efi_objects = helpers.compile_sources(flanterm_sources, efi_flags, includes, "efi_")

return {
    objects = objects,
    efi_objects = efi_objects,
    includes = includes,
}
