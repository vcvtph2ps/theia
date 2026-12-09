local c = require("lang_c")
local toolchain = require("fab.toolchain")
local flags = require("fab.flags")
local helpers = require("fab.helpers")

local deps = {
    require("fab.deps.limine-protocol"),
    require("fab.deps.tartarus-protocol"),
    require("fab.deps.flanterm"),
    require("fab.deps.uacpi"),
    require("fab.deps.zstd")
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

local common_sources = sources((fab.project_dir / "pre_kernel/src/"):glob("**/*.c", "!arch/**", "!boot/efi/**"))
local arch_sources = sources((fab.project_dir / "pre_kernel/src/arch/" / opt_arch):glob("**/*.c", "!efi.c"))
local arch_asm_sources
if opt_arch == "x86_64" then
    arch_asm_sources = sources((fab.project_dir / "pre_kernel/src/arch/x86_64"):glob("**/*.asm"))
else
    arch_asm_sources = sources((fab.project_dir / "pre_kernel/src/arch/" / opt_arch):glob("**/*.S"))
end

local hosted_sources = {}
table.extend(hosted_sources, common_sources)
table.extend(hosted_sources, arch_sources)
table.extend(hosted_sources, arch_asm_sources)

local objects = helpers.compile_sources(hosted_sources, flags["hosted"], include_dirs(), "hosted_")
for _, dep in ipairs(deps) do
    if dep.objects ~= nil then
        table.extend(objects, dep.objects)
    end
end

table.insert(objects, fab.resolve_source(fab.project_dir / "kernel.o"))

local lunar = toolchain["ld"]:link("lunar.elf", objects, {
    "-znoexecstack",
    "-e", "prekernel_entry",
}, fab.resolve_source(fab.project_dir / "support/linker-scripts/" / (opt_arch .. ".lds")))

return {
    ["hosted"] = lunar
}
