opt_arch = fab.option("arch", { "x86_64", "riscv64" }) or "x86_64"
opt_build_type = fab.option("buildtype", { "debug", "release" }) or "debug"

local build_hosted = true

local efi = require("fab.efi")

local result = {
    ["lunar.efi.elf"] = efi["lunar.efi.elf"],
    ["lunar.efi"] = efi["lunar.efi"]
}

if build_hosted then
    local hosted = require("fab.hosted")
    result["lunar.elf"] = hosted["hosted"]
end

return result
