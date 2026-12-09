local c = require("lang_c")
local limine_protocol = fab.dependency("limine-protocol")

return {
    includes = { c.include_dir(limine_protocol / "include") },
}
