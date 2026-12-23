-- For Lamium Server (server/xmake.lua). Version bumps follow the playbook in docs/GAME-UPDATES.md.
includes("levilamina-sdk.lua")
package("levilamina-server-sdk")
    set_description("LeviLamina server headers and release import library")
    levilamina_sdk()
    add_versions("26.60.7", "7705793361a32d13078b9927ed138df6e590358db6a9e16a4f4efca6a8da515d")
    add_resources("26.60.7", "runtime",
        "https://github.com/LiteLDev/LeviLamina/releases/download/v26.60.7/levilamina-v26.60.7-server-release-windows-x64.zip",
        "f09b8f14afd1b1d628962c557d8ec2e87ea73f33cfe87eac622917fdc28a24df")
    add_defines("LL_PLAT_S")
    add_deps("bedrockdata v26.60.6-server.14")
package_end()
