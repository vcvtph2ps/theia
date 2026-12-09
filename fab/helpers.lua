local toolchain = require("fab.toolchain")

local function compile_sources(srcs, flags, directories, prefix)
    local objects = {}
    for _, source in ipairs(srcs) do
        local name = prefix .. generator_artifact_name(source) .. ".o"
        if opt_arch == "x86_64" and source.path:ends_with(".asm") then
            table.insert(objects, toolchain["nasm"]:assemble(name, source, { "-f", "elf64", "-Werror" }, name .. ".d"))
        else
            table.insert(objects, toolchain["compiler"]:compile_object(name, source, directories, flags, name .. ".d"))
        end
    end
    return objects
end


-- @brief Return a copy of `flags` with `extra` appended.
local function with_flags(flags, extra)
    local result = {}
    table.extend(result, flags)
    table.extend(result, extra)
    return result
end

return {
    ["compile_sources"] = compile_sources,
    ["with_flags"] = with_flags
}
