-- Lamium Server: the DLL for dedicated servers (docs/SERVER.md). A project of
-- its own, because the server's SDK and the client's (../xmake.lua) cannot be
-- configured together:
--   cd server && xmake f -P . -a x64 -m release -p windows -y && xmake build -P . LamiumServer
-- (-P . keeps xmake from taking the project one folder up.)
add_rules("mode.debug", "mode.release")
set_policy("package.requires_lock", true)
set_license("LGPL-3.0-only")

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

-- LeviBuildScript's link and pack rules read it.
option("target_type")
    set_default("server")
    set_showmenu(true)
    set_values("server")
option_end()

option("file_transfer_trial")
    set_default(false)
    set_showmenu(true)
    set_description("L-506: the server's end of the trial of ../xmake.lua's option of the same name")
option_end()

includes("../packages/levilamina-server-sdk.lua")
add_requires("levilamina-server-sdk 26.60.7", {configs = {shared = true}})
add_requires("levibuildscript")

if not has_config("vs_runtime") then
    set_runtimes("MD")
end
-- Same as in ../xmake.lua: both are released from one tag.
local lamiumVersion = "0.12.0"

target("LamiumServer")
    set_toolchains("clang-cl")
    set_languages("c++20")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker", {modVersion = lamiumVersion})
    if has_config("file_transfer_trial") then add_defines("LAMIUM_FILE_TRANSFER_TRIAL") end
    add_syslinks("bcrypt")
    add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1")
    set_exceptions("none") -- To avoid conflicts with /EHa.
    add_cxflags("/EHa", "/utf-8", "/W4")
    add_cxflags("/EHs", "-Wno-microsoft-cast", "-Wno-invalid-offsetof", "-Wno-pragma-system-header-outside-header",
        {tools = {"clang_cl"}})
    add_packages("levilamina-server-sdk")
    set_kind("shared")
    set_symbols("debug")
    add_includedirs("../src")
    add_headerfiles("../src/common/**.h", "../src/server/**.h")
    add_files("../src/common/**.cpp", "../src/server/**.cpp")
    after_build(function (target)
        local destination = path.join(os.projectdir(), "bin", target:name())
        for _, notice in ipairs({"COPYING", "COPYING.LESSER", "THIRD_PARTY_NOTICES.md", "licenses"}) do
            os.cp(path.join(os.projectdir(), "..", notice), destination)
        end
    end)
