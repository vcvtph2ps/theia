local c = require("lang_c")
local tartarus_protocol = fab.dependency("tartarus")

return {
    includes = { c.include_dir(tartarus_protocol) },
}
