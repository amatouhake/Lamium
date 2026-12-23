-- Version bumps follow the playbook in docs/GAME-UPDATES.md.
includes("levilamina-sdk.lua")
package("levilamina-client-sdk")
    set_description("LeviLamina client headers and release import library")
    levilamina_sdk()
    add_versions("26.60.4", "c2e1207b604b9a38edcbf72d52be75601e450dc34950c0863c7171a63594cad9")
    add_resources("26.60.4", "runtime",
        "https://github.com/LiteLDev/LeviLamina/releases/download/v26.60.4/levilamina-v26.60.4-client-release-windows-x64.zip",
        "271594031c223d2de8f8f2137ba01320bafa6ba04128f0b9f4af0fb3763b4596")
    add_defines("LL_PLAT_C")
    add_deps("bedrockdata v26.60.5-client.11")
package_end()
