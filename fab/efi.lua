local c = require("lang_c")
local toolchain = require("fab.toolchain")
local flags = require("fab.flags")
local helpers = require("fab.helpers")
local theia_efi = require("fab.deps.theia-efi")

local objcopy_rule = fab.define_rule(
    "objcopy_to_bin",
    toolchain.objcopy.path:gsub("@", "@@") .. " -O binary @IN@ @OUT@",
    "Objcopying @IN@ to a binary @OUT@"
)

local pad_rule = fab.define_rule(
    "postprocess_efi",
    tostring(fab.project_dir / "scripts/pad.sh") .. " @IN@ @OUT@ 4096",
    "Postprocessing @IN@ to @OUT@"
)

local deps = {
    require("fab.deps.flanterm"),
    require("fab.deps.uacpi"),
    require("fab.deps.zstd"),
    theia_efi
}

if opt_arch == "riscv64" then
    deps[#deps + 1] = require("fab.deps.libfdt")
end

local function include_dirs()
    local result = {
        c.include_dir(fab.project_dir / ("pre_kernel/include/arch/" .. opt_arch)),
        c.include_dir(fab.project_dir / "pre_kernel/include"),
        c.include_dir(fab.project_dir / "pre_kernel/public")
    }

    for _, dep in ipairs(deps) do
        if dep.includes ~= nil then
            table.extend(result, dep.includes)
        end
    end

    return result
end

local common_sources = sources((fab.project_dir / "pre_kernel/src/"):glob("**/*.c", "!arch/**", "!boot/hosted/**"))
local arch_sources = sources((fab.project_dir / "pre_kernel/src/arch/" / opt_arch):glob("**/*.c"))
local arch_asm_sources
if opt_arch == "x86_64" then
    arch_asm_sources = sources((fab.project_dir / "pre_kernel/src/arch/x86_64"):glob("**/*.asm"))
else
    arch_asm_sources = sources((fab.project_dir / "pre_kernel/src/arch/" / opt_arch):glob("**/*.S"))
end

local all_sources = {}
table.extend(all_sources, common_sources)
table.extend(all_sources, arch_sources)
table.extend(all_sources, arch_asm_sources)

local objects = helpers.compile_sources(all_sources, flags["efi"], include_dirs(), "efi_")
for _, dep in ipairs(deps) do
    if dep.efi_objects ~= nil then
        table.extend(objects, dep.efi_objects)
    end
end

table.insert(objects, fab.resolve_source(fab.project_dir / "kernel.o"))

local lunar = toolchain["ld"]:link("lunar.efi.elf", objects, {
    "-znoexecstack",
    "-pie",
    "-zcommon-page-size=0x1000",
    "-zmax-page-size=0x1000",
}, theia_efi.linker_script)

local lunar_bin = objcopy_rule:build("lunar.efi.bin", { lunar }, {})
local lunar_efi = pad_rule:build("lunar.efi", { lunar_bin }, {})

return {
    ["lunar.efi.elf"] = lunar,
    ["lunar.efi"] = lunar_efi
}
