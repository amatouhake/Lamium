add_rules("mode.debug", "mode.release")
set_license("LGPL-3.0-only")

-- Single source for the manifest version and the string the Debug View shows.
local lamiumVersion = "0.12.0"
set_policy("package.requires_lock", true)

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

-- This project builds the client's DLL only (server/xmake.lua: Lamium Server). The option is kept because LeviBuildScript's
-- link/pack rules read it, but "client" is the only accepted value.
option("target_type")
    set_default("client")
    set_showmenu(true)
    set_values("client")
option_end()

option("restock_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Enable bounded HUD mapping and restock use diagnostics")
option_end()

option("automation_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Observe bounded vanilla button registration and dispatch diagnostics")
option_end()

option("research_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Enable bounded diagnostics for research items L-36, L-37, L-40, L-44, L-49 and L-58")
option_end()

option("world_probe")
    set_default(false)
    set_showmenu(true)
    set_description("Read-only probes for L-249, L-33, L-30, L-414 and L-448: log the chunk tick range, nearby actors' age and breeding components, the dragon's part boxes and nearby redstone every 5 s, and the bundle tooltip's state; hides the bundle panel every other 3 s and logs its parts")
option_end()

option("item_screen_probe")
    set_default(false)
    set_showmenu(true)
    set_description("L-359: log the item screens' names, window boxes and controls, time 300 icons beside the window, and let Lamium's screen open over container screens")
option_end()

option("recipe_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-116: write the recipe table the client holds to logs/recipe-table-*.txt (read-only)")
option_end()

option("spawn_area_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Issue #32: log the hardcoded spawn areas the client holds for the chunks around the player")
option_end()

option("icon_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Enable bounded diagnostics for L-91/L-119 (vanilla slot icon routes vs Lamium's icon calls)")
option_end()

option("frame_profile")
    set_default(false)
    set_showmenu(true)
    set_description("L-105: log every 5 s of play the frame time, its 1 % low and the time in game stages and in Lamium's own work")
option_end()

option("feature_skip")
    set_default(false)
    set_showmenu(true)
    set_description("Diagnostics: skip the features named in mods/Lamium/skip-features.txt at start")
option_end()

option("unverified_game")
    set_default(false)
    set_showmenu(true)
    set_description("L-137 test build: treat the game as unverified so every version-sensitive path stays vanilla")
option_end()

option("hud_editor_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Log the HUD layout editor's frame rate, pointer updates and lag behind the OS cursor while dragging")
option_end()

option("ui_draw_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Log the world map's frame time and the rectangles Lamium's widgets fill per frame")
option_end()

option("label_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-425: log text widths and mark where labels place their runs (schematic menu key card, key cap '+')")
option_end()

option("inventorymove_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Enable L-132 trial: feed the movement keys while the inventory screen is open, with a log")
option_end()

option("craft_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-359/L-165 read-only diagnostics: recipe book picks, craft requests and answers, item screens' controls")
option_end()

option("repeat_trade_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-166 read-only diagnostics: trade buttons, vanilla requests and authoritative updates")
option_end()

option("language_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-167 read-only diagnostics: vanilla language selection, observers and resource pack stacks")
option_end()

option("server_pack_skip")
    set_default(false)
    set_showmenu(true)
    set_description("L-167 research only, with language_trace: accept server resource packs but apply none of them locally")
option_end()

option("transfer_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Observe Inventory Transfer input, queue and requests")
option_end()

option("placement_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Enable bounded local placement diagnostics")
option_end()

option("shape_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Enable bounded local shape world-identity diagnostics")
option_end()

option("server_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Log what identifies the joined server (address forms, ids, level id and name), for L-343")
option_end()

option("camera_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Enable bounded read-only render camera diagnostics")
option_end()

option("camera_probe")
    set_default(false)
    set_showmenu(true)
    set_description("Experimental render-only rotation while Zoom is held (enables camera trace)")
option_end()

option("tooltip_draw_probe")
    set_default(false)
    set_showmenu(true)
    set_description("L-516 research: Lamium's tooltip lines added while the tooltip is drawn, not to the item's hover text, with a log")
option_end()

option("sneak_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-410 research: log what each client use call saw of sneaking and whether it changed its block")
option_end()

option("radar_icon_probe")
    set_default(false)
    set_showmenu(true)
    set_description("L-85, L-330 research: log each radar face built to logs/radar-faces.bmp, and once per world every mob kind's face to logs/radar-sweep.*")
option_end()

option("schematic_perf_trace")
    set_default(false)
    set_showmenu(true)
    set_description("Schematic C: log ghost frame time, section rebuilds and their reasons every 5 s")
option_end()

option("block_change_probe")
    set_default(false)
    set_showmenu(true)
    set_description("L-426 probe: log which block changes a listener on the player's block source is told of, every 5 s")
option_end()

option("schematic_model_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-115: log how each schematic entity model is chosen and posed")
option_end()

option("desync_probe")
    set_default(false)
    set_showmenu(true)
    set_description("L-299 research: F8/F9 arm a client-only hotbar swap (held slot / two slots right of it); logs inventory traffic and lasting slot differences")
option_end()

option("blend_queue_probe")
    set_default(false)
    set_showmenu(true)
    set_description("L-442 research: log the world's Blend chunk queue every ten seconds")
option_end()

option("ghost_probe")
    set_default(false)
    set_showmenu(true)
    set_description("L-93 research: F7 draws test blocks with candidate ghost render paths")
option_end()

option("assist_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-265 research: log each use press the placement assist sees (hook, hit, aimed ghost)")
option_end()

option("assist_timing_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-440 research: log each placement assist press's time to the hand, the send and the block seen")
option_end()

option("mining_timing_trace")
    set_default(false)
    set_showmenu(true)
    set_description("L-493 research: log each block mined, its time from the first start to the break, its starts and attack presses, the tool, effects and Auto attack mode")
option_end()

option("camera_position_probe")
    set_default(false)
    set_showmenu(true)
    set_description("Experimental render-only camera translation while Zoom is held")
option_end()

includes("packages/levilamina-client-sdk.lua")
-- A new SDK (game or LeviLamina version): follow the playbook in
-- docs/GAME-UPDATES.md; the verified game in src/client/app/Versions.cpp changes last.
add_requires("levilamina-client-sdk 26.60.4", {configs = {shared = true}})

add_requires("levibuildscript")
add_requires("nlohmann_json v3.12.0")
add_requires("zstd 1.5.7", {configs = {shared = false}})

if not has_config("vs_runtime") then
    set_runtimes("MD")
end

target("Lamium")
    if has_config("server_trace") then add_defines("LAMIUM_SERVER_TRACE") end
    if has_config("automation_trace") then add_defines("LAMIUM_AUTOMATION_TRACE") end
    if has_config("restock_trace") then add_defines("LAMIUM_RESTOCK_TRACE") end
    if has_config("camera_trace") or has_config("camera_probe") or has_config("camera_position_probe") then add_defines("LAMIUM_CAMERA_TRACE") end
    if has_config("camera_probe") then add_defines("LAMIUM_CAMERA_PROBE") end
    if has_config("camera_position_probe") then add_defines("LAMIUM_CAMERA_POSITION_PROBE") end
    if has_config("shape_trace") then add_defines("LAMIUM_SHAPE_TRACE") end
    if has_config("radar_icon_probe") then add_defines("LAMIUM_RADAR_ICON_PROBE") end
    if has_config("placement_trace") then add_defines("LAMIUM_PLACEMENT_TRACE") end
    if has_config("assist_trace") then add_defines("LAMIUM_ASSIST_TRACE") end
    if has_config("assist_timing_trace") then add_defines("LAMIUM_ASSIST_TIMING") end
    if has_config("mining_timing_trace") then add_defines("LAMIUM_MINING_TIMING") end
    if has_config("tooltip_draw_probe") then add_defines("LAMIUM_TOOLTIP_DRAW_PROBE") end
    if has_config("sneak_trace") then add_defines("LAMIUM_SNEAK_TRACE") end
    if has_config("research_trace") then add_defines("LAMIUM_RESEARCH_TRACE") end
    if has_config("world_probe") then add_defines("LAMIUM_WORLD_PROBE") end
    if has_config("ghost_probe") then add_defines("LAMIUM_GHOST_PROBE") end
    if has_config("blend_queue_probe") then add_defines("LAMIUM_BLEND_QUEUE_PROBE") end
    if has_config("desync_probe") then add_defines("LAMIUM_DESYNC_PROBE") end
    if has_config("schematic_model_trace") then add_defines("LAMIUM_SCHEMATIC_MODEL_TRACE") end
    if has_config("schematic_perf_trace") then add_defines("LAMIUM_SCHEMATIC_PERF_TRACE") end
    if has_config("block_change_probe") then add_defines("LAMIUM_BLOCK_CHANGE_PROBE") end
    if has_config("transfer_trace") then add_defines("LAMIUM_TRANSFER_TRACE") end
    if has_config("item_screen_probe") then add_defines("LAMIUM_ITEM_SCREEN_PROBE") end
    if has_config("recipe_trace") then add_defines("LAMIUM_RECIPE_TRACE") end
    if has_config("spawn_area_trace") then add_defines("LAMIUM_SPAWN_AREA_TRACE") end
    if has_config("icon_trace") then add_defines("LAMIUM_ICON_TRACE") end
    if has_config("repeat_trade_trace") then add_defines("LAMIUM_REPEAT_TRADE_TRACE") end
    if has_config("craft_trace") then add_defines("LAMIUM_CRAFT_TRACE") end
    if has_config("language_trace") then add_defines("LAMIUM_LANGUAGE_TRACE") end
    if has_config("server_pack_skip") then add_defines("LAMIUM_SERVER_PACK_SKIP") end
    if has_config("inventorymove_trace") then add_defines("LAMIUM_INVENTORYMOVE_TRACE") end
    if has_config("hud_editor_trace") then add_defines("LAMIUM_HUD_EDITOR_TRACE") end
    if has_config("ui_draw_trace") then add_defines("LAMIUM_UI_DRAW_TRACE") end
    if has_config("label_trace") then add_defines("LAMIUM_LABEL_TRACE") end
    if has_config("frame_profile") then add_defines("LAMIUM_FRAME_PROFILE") end
    if has_config("feature_skip") then add_defines("LAMIUM_FEATURE_SKIP") end
    if has_config("unverified_game") then add_defines("LAMIUM_UNVERIFIED_GAME") end
    -- L-305: remove once the SDK links what it still holds back.
    add_defines("LAMIUM_MCAPI_PENDING")
    add_rules("@levibuildscript/linkrule")
    add_rules("@levibuildscript/modpacker", {modVersion = lamiumVersion})
    add_defines('LAMIUM_VERSION="' .. lamiumVersion .. '"')
    if is_plat("windows") then
        add_defines("NOMINMAX", "UNICODE")
        set_exceptions("none") -- To avoid conflicts with /EHa.
        add_cxflags( "/EHa", "/utf-8", "/W4", "/w44265", "/w44289", "/w44296", "/w45263", "/w44738", "/w45204")
        add_cxflags(
            "/EHs",
            "-Wno-microsoft-cast",
            "-Wno-invalid-offsetof",
            "-Wno-c++2b-extensions",
            "-Wno-microsoft-include",
            "-Wno-ignored-qualifiers",
            "-Wno-missing-field-initializers",
            "-Wno-potentially-evaluated-expression",
            "-Wno-pragma-system-header-outside-header",
            {tools = {"clang_cl"}}
        )
        set_toolchains("clang-cl")
        -- SystemInfo reads the registry and display adapter for Debug View.
        add_syslinks("advapi32", "user32", "shell32", "bcrypt")
    end
    add_packages("levilamina-client-sdk", "nlohmann_json", "zstd")
    set_kind("shared")
    set_languages("c++20")
    set_symbols("debug")
    add_headerfiles("src/**.h")
    -- src/server/app is the entry of Lamium Server (server/xmake.lua).
    add_files("src/**.cpp|server/app/**.cpp")
    add_includedirs("src/client", "src")
    after_build(function (target)
        local destination = path.join(os.projectdir(), "bin", target:name())
        os.mkdir(destination)
        os.cp("COPYING", destination)
        os.cp("COPYING.LESSER", destination)
        os.cp("THIRD_PARTY_NOTICES.md", destination)
        os.cp("licenses", destination)
    end)

-- Unit tests for the pure (game-independent) view math/state. Not built by
-- default: `xmake build LamiumTests && xmake run LamiumTests`.
target("LamiumTests")
    set_kind("binary")
    set_rundir(os.projectdir())
    set_default(false)
    set_languages("c++20")
    add_includedirs("src/client", "src")
    add_files("tests/**.cpp")
    add_files("src/client/settings/SettingsStore.cpp")
    add_files("src/client/overlay/ShapeDocument.cpp")
    add_files("src/client/overlay/ShapeStore.cpp")
    add_files("src/common/AtomicFile.cpp", "src/common/ContentName.cpp")
    add_syslinks("bcrypt")
    add_files("src/client/features/map/WaypointStore.cpp")
    add_files("src/server/SharedBook.cpp", "src/server/SharedFiles.cpp", "src/server/SharedMap.cpp")
    add_files("src/client/features/map/Dimensions.cpp")
    add_files("src/client/features/inventory/DeathLayoutStore.cpp")
    add_files("src/client/features/recipes/RecipeNotesStore.cpp")
    add_files("src/client/features/schematic/Nbt.cpp", "src/client/features/schematic/Structure.cpp", "src/client/features/schematic/PlacementStore.cpp")
    add_files("src/client/features/information/BlockEntityRows.cpp")
    add_files("src/client/features/inventory/sort/**.cpp")
    add_packages("nlohmann_json", "zstd")
    if is_plat("windows") then
        add_cxflags("/utf-8", "/W4")
        set_toolchains("clang-cl")
    end

-- Writes docs/demos/kit/lamium-data.js for the design mockups from the pure headers (docs/demos/README.md).
target("LamiumDemoData")
    set_kind("binary")
    set_rundir(os.projectdir())
    set_default(false)
    set_languages("c++20")
    add_includedirs("src/client", "src")
    add_files("tools/DemoData.cpp")
    add_packages("nlohmann_json")
    if is_plat("windows") then
        add_cxflags("/utf-8", "/W4")
        set_toolchains("clang-cl")
    end

-- Writes docs/settings/<language>.md, the settings list, from the same pure headers (L-451).
target("LamiumSettingsDocs")
    set_kind("binary")
    set_rundir(os.projectdir())
    set_default(false)
    set_languages("c++20")
    add_includedirs("src/client", "src")
    add_files("tools/SettingsDocs.cpp")
    if is_plat("windows") then
        add_cxflags("/utf-8", "/W4")
        set_toolchains("clang-cl")
    end

-- SDK data-layout checks that do not launch Minecraft or call engine symbols.
target("LamiumNativeTests")
    set_kind("binary")
    set_default(false)
    set_languages("c++20")
    add_includedirs("src/client", "src")
    add_packages("levilamina-client-sdk")
    add_files("tests-native/**.cpp", "src/client/features/camera/CameraMovementInput.cpp")
    add_defines("NOMINMAX", "UNICODE")
    if is_plat("windows") then
        add_cxflags("/utf-8", "/W4")
        set_toolchains("clang-cl")
    end

