#include "app/PausedFeatures.h"
#include "settings/SettingsStore.h"
#include "settings/Options.h"
#include "features/information/DebugVanillaHud.h"
#include "features/inventory/FakeOffhandPlan.h"
#include "features/visuals/EffectVisibility.h"
#include "input/ToggleAction.h"
#include "ui/SettingsRows.h"
#include "ui/Translations.h"
#include <unordered_set>
#include <chrono>
#include <fstream>
#include <sstream>
#include <limits>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#define NOMINMAX
#include <Windows.h>
#endif
void check(bool, char const*);
void settingsStoreTests() {
    using namespace lamium;
    {
        using namespace recipes::band;
        check(decodeSettings("{}").inventory.bands == defaultLayout(), "the bands start as today's (L-374)");
        check(decodeSettings("{}").inventory.recipesBackdrop == 50
                  && decodeSettings(R"({"inventory":{"recipesBackdrop":0}})").inventory.recipesBackdrop == 0
                  && decodeSettings(R"({"inventory":{"recipesBackdrop":300}})").inventory.recipesBackdrop == 100,
              "the panels' backdrop starts at today's 50 %, loads 0 and clamps (L-454)");
        auto bands = decodeSettings(R"({"inventory":{"bands":{"right":[{"page":"items","share":60},{"page":"plan","share":40},{"page":"nope"}],"top":[{"page":"favorites"}],"left":"x"}}})").inventory.bands;
        check(bands.regions[Left].empty() && bands.regions[Right].size() == 2 && bands.regions[Right][1] == Panel{Page::Plan, 40}
                  && bands.regions[Top].size() == 1 && bands.regions[Top][0].share == 100,
              "the bands load by region and page, leaving out what is unknown or malformed");
    }
    check(decodeSettings("{}").camera.zoomSmoothness == 0
              && decodeSettings(R"({"camera":{"zoomSmoothness":60}})").camera.zoomSmoothness == 60
              && decodeSettings(R"({"camera":{"smoothZoom":true,"zoomSmoothness":60}})").camera.zoomSmoothness == 60
              && decodeSettings(R"({"camera":{"smoothZoom":false,"zoomSmoothness":60}})").camera.zoomSmoothness == 0,
          "Zoom smoothness starts off, and an old off Smooth zoom switch reads as 0 % (L-435)");
    check(decodeSettings("{}").information.targetSchematic
          && !decodeSettings(R"({"information":{"targetSchematic":false}})").information.targetSchematic,
          "schematic information on the target card is on unless turned off");
    check(!decodeSettings(R"({"information":{"targetSchematic":0}})").information.targetSchematic
          && decodeSettings(R"({"information":{"targetSchematic":2}})").information.targetSchematic,
          "a display mode number from a test build reads as on or off");
    {
        auto none = decodeSettings("{}").visuals;
        check(!none.blockHighlight && none.highlightBlocks.empty(), "block highlight starts off with an empty list");
        auto loaded = decodeSettings(R"({"visuals":{"blockHighlight":true,"highlightBlocks":[{"name":"minecraft:diamond_ore","color":5},{"name":"minecraft:diamond_ore"},{"color":2},"x",{"name":"minecraft:ancient_debris"}]}})").visuals;
        check(loaded.blockHighlight && loaded.highlightBlocks.size() == 2 && loaded.highlightBlocks[0].color == 5
                  && loaded.highlightBlocks[1] == visuals::highlight::Entry{"minecraft:ancient_debris", 0},
              "the highlight list loads names and colors and skips malformed or repeated entries");
        check(none.highlightColor == visuals::highlight::Look::Rainbow && none.highlightStrength == 50,
              "the highlight starts as the rainbow at 50 %");
        auto look = decodeSettings(R"({"visuals":{"highlightColor":"pink","highlightStrength":250}})").visuals;
        check(look.highlightColor == visuals::highlight::Look::Pink && look.highlightStrength == 100,
              "the highlight color loads by name and the strength is clamped");
        check(decodeSettings(R"({"visuals":{"highlightColor":"teal"}})").visuals.highlightColor == visuals::highlight::Look::Rainbow,
              "an unknown highlight color falls back to the rainbow");
    }
    {
        check(decodeSettings("{}").visuals.hideNausea
              && !decodeSettings(R"({"visuals":{"hideNausea":false}})").visuals.hideNausea,
              "nausea color is selected by default and loads independently");
        Settings value;
        value.visuals.hideNausea = false;
        check(input::defaultChord(input::Action::HideNausea).empty()
              && input::toggleAction(value,input::Action::HideNausea) && value.visuals.hideNausea
              && !value.visuals.hideEffects && value.visuals.hideParticles,
              "the unbound nausea key changes only its selection while the master is off");
        using visuals::hideNauseaMesh;
        check(hideNauseaMesh(visuals::effectMask(true,false,false,false,true),true,
                  "ui_texture_and_color_blur_additive","textures/misc/nausea")
              && !hideNauseaMesh(visuals::effectMask(false,true,true,true,true),true,
                  "ui_texture_and_color_blur_additive","textures/misc/nausea")
              && !hideNauseaMesh(visuals::effectMask(true,true,true,true,false),true,
                  "ui_texture_and_color_blur_additive","textures/misc/nausea"),
              "only the nausea child and active master hide its observed draw route");
        check(!hideNauseaMesh(15,false,"ui_texture_and_color_blur_additive","textures/misc/nausea")
              && !hideNauseaMesh(15,true,"ui_textured_and_glcolor","textures/ui/nausea_effect")
              && !hideNauseaMesh(15,true,"on_screen_effect","textures/ui/frozen_effect")
              && !hideNauseaMesh(15,true,"ui_texture_and_color_blur_additive","textures/misc/nausea_extra")
              && !hideNauseaMesh(15,true,"other","textures/misc/nausea"),
              "other owners, status icons, frozen effects and partial route matches stay visible");
    }
    {
        auto none = decodeSettings("{}").visuals;
        check(none.hideWater && none.hideLava && none.hidePowderSnow && !none.hideEffects,
              "immersion effects are selected by default under a master that starts off");
        auto loaded = decodeSettings(R"({"visuals":{"hidePumpkin":true,"hideLava":false}})").visuals;
        check(!loaded.hideLava && loaded.hideWater && loaded.hidePowderSnow,
              "each immersion effect loads independently; a parked frame key is ignored");
        for (auto action : {input::Action::HideWater, input::Action::HideLava, input::Action::HidePowderSnow})
            check(input::defaultChord(action).empty(), "new effect keys are unbound");
        Settings value;
        value.visuals.hideWater = false;
        check(input::toggleAction(value,input::Action::HideWater) && value.visuals.hideWater
              && !value.visuals.hideEffects && value.visuals.hideLava,
              "an effect key edits only its own selection while the master is off");
        using namespace visuals;
        EffectSelection all{true, true, true, true, true, true, true};
        check(effectMask(false, all) == 0 && effectMask(true, all) == (15 | mediumBits)
              && effectMask(true, EffectSelection{.lava = true}) == lavaBit
              && effectMask(true, EffectSelection{.powderSnow = true}) == powderSnowBit,
              "the master gates every effect and each child sets only its own bit");
        check(overlayMeshBit("on_screen_effect","textures/ui/frozen_effect") == powderSnowBit
              && overlayMeshBit("ui_texture_and_color_blur_additive","textures/misc/nausea") == nauseaBit,
              "each overlay is identified by its own vanilla resource");
        check(overlayMeshBit("on_screen_effect","textures/misc/pumpkinblur") == 0
              && overlayMeshBit("on_screen_effect","textures/ui/spyglass_scope") == 0
              && overlayMeshBit("ui_textured_and_glcolor","textures/ui/frozen_effect") == 0
              && overlayMeshBit("on_screen_effect","textures/misc/pumpkinblur_extra") == 0
              && overlayMeshBit("on_screen_effect","") == 0,
              "parked frames, other frozen draws and partial names stay visible");
        check(!hideOverlayMesh(powderSnowBit,false,"on_screen_effect","textures/ui/frozen_effect")
              && !hideOverlayMesh(nauseaBit,true,"on_screen_effect","textures/ui/frozen_effect")
              && !hideOverlayMesh(waterBit | lavaBit,true,"on_screen_effect","textures/ui/frozen_effect")
              && hideOverlayMesh(powderSnowBit,true,"on_screen_effect","textures/ui/frozen_effect"),
              "an overlay hides only for its own switch on the local gameplay screen");
        CameraMedium water{true, true, false, false}, lava{false, true, true, false}, snow{false, false, false, true};
        check(visibleMedium(water, waterBit) == CameraMedium{} && visibleMedium(water, lavaBit | powderSnowBit) == water,
              "hiding water fog clears water and liquid; other switches leave water fog");
        check(visibleMedium(lava, lavaBit) == CameraMedium{} && visibleMedium(lava, waterBit) == lava,
              "lava fog, including fire resistance, follows only the lava switch");
        check(visibleMedium(snow, powderSnowBit) == CameraMedium{} && visibleMedium(snow, waterBit | lavaBit) == snow,
              "powder snow fog follows only its own switch");
        check(visibleMedium(CameraMedium{true, true, true, false}, waterBit) == CameraMedium{false, true, true, false},
              "a liquid that stays selected keeps the liquid flag");
        check(visibleMedium(CameraMedium{}, mediumBits) == CameraMedium{}, "outside any medium nothing changes");
        check(decodeSettings("{}").visuals.hideDistanceFog && input::defaultChord(input::Action::HideDistanceFog).empty(),
              "distance fog is selected by default like the other effects, with an unbound key");
        check(effectMask(true, EffectSelection{.distanceFog = true}) == distanceFogBit
              && (effectMask(true, all) & distanceFogBit) == 0,
              "distance fog has its own bit, apart from the medium fogs");
        check(hidesDistanceFog(distanceFogBit, CameraMedium{})
              && hidesDistanceFog(distanceFogBit | waterBit, visibleMedium(water, waterBit))
              && !hidesDistanceFog(distanceFogBit, water) && !hidesDistanceFog(distanceFogBit, snow)
              && !hidesDistanceFog(mediumBits, CameraMedium{}),
              "distance fog hides only where no medium fog is shown, and only for its own switch");
        check(!hidesDistanceFog(distanceFogBit, CameraMedium{}, true), "distance fog stays vanilla under Vibrant Visuals");
        check(farFog(FogRange{416, 512}, 512) == FogRange{512, 512 * farFogMargin}
              && farFog(FogRange{0, 24}, 512) == FogRange{512, 512 * farFogMargin},
              "air and rain fog start at the render distance and end just past it");
        check(farFog(FogRange{416, 600}, 512) == FogRange{600, 600 * farFogMargin},
              "vanilla fog ending beyond the render distance is the edge");
        check(!farFog(FogRange{512, 512}, 512) && !farFog(FogRange{0, 0}, 512)
              && !farFog(FogRange{std::numeric_limits<float>::quiet_NaN(), 512}, 512)
              && !farFog(FogRange{0, std::numeric_limits<float>::infinity()}, 512)
              && !farFog(FogRange{0, 512}, std::numeric_limits<float>::quiet_NaN()),
              "fog with nothing to hide and unreadable values stay vanilla");
    }
    {
        // Hide boss bars moved to Game HUD placement (L-334).
        auto fresh = decodeSettings("{}");
        check(fresh.information.showBossBars && !fresh.information.hidesBossBars() && !fresh.information.gameHud,
              "boss bars are shown by default");
        auto both = decodeSettings(R"({"visuals":{"hideEffects":true}})");
        check(both.information.hidesBossBars() && !both.information.placesChat() && !both.information.placesScoreboard()
              && !both.information.placesPaperDoll() && both.hud.bossBars.dy == 2,
              "a file from before that hid boss bars keeps them hidden and moves nothing else");
        auto dormant = decodeSettings(R"({"visuals":{"hideEffects":false,"hideBossBars":true}})");
        auto unpicked = decodeSettings(R"({"visuals":{"hideEffects":true,"hideBossBars":false}})");
        check(!dormant.information.hidesBossBars() && !dormant.information.gameHud
              && !unpicked.information.hidesBossBars() && !unpicked.information.gameHud,
              "a file from before that did not hide boss bars keeps them shown");
        auto grouped = decodeSettings(R"({"information":{"gameHud":true,"chatPosition":true,"bossBarPosition":false},"visuals":{"hideEffects":true}})");
        check(grouped.information.hidesBossBars() && grouped.information.placesChat(),
              "with the group already on, old hidden boss bars are hidden and the other parts stay");
        auto current = decodeSettings(R"({"information":{"showBossBars":true},"visuals":{"hideEffects":true,"hideBossBars":true}})");
        check(!current.information.hidesBossBars(), "a current file's show value wins over the old key");
        Settings value;
        value.information.gameHud = true;
        settings::find("information.bossBarPosition")->adjust(value, 1);
        check(value.information.hidesBossBars() && value.information.placesPaperDoll() && !value.visuals.hideEffects,
              "the boss bars' row hides them without changing another part");
        check(visuals::effectMask(false,true,true,true) == 0
              && visuals::effectMask(true,false,false,true) == visuals::bossBarsBit
              && visuals::effectMask(true,true,true,true) == 7,
              "boss visibility is independent of weather and particles under the common master");
        visuals::BossBarRoute boss;
        check(!boss.visit("boss_name") && !boss.visit("boss_health_grid") && !boss.visit("boss_hud_panel")
              && !boss.visit("boss_health_panel") && boss.visit("hud_screen"),
              "boss text and sprites require both observed panels below the HUD root");
        visuals::BossBarRoute inventory;
        check(!inventory.visit("boss_hud_panel") && !inventory.visit("boss_health_panel")
              && !inventory.visit("inventory_screen"), "similarly named menu controls are never boss HUD drawing");
        visuals::BossBarRoute unrelated;
        check(!unrelated.visit("boss_health_panel_extra") && !unrelated.visit("boss_hud_panel")
              && !unrelated.visit("hud_screen"), "partial or substring matches leave unrelated HUD controls visible");
    }
    {
        auto defaults = decodeSettings(R"({"visuals":{"hideOffhand":true}})");
        check(!defaults.visuals.hideEffects && defaults.visuals.hideWeather && defaults.visuals.hideParticles,
              "files without effect keys start with the master off and every effect selected");
        auto older = decodeSettings(R"({"visuals":{"hideWeather":false,"hideParticles":true}})");
        check(!older.visuals.hideEffects && !older.visuals.hideWeather && older.visuals.hideParticles,
              "saved effect selections load as saved");
        check(visuals::hiddenWeatherLayers(true,false) == std::array<bool,7>{true,true,false,false,false,false,false}
              && visuals::hiddenWeatherLayers(false,true) == std::array<bool,7>{false,false,true,true,true,true,true}
              && visuals::hiddenWeatherLayers(false,false) == std::array<bool,7>{}
              && visuals::hiddenWeatherLayers(true,true) == std::array<bool,7>{true,true,true,true,true,true,true},
              "rain and snow are independent of ambient particles in every visibility combination");
        check(input::toggleAction(defaults,input::Action::HideWeather) && !defaults.visuals.hideWeather
              && defaults.visuals.hideParticles && defaults.visuals.hideOffhand,
              "the weather key toggles only its own switch");
        check(input::toggleAction(defaults,input::Action::HideWeather) && defaults.visuals.hideWeather
              && defaults.visuals.hideParticles, "the weather key turns its switch back on");
        auto* master = settings::find("visuals.hideEffects");
        master->adjust(defaults,1);
        check(defaults.visuals.hideEffects && defaults.visuals.hideWeather && defaults.visuals.hideParticles,
              "one master switch turns every selected effect on");
        auto saved = decodeSettings(R"({"visuals":{"hideEffects":false,"hideWeather":true,"hideParticles":true}})");
        check(!saved.visuals.hideEffects && saved.visuals.hideWeather && saved.visuals.hideParticles,
              "the master and selections load independently");
        input::toggleAction(saved,input::Action::HideWeather);
        check(!saved.visuals.hideEffects && !saved.visuals.hideWeather && saved.visuals.hideParticles,
              "individual keys edit selections without enabling the master");
        master->adjust(defaults,1);
        check(!defaults.visuals.hideEffects && defaults.visuals.hideWeather && defaults.visuals.hideParticles,
              "master off keeps the same selection");
        for (bool enabled : {false,true}) for (bool weather : {false,true}) for (bool particles : {false,true}) {
            auto mask = visuals::effectMask(enabled,weather,particles);
            auto layers = visuals::hiddenWeatherLayers((mask & visuals::weatherBit) != 0,(mask & visuals::particlesBit) != 0);
            check(layers[0] == (enabled && weather) && layers[2] == (enabled && particles),
                  "the master gates both precipitation and ambient particle drawing");
            check(visuals::hideParticle(mask,true) == (enabled && (weather || particles))
                  && visuals::hideParticle(mask,false) == (enabled && particles),
                  "rain splash follows either hide switch while other water splashes follow only Particles");
        }
        check(visuals::rainEffectMatches("pack:rain","pack:rain")
              && visuals::rainEffectMatches(std::string(192,'a'),std::string(192,'a'))
              && !visuals::rainEffectMatches("pack:rain","pack:rain_extra")
              && !visuals::rainEffectMatches("pack:rain","other:rain")
              && !visuals::rainEffectMatches("","")
              && !visuals::rainEffectMatches(std::string(193,'a'),std::string(193,'a')),
              "only an exact bounded identifier learned from the rain mapping can hide an emitter");
    }
    {
        check(decodeSettings("{}").camera.freeCameraSpeed == 20, "older settings retain the original FreeCamera speed");
        check(!decodeSettings(R"({"camera":{"freeCameraWorldFixed":false}})").camera.freeCameraWorldFixed,
              "a saved Player reference is kept");
        Settings reference;
        auto* option = settings::find("camera.freeCameraWorldFixed");
        check(option && std::get<settings::ChoiceValue>(option->read(reference)).label == "cameraReference.world",
              "the FreeCamera reference row defaults to World");
        option->adjust(reference, -1);
        check(!reference.camera.freeCameraWorldFixed
              && std::get<settings::ChoiceValue>(option->read(reference)).label == "cameraReference.player",
              "the reference choice selects Player");
        option->adjust(reference, 1);
        check(reference.camera.freeCameraWorldFixed, "the reference choice can return to World");
        check(decodeSettings(R"({"camera":{"freeCameraSpeed":999}})").camera.freeCameraSpeed == 100
              && decodeSettings(R"({"camera":{"freeCameraSpeed":1}})").camera.freeCameraSpeed == 5
              && decodeSettings(R"({"camera":{"freeCameraSpeed":23}})").camera.freeCameraSpeed == 25,
              "flight speed loads within bounds and snaps to five-block steps");
        check(camera::normalizeFlightSpeed(std::numeric_limits<float>::infinity()) == 20
              && camera::adjustFlightSpeed(100,1) == 100 && camera::adjustFlightSpeed(5,-1) == 5,
              "invalid flight speed falls back and speed keys stop at the limits");
        check(input::defaultChord(input::Action::FreeCameraSpeedUp).empty()
              && input::defaultChord(input::Action::FreeCameraSpeedDown).empty()
              && !input::actionAllowed(input::Action::FreeCameraSpeedUp,true,false)
              && input::actionAllowed(input::Action::FreeCameraSpeedUp,true,false,true)
              && !input::actionAllowed(input::Action::FreeCameraSpeedDown,false,true,true),
              "speed keys are unbound and only apply in FreeCamera gameplay");
    }
    {
        auto defaults = decodeSettings(R"({"interaction":{"breaking":false}})");
        check(defaults.interaction.attackTicks == 10 && defaults.interaction.useTicks == 10
              && defaults.interaction.attackClicks == 1 && defaults.interaction.useClicks == 1,
              "older interaction settings keep the 0.5 s periodic cadence and one click per tick");
        auto seconds = decodeSettings(R"({"interaction":{"attackInterval":1.23,"useInterval":0.12}})");
        check(seconds.interaction.attackTicks == 25 && seconds.interaction.useTicks == 2,
              "intervals saved in seconds migrate to the nearest whole tick");
        auto modes = decodeSettings(R"({"interaction":{"attackMode":"fast","useMode":"sideways"}})");
        check(modes.interaction.attackMode == interaction::AutoMode::Fast && modes.interaction.useMode == interaction::AutoMode::Periodic,
              "auto modes load by name and unknown names fall back to periodic");
        check(!modes.interaction.attackHeldOnly
              && decodeSettings(R"({"interaction":{"useHeldOnly":true}})").interaction.useHeldOnly
              && decodeSettings(R"({"interaction":{"useTrigger":"held"}})").interaction.useHeldOnly,
              "fast click defaults to always; held-only loads, including the short-lived trigger name");
        check(!decodeSettings(R"({"interaction":{"autoAttack":true,"autoUse":true}})").interaction.autoAttack,
              "a hand-edited switch never starts auto attack on load");
        check(decodeSettings(R"({"overlays":{"skyLight":true}})").overlays.lightValue == overlay::LightValue::Sky
              && decodeSettings(R"({"overlays":{"skyLight":true,"lightValue":"both"}})").overlays.lightValue == overlay::LightValue::Both
              && decodeSettings("{}").overlays.lightValue == overlay::LightValue::Block
              && decodeSettings("{}").overlays.lightRange == 16
              && decodeSettings(R"({"overlays":{"lightRange":400}})").overlays.lightRange == 64,
              "the old sky-light switch migrates, the value choice wins, and the range stays in 4-64");
        check(decodeSettings("{}").overlays.lightFacing == overlay::LightFacing::View
              && decodeSettings(R"({"overlays":{"lightFacing":"east"}})").overlays.lightFacing == overlay::LightFacing::East,
              "numbers follow the view by default and a fixed direction loads by name");
        auto fresh = decodeSettings("{}");
        check(fresh.information.coordinates && fresh.information.facing && fresh.information.biome
              && fresh.information.fps && !fresh.information.dimension,
              "a fresh file shows coordinates, facing, biome and fps, matching DESIGN");
        check(!fresh.information.scaledCoordinates && !fresh.information.biomeId
              && !fresh.information.biomeIdOnly
              && !fresh.information.difficulty && !fresh.information.yaw && !fresh.information.pitch
              && !fresh.information.sprinting && !fresh.information.horizontalSpeed
              && !fresh.information.verticalSpeed && !fresh.information.realTime
              && !fresh.information.realTimeDate,
              "new wave-one Info HUD lines default off");
        check(!fresh.information.targetBlock
              && decodeSettings(R"({"information":{"targetBlock":true,"block":true}})").information.targetBlock
              && !decodeSettings(R"({"information":{"block":true}})").information.targetBlock,
              "the aimed-block line defaults off, loads when saved and is not the standing-block switch");
        check(!fresh.information.slimeChunk && !fresh.map.worldMapSlime
                  && !decodeSettings(R"({"information":{"chunk":true}})").information.slimeChunk,
              "the slime chunk line and map layer default off");
        check(fresh.information.debugHideHud && fresh.information.debugHideTarget && fresh.information.debugShadow
              && fresh.information.debugLabels == 0 && !fresh.information.debug,
              "a fresh file hides the Info HUD and Target while Debug is on, with shadows and game-standard names");
        auto armor = decodeSettings(R"({"information":{"targetArmor":7}})");
        check(fresh.information.targetArmor == 0 && armor.information.targetArmor == 2,
              "the armor meter defaults to icons and clamps to the known modes");
        auto both = decodeSettings(R"({"interaction":{"attackInterval":3,"attackTicks":7}})");
        check(both.interaction.attackTicks == 7, "a saved tick interval wins over an old seconds value");
        auto bounded = decodeSettings(R"({"interaction":{"attackTicks":0,"useTicks":99999,"attackClicks":0,"useClicks":50}})");
        check(bounded.interaction.attackTicks == 1 && bounded.interaction.useTicks == 1200
              && bounded.interaction.attackClicks == 1 && bounded.interaction.useClicks == 10,
              "stored tick intervals and click rates stay in range");
        bounded.interaction.attackTicks = std::numeric_limits<float>::quiet_NaN();
        bounded.interaction.useClicks = std::numeric_limits<float>::infinity();
        bounded.normalize();
        check(bounded.interaction.attackTicks == 10 && bounded.interaction.useClicks == 1,
              "non-finite values recover usable defaults");
    }
    {
        auto* mode = settings::find("interaction.restrictionShape");
        Settings value;
        mode->adjust(value,-1);
        check(value.interaction.restrictionShape == interaction::RestrictionMode::Wall, "choice wraps backward");
        mode->adjust(value,0);
        check(value.interaction.restrictionShape == interaction::RestrictionMode::Layer, "click advances choice and wraps forward");
        check(!mode->numeric && std::get<settings::ChoiceValue>(mode->read(value)).label == "mode.layer",
              "choice exposes localized label and never opens numeric input");
        for (auto label : interaction::restrictionLabels)
            for (auto locale : ui::translations::locales)
                check(!ui::translations::find(label, locale).empty(), "every restriction choice is translated");
        auto unknown = decodeSettings(R"({"interaction":{"restrictionShape":"unknown"},
            "camera":{"magnification":7}})");
        check(unknown.interaction.restrictionShape == interaction::RestrictionMode::Layer
                  && unknown.camera.magnification == 7,
              "an unknown stored restriction mode falls back without discarding other settings");
    }
    {
        // L-15: the shape and its height; a file from before has the breaking mode and band.
        auto decoded = decodeSettings(R"({"interaction":{"restrictionShape":"layer","restrictionHeight":-3,
            "restrictionFaces":false,"restrictionOpacity":40,"placementFace":true}})");
        check(decoded.interaction.restrictionShape == interaction::RestrictionMode::Layer && decoded.interaction.restrictionHeight == -3
                  && !decoded.interaction.restrictionFaces && decoded.interaction.restrictionFacesOpacity == 40
                  && decoded.interaction.placementFace,
              "the shape, its height, the faces' switch and opacity and the kept face load");
        auto file = std::filesystem::temp_directory_path()
            / ("lamium-placement-face-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
        writeSettings(file, decoded);
        auto loaded = readSettings(file);
        std::filesystem::remove(file);
        check(loaded.interaction.placementFace && loaded.interaction.restrictionHeight == -3, "the kept face and the height save");
        Settings const fresh;
        check(fresh.interaction.restrictionShape == interaction::RestrictionMode::Layer && fresh.interaction.restrictionHeight == 0
                  && !fresh.interaction.placement && !fresh.interaction.placementFace && fresh.interaction.restrictionFaces
                  && fresh.interaction.restrictionFacesOpacity == 50,
              "Layer, one row, faces at the usual opacity, placement restriction and the kept face off by default");
        decoded = decodeSettings(R"({"interaction":{"restrictionShape":"wall","placement":true}})");
        check(decoded.interaction.restrictionShape == interaction::RestrictionMode::Wall && decoded.interaction.placement,
              "Wall and the placement restriction switch load");
        decoded = decodeSettings(R"({"interaction":{"breakingMode":"plane"}})");
        check(decoded.interaction.restrictionShape == interaction::RestrictionMode::Layer && decoded.interaction.restrictionHeight == 0,
              "the old Plane, the default then, loads as Layer, the default now");
        decoded = decodeSettings(R"({"interaction":{"breakingMode":"heightBand","breakingBand":3}})");
        check(decoded.interaction.restrictionShape == interaction::RestrictionMode::Layer && decoded.interaction.restrictionHeight == 2,
              "Height band loads as Layer with its rows");
        decoded = decodeSettings(R"({"interaction":{"breakingMode":"heightBand"}})");
        check(decoded.interaction.restrictionShape == interaction::RestrictionMode::Layer && decoded.interaction.restrictionHeight == 1,
              "Height band without a saved band keeps the band's old default");
        decoded = decodeSettings(R"({"interaction":{"breakingMode":"layer","breakingBand":5}})");
        check(decoded.interaction.restrictionShape == interaction::RestrictionMode::Layer && decoded.interaction.restrictionHeight == 0,
              "the old Layer stays one row");
        decoded = decodeSettings(R"({"interaction":{"breakingMode":"column"}})");
        check(decoded.interaction.restrictionShape == interaction::RestrictionMode::Line, "Column loads as Line");
        decoded = decodeSettings(R"({"interaction":{"restrictionShape":"line","breakingMode":"heightBand","breakingBand":4}})");
        check(decoded.interaction.restrictionShape == interaction::RestrictionMode::Line && decoded.interaction.restrictionHeight == 0,
              "the old mode is read only without the new shape");
        decoded = decodeSettings(R"({"interaction":{"restrictionShape":"line","layerRows":2}})");
        check(decoded.interaction.restrictionHeight == 1, "a test build's rows load as the height");
        decoded = decodeSettings(R"({"interaction":{"restrictionShape":"wall","layerRows":4}})");
        check(decoded.interaction.restrictionHeight == 0, "a test build's Wall stays one block thick");
        decoded = decodeSettings(R"({"interaction":{"restrictionHeight":-2,"layerRows":4}})");
        check(decoded.interaction.restrictionHeight == -2, "a saved height wins over a test build's rows");
        decoded = decodeSettings(R"({"interaction":{"breakingMode":"heightBand","breakingBand":99}})");
        check(decoded.interaction.restrictionHeight == 15, "a migrated height is clamped");
        decoded = decodeSettings(R"({"interaction":{"restrictionHeight":-40,"restrictionOpacity":3}})");
        check(decoded.interaction.restrictionHeight == -15 && decoded.interaction.restrictionFacesOpacity == 10,
              "the height and opacity are clamped");
        auto opacity = [](char const* text) { return decodeSettings(text).interaction.restrictionFacesOpacity; };
        check(opacity(R"({"interaction":{"restrictionFacesOpacity":100}})") == 50, "the old default opacity loads as today's");
        check(opacity(R"({"interaction":{"restrictionFacesOpacity":30}})") == 30 && opacity(R"({"interaction":{"restrictionFacesOpacity":95}})") == 95,
              "a chosen old opacity keeps its number");
        check(opacity(R"({"interaction":{"restrictionOpacity":100,"restrictionFacesOpacity":100}})") == 100
                  && opacity(R"({"interaction":{}})") == 50, "a new opacity of 100 stays");
        auto const path = std::filesystem::temp_directory_path()
            / ("lamium-region-opacity-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
        { std::ofstream old(path, std::ios::trunc); old << R"({"interaction":{"restrictionFacesOpacity":100}})"; }
        auto once = readSettings(path);
        once.interaction.restrictionFacesOpacity = 100;
        writeSettings(path, once);
        auto const again = readSettings(path);
        std::stringstream saved;
        { std::ifstream in(path); saved << in.rdbuf(); }
        std::filesystem::remove(path);
        check(again.interaction.restrictionFacesOpacity == 100 && saved.str().find("restrictionFacesOpacity") == std::string::npos,
              "100 chosen after that survives a save, which drops the old key");
    }
    {
        Settings value;
        auto* biome = settings::find("information.biomeDisplay");
        check(biome && std::get<settings::ChoiceValue>(biome->read(value)).label == "biomeDisplay.name",
              "biome display defaults to the localized name");
        biome->adjust(value, 1);
        check(value.information.biomeId && !value.information.biomeIdOnly
              && std::get<settings::ChoiceValue>(biome->read(value)).label == "biomeDisplay.nameAndId",
              "biome display can append the registry id");
        biome->adjust(value, 1);
        check(value.information.biomeId && value.information.biomeIdOnly
              && std::get<settings::ChoiceValue>(biome->read(value)).label == "biomeDisplay.id",
              "biome display can show only the registry id");
        auto* clock = settings::find("information.realTimeDisplay");
        clock->adjust(value, 1);
        check(value.information.realTimeDate && std::get<bool>(clock->read(value)),
              "real-time display can include the date");
        // L-473: None / Per line is on or off, a switch over the saved 0 and 1.
        auto* lines = settings::find("information.debugBackground");
        check(value.information.debugBackground == 1 && std::get<bool>(lines->read(value)), "Debug view's line background starts on, saved as 1");
        lines->adjust(value, 1);
        check(value.information.debugBackground == 0 && !std::get<bool>(lines->read(value)), "its switch off saves 0");
        lines->adjust(value, 1);
        check(value.information.debugBackground == 1
              && decodeSettings(R"({"information":{"debugBackground":0}})").information.debugBackground == 0, "on saves 1 again, and a saved 0 loads");
    }
    auto old = decodeSettings(R"({"version":1,"camera":{"zoom":true,"magnification":3.5,"wheelStep":0.5}})");
    check(old.inventory.repeatTrades, "repeated trading defaults on in existing settings");
    auto disabledTrading = decodeSettings(R"({"version":1,"inventory":{"repeatTrades":false}})");
    check(!disabledTrading.inventory.repeatTrades, "repeated trading loads an explicit disabled setting");
    check(old.camera.magnification == 3.5f && !old.lighting.nightVision,
          "adding lighting must preserve existing camera settings");
    check(old.inventory.sorting && old.inventory.sortContainers && !old.inventory.transfer
          && old.inventory.transferWheelOne && old.inventory.transferWheelStack
          && old.inventory.transferDragStack && old.inventory.transferDragOne,
          "missing inventory transfer settings: the feature off, every gesture on once enabled");
    check(old.inventory.restockOffhand && !old.inventory.toolSwitchInventory
          && old.interaction.toolGuard && old.interaction.toolGuardStrict && !old.interaction.elytraSwap
          && old.interaction.elytraFireworkJump && old.interaction.elytraRiptide && old.interaction.elytraReturnSeconds == 3,
          "offhand restock and tool protection default on; inventory tool fetch and auto elytra off");
    check(!old.map.minimap && old.map.zoom == map::defaultZoomIndex && !old.map.rotate && !old.map.round && old.map.debugHide
          && old.hud.minimap.anchor == ui::Anchor::TopRight, "the minimap starts off, at 128 blocks, top right");
    check(old.map.mapMarks && old.map.marksShownOn == 0 && old.map.radarShownOn == 0 && old.map.slimeShownOn == 1,
          "map marks on, marks and radar on both maps, slime chunks on the world map only (L-297)");
    check(old.camera.freeCameraUndergroundHold == 2
              && decodeSettings(R"({"camera":{"freeCameraUndergroundHold":6}})").camera.freeCameraUndergroundHold == 6
              && decodeSettings(R"({"camera":{"freeCameraUndergroundHold":9}})").camera.freeCameraUndergroundHold == 6
              && decodeSettings(R"({"camera":{"freeCameraUndergroundHold":0}})").camera.freeCameraUndergroundHold == 0
              && decodeSettings(R"({"camera":{"freeCameraUndergroundHold":-1}})").camera.freeCameraUndergroundHold == -1
              && decodeSettings(R"({"camera":{"freeCameraUndergroundHold":-7}})").camera.freeCameraUndergroundHold == -1,
          "the underground hold defaults to 3 s, keeps a saved choice (0 is still 0 s, -1 no underground view) and clamps unknown ones");
    {
        // L-473: the two lists of amounts are sliders; the saved values keep their meaning.
        auto translate = [](std::string_view key) { return std::string(ui::translations::find(key, "en_US")); };
        auto text = [&](settings::Option const& option, Settings const& value) { return ui::optionValueText(option, option.read(value), translate); };
        auto* hold = settings::find("camera.freeCameraUndergroundHold");
        Settings value;
        check(hold->numeric && hold->numeric->names && text(*hold, value) == "3 s", "the underground hold is a slider of named steps, 3 s by default");
        for (int i = 0; i < 9; ++i) hold->adjust(value, -1);
        check(value.camera.freeCameraUndergroundHold == -1 && text(*hold, value) == "No underground view", "its left end is no underground view");
        hold->adjust(value, 1);
        check(value.camera.freeCameraUndergroundHold == 0 && text(*hold, value) == "0 s", "the next step is 0 s");
        for (int i = 0; i < 9; ++i) hold->adjust(value, 1);
        check(value.camera.freeCameraUndergroundHold == 6 && text(*hold, value) == "Always", "its right end is Always");
        hold->numeric->write(value, -1);
        check(value.camera.freeCameraUndergroundHold == -1, "the slider writes the left end");
        auto* width = settings::find("map.zoom");
        Settings map;
        check(width->numeric && !width->numeric->names && text(*width, map) == "96 blocks", "the minimap's width is a slider in blocks, 96 by default");
        width->adjust(map, 1);
        check(map::blocksAcross(map.map.zoom) == 128, "+ shows more blocks");
        width->numeric->write(map, 100);
        check(map::blocksAcross(map.map.zoom) == 96, "a typed width goes to the nearest step");
        for (int i = 0; i < 20; ++i) width->adjust(map, -1);
        check(map::blocksAcross(map.map.zoom) == 16 && text(*width, map) == "16 blocks", "its left end is 16 blocks");
        for (int i = 0; i < 20; ++i) width->adjust(map, 1);
        check(map::blocksAcross(map.map.zoom) == 512 && settings::stepCount(width->numeric->steps()) == 11, "its right end is 512 blocks, 11 positions");
    }
    check(old.camera.freeCameraHide == 1 && decodeSettings(R"({"camera":{"freeCameraHide":3}})").camera.freeCameraHide == 3
              && decodeSettings(R"({"camera":{"freeCameraHide":8}})").camera.freeCameraHide == 3,
          "FreeCamera hides the hand by default; the setting loads and is clamped (L-191)");
    check(old.schematic.ghostTint == 70 && old.schematic.ghostLineWidth == 2 && old.schematic.ghostSize == 80
              && old.schematic.ghostOpacity == 80,
          "ghosts default to a 70% tint, 1/64-block outlines, 80% size and 80% opacity (L-186, L-424)");
    {
        auto look = decodeSettings(R"({"schematic":{"ghostTintPercent":65,"ghostLineWidth":4,"ghostSizePercent":60,"ghostOpacityPercent":50}})").schematic;
        auto wild = decodeSettings(R"({"schematic":{"ghostTintPercent":190,"ghostLineWidth":-3,"ghostSizePercent":7,"ghostOpacityPercent":0}})").schematic;
        check(look.ghostTint == 65 && look.ghostLineWidth == 4 && look.ghostSize == 60 && look.ghostOpacity == 50
                  && wild.ghostTint == 100 && wild.ghostLineWidth == 0 && wild.ghostSize == 50 && wild.ghostOpacity == 10,
              "the ghost tint, outline width, size and opacity load and are clamped");
        auto marks = decodeSettings(R"({"map":{"radarMarkSizePercent":150,"radarKindOutline":true}})").map;
        check(marks.radarMarkSize == 150 && marks.radarKindOutline && decodeSettings("{}").map.radarMarkSize == 100
                  && !decodeSettings("{}").map.radarKindOutline
                  && decodeSettings(R"({"map":{"radarMarkSizePercent":900}})").map.radarMarkSize == 200
                  && decodeSettings(R"({"map":{"radarMarkSizePercent":1}})").map.radarMarkSize == 50,
              "the radar's mark size and outline load, default and stay in range");
        check(decodeSettings(R"({"schematic":{"ghostSizePercent":73}})").schematic.ghostSize == 73
                  && decodeSettings(R"({"schematic":{"ghostSizePercent":250}})").schematic.ghostSize == 100,
              "a typed ghost size between the slider's steps is kept");
        auto width = [](char const* json) { return decodeSettings(json).schematic.ghostLineWidth; };
        check(width(R"({"schematic":{"ghostLines":0}})") == 1 && width(R"({"schematic":{"ghostLines":1}})") == 2
                  && width(R"({"schematic":{"ghostLines":2}})") == 3 && width(R"({"schematic":{"ghostLines":3}})") == 0
                  && width(R"({"schematic":{"ghostLines":9}})") == 0
                  && width(R"({"schematic":{"ghostLines":0,"ghostLineWidth":5}})") == 5,
              "the earlier thin, normal, thick and none outlines keep their look as widths 1, 2, 3 and 0 (L-424)");
        check(old.schematic.mistakeMarks && !decodeSettings(R"({"schematic":{"mistakeMarks":false}})").schematic.mistakeMarks,
              "mistake marks show by default and can be turned off (L-252)");
        auto relaxed = decodeSettings(R"({"schematic":{"ignoreSignal":true,"litAsState":true,"ignoreGrowth":true}})").schematic;
        check(!old.schematic.ignoreSignal && !old.schematic.litAsState && !old.schematic.ignoreGrowth
                  && relaxed.ignoreSignal && relaxed.litAsState && relaxed.ignoreGrowth,
              "the check is strict by default and the relaxations load (L-262)");
        check(!old.schematic.ignoreSignText && !old.schematic.ignoreBlockEntities
                  && decodeSettings(R"({"schematic":{"ignoreSignText":true}})").schematic.ignoreSignText
                  && decodeSettings(R"({"schematic":{"ignoreBlockEntities":true}})").schematic.ignoreBlockEntities,
              "block data and sign text are compared by default and both switches load (L-303)");
        check(decodeSettings(R"({"schematic":{"ghostTint":0}})").schematic.ghostTint == 100
              && decodeSettings(R"({"schematic":{"ghostTint":1}})").schematic.ghostTint == 40
              && decodeSettings(R"({"schematic":{"ghostTint":2}})").schematic.ghostTint == 0
              && decodeSettings(R"({"schematic":{"ghostTint":2,"ghostTintPercent":55}})").schematic.ghostTint == 55,
              "the earlier strong, weak and none choices become 100%, 40% and 0%");
    }
    check(decodeSettings(R"({"map":{"waypointsMinimap":false}})").map.marksShownOn == 1
              && decodeSettings(R"({"map":{"minimapLayers":false,"waypointsMinimap":true}})").map.marksShownOn == 1
              && decodeSettings(R"({"map":{"minimapLayers":true}})").map.marksShownOn == 0
              && decodeSettings(R"({"map":{"minimapLayers":false,"marksShownOn":2}})").map.marksShownOn == 2,
          "marks hidden from the minimap before L-297 show on the world map only; the new key wins");
    check(decodeSettings(R"({"map":{"radarShownOn":7}})").map.radarShownOn == 0, "an unknown map choice falls back to both maps");
    // L-471: "Show in the world" is a switch; the three values saved before it arrive as on or off.
    check(Settings{}.map.waypointsWorld && decodeSettings(R"({"map":{"waypointsWorld":0}})").map.waypointsWorld
              && !decodeSettings(R"({"map":{"waypointsWorld":1}})").map.waypointsWorld
              && !decodeSettings(R"({"map":{"waypointsWorld":2}})").map.waypointsWorld
              && !decodeSettings(R"({"map":{"waypointsWorld":false}})").map.waypointsWorld
              && decodeSettings(R"({"map":{"waypointsWorld":true}})").map.waypointsWorld
              && decodeSettings(R"({"map":{"waypointsWorld":"always"}})").map.waypointsWorld,
          "Always is on, the other two values are off, a switch stays as saved and nonsense keeps the default");
    check(!old.map.worldMapNames && decodeSettings(R"({"map":{"worldMapNames":true}})").map.worldMapNames,
          "world map names show on hover until Always is saved on");
    check(old.map.sharedMap && !decodeSettings(R"({"map":{"sharedMap":false}})").map.sharedMap, "what others shared shows until it is hidden (L-508)");
    check(old.map.worldMapWaypoints && old.map.worldMapSchematics && old.map.worldMapShapes
              && !decodeSettings(R"({"map":{"worldMapShapes":false}})").map.worldMapShapes
              && decodeSettings(R"({"map":{"worldMapShapes":false}})").map.worldMapSchematics,
          "the world map's layer switches start on and load one by one (L-146)");
    check(old.map.worldMapList == 0 && decodeSettings(R"({"map":{"worldMapList":2}})").map.worldMapList == 2
              && decodeSettings(R"({"map":{"worldMapList":3}})").map.worldMapList == 3
              && decodeSettings(R"({"map":{"worldMapList":9}})").map.worldMapList == 3,
          "the side panel's list starts on waypoints, keeps All (L-489) and loads clamped (L-204)");
    check(!old.camera.zoomWideAngle && decodeSettings(R"({"camera":{"zoomWideAngle":true}})").camera.zoomWideAngle,
          "Wide-angle view stays off until saved on (L-140)");
    check(Settings{}.camera.zoomResetOnRelease
              && decodeSettings(R"({"camera":{"zoomWideAngle":false}})").camera.zoomResetOnRelease
              && !decodeSettings(R"({"camera":{"zoomResetOnRelease":false}})").camera.zoomResetOnRelease
              && decodeSettings(R"({"camera":{"zoomResetOnRelease":true}})").camera.zoomResetOnRelease,
          "Reset on release is on for a fresh or keyless file and a saved value is kept (L-325)");
    {
        // The 2026-11-15 follow-ups save and load (L-349, L-317, L-325).
        Settings saved;
        saved.information.durabilityMainHand = false;
        saved.camera.zoomResetOnRelease = false;
        saved.information.chatPosition = true;
        saved.bindings[static_cast<size_t>(input::Action::MinimapNetherView)] = input::Chord{{input::Device::Key, 0x4E}};
        auto file = std::filesystem::temp_directory_path()
            / ("lamium-followups-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
        writeSettings(file, saved);
        auto loaded = readSettings(file);
        std::filesystem::remove(file);
        auto const& chord = loaded.bindings[static_cast<size_t>(input::Action::MinimapNetherView)];
        check(!loaded.information.durabilityMainHand && !loaded.camera.zoomResetOnRelease && loaded.information.chatPosition
              && chord && chord->size() == 1 && chord->front().code == 0x4E,
              "Main hand off, Reset on release off, a Placed chat and the Nether view key survive a save");
    }
    check(!old.visuals.skipServerPacks && decodeSettings(R"({"visuals":{"skipServerPacks":true}})").visuals.skipServerPacks,
          "server resource packs apply until skipping is saved on (L-167)");
    {
        // L-348: two switches under Game HUD placement, part of its switch.
        auto hidden = decodeSettings(R"({"information":{"gameHud":true,"hideGamePosition":true,"hideGameDays":true}})");
        check(!old.information.hideGamePosition && !old.information.hideGameDays
              && hidden.information.hidesGamePosition() && hidden.information.hidesGameDays(),
              "the game's position and days lines show until hiding is saved on");
        auto groupOff = decodeSettings(R"({"information":{"gameHud":false,"hideGamePosition":true,"hideGameDays":true}})");
        check(!groupOff.information.hidesGamePosition() && !groupOff.information.hidesGameDays(),
              "with Game HUD placement off the game's lines are its own again");
        using information::debugVanilla::vanillaLine;
        using information::debugVanilla::VanillaLine;
        check(vanillaLine("player_position") == VanillaLine::Position && vanillaLine("player_position_text") == VanillaLine::Position
              && vanillaLine("number_of_days_played") == VanillaLine::Days
              && vanillaLine("number_of_days_played_text") == VanillaLine::Days && vanillaLine("hud_player") == VanillaLine::None,
              "the vanilla HUD's position and days played controls are told apart by name");
    }
    {
        // L-137: what players see of the gates on an unverified game.
        using lamium::paused::Level;
        for (auto feature : lamium::paused::gatedFeatures)
            check(lamium::paused::onUnverified(feature) != Level::No, "every gated feature is marked paused");
        check(lamium::paused::onUnverified("nightVision") == Level::Fully && lamium::paused::onUnverified("freecamera") == Level::Partly
              && lamium::paused::onUnverified("zoom") == Level::No, "fully, partly or not paused");
        lamium::Settings s;
        s.inventory.repeatTrades = false;
        s.inventory.transfer = false;
        s.ui.bookPaste = false;
        s.inspection.itemTooltip = s.inspection.englishSearch = false;
        s.lighting.nightVision = true;
        s.visuals.hideEffects = true;
        s.visuals.hideWater = s.visuals.hideLava = s.visuals.hidePowderSnow = s.visuals.hideDistanceFog = false;
        s.visuals.hidePortal = false;
        s.visuals.hideWeather = s.visuals.hideNausea = false;
        auto used = lamium::paused::inUse(s);
        check(used.size() == 1 && used[0] == "nightVision", "the join toast names switched-on gated features, not particles alone");
        s.visuals.hideWeather = true;
        check(lamium::paused::inUse(s).size() == 2, "a gated hide effect counts");
        s.inventory.repeatTrades = true;
        check(lamium::paused::inUse(s).size() == 3
              && lamium::paused::onUnverified("repeatTrades") == Level::Fully,
              "repeated trades are named and fully paused on unverified games");
        s.inventory.transfer = true;
        check(lamium::paused::inUse(s).size() == 4
              && lamium::paused::onUnverified("transfer") == Level::Partly,
              "transfer native routes are partly paused while the old storage gestures remain usable");
    }
    {
        auto loaded = decodeSettings(R"({"map":{"zoom":9,"rotate":true},"hud":{"minimap":{"dx":-30}}})");
        loaded.normalize();
        check(map::blocksAcross(loaded.map.zoom) == 512 && loaded.map.rotate && loaded.hud.minimap.dx == -30,
              "map settings load; an old out-of-range zoom index is clamped");
        check(map::blocksAcross(decodeSettings(R"({"map":{"zoom":1}})").map.zoom) == 64
              && map::blocksAcross(decodeSettings(R"({"map":{"range":96,"zoom":4}})").map.zoom) == 96,
              "an old zoom index keeps its width; the saved range wins");
    }
    auto equipment = decodeSettings(R"({"inventory":{"restockOffhand":false,"toolSwitchInventory":true},"interaction":{"toolGuard":false,"elytraSwap":true}})");
    check(!equipment.inventory.restockOffhand && equipment.inventory.toolSwitchInventory
          && !equipment.interaction.toolGuard && equipment.interaction.elytraSwap,
          "equipment follow-up switches load from disk");
    check(decodeSettings(R"({"inventory":{"toolSwitchDrop":1}})").inventory.toolSwitchDrop == 1
              && decodeSettings(R"({"inventory":{"toolSwitchSilkDrop":true}})").inventory.toolSwitchDrop == 2
              && decodeSettings(R"({"inventory":{"toolSwitchDrop":7}})").inventory.toolSwitchDrop == 0
              && decodeSettings(R"({})").inventory.toolSwitchDrop == 0,
          "the drop priority loads, the old Silk Touch switch maps to it, and bad values reset to speed");
    check(!old.inventory.handRestock && old.inventory.restockFromHotbar,
          "restock defaults off and hotbar sources on in older files");
    auto restock = decodeSettings(R"({"inventory":{"handRestock":true,"restockFromHotbar":false}})");
    check(restock.inventory.handRestock && !restock.inventory.restockFromHotbar,
          "restock switch and hotbar source preference load independently");
    auto olderRestock = decodeSettings(R"({"inventory":{"handRestock":true}})").inventory;
    check(olderRestock.restockShulkerBoxes && olderRestock.restockBuckets,
          "a file written before the shulker and bucket switches defaults both on");
    auto olderTransfer = decodeSettings(R"({"inventory":{"transfer":false}})");
    check(!olderTransfer.inventory.transfer && olderTransfer.inventory.transferWheelOne
          && olderTransfer.inventory.transferWheelStack && olderTransfer.inventory.transferDragStack
          && olderTransfer.inventory.transferDragOne,
          "a saved master switch survives while absent gesture switches default on");
    check(!old.inventory.fakeOffhand && old.inventory.fakeOffhandSlot == 9
          && input::defaultChord(input::Action::FakeOffhandUse) == input::Chord{{input::Device::Mouse, 2}},
          "Fake Offhand defaults off, with right-click activation and slot nine");
    check(decodeSettings(R"({"inventory":{"fakeOffhand":true,"fakeOffhandSlot":3}})").inventory.fakeOffhandSlot == 3
          && decodeSettings(R"({"inventory":{"fakeOffhandSlot":3.0}})").inventory.fakeOffhandSlot == 3
          && decodeSettings(R"({"inventory":{"fakeOffhandSlot":99}})").inventory.fakeOffhandSlot == 9,
          "Fake Offhand loads a selected slot and bounds invalid values");
    using inventory::fakeOffhand::placementSlot;
    check(placementSlot(true,true,0,8,true,true,false,false) == 8
          && placementSlot(true,true,0,8,true,true,true,true) == 8,
          "Fake Offhand selects blocks against ordinary or sneaked interactive targets");
    check(!placementSlot(true,true,0,8,true,true,true,false)
          && !placementSlot(true,true,0,8,false,true,false,false)
          && !placementSlot(true,true,0,8,true,false,false,false)
          && !placementSlot(false,true,0,8,true,true,false,false),
          "Fake Offhand preserves ordinary interaction and non-placement uses");
    check(!old.camera.freelookToggle, "Freelook activation defaults to holding the key");
    check(!old.camera.zoomToggle, "Zoom activation defaults to holding the key");
    check(old.camera.freelookStartPerspective == 1 && old.camera.freeCameraToggle,
          "Freelook starts in rear third person and FreeCamera defaults to Toggle");
    {
        Settings toggled; toggled.camera.freelookToggle = true;
        check(decodeSettings(R"({"camera":{"freelookToggle":true}})").camera.freelookToggle, "Freelook activation is read from storage");
        auto activation = settings::find("camera.freelookActivation");
        check(activation && std::get<settings::ChoiceValue>(activation->read(toggled)).label == "activation.toggle",
              "activation choice reads the stored mode");
        activation->adjust(toggled, 1);
        check(!toggled.camera.freelookToggle, "activation choice cycles back to hold");
    }
    {
        Settings camera;
        auto view = settings::find("camera.freelookStartPerspective");
        check(view && std::get<settings::ChoiceValue>(view->read(camera)).label == "perspective.rear",
              "Freelook starting-view row shows the default");
        view->adjust(camera, 1);
        check(camera.camera.freelookStartPerspective == 2, "Freelook starting view can select front third person");
        view->adjust(camera, 1);
        check(camera.camera.freelookStartPerspective == 0, "Freelook starting view wraps to first person");
        auto activation = settings::find("camera.freecameraActivation");
        activation->adjust(camera, 1);
        check(!camera.camera.freeCameraToggle, "FreeCamera activation can select Hold");
        check(decodeSettings(R"({"camera":{"freelookStartPerspective":2,"freeCameraToggle":false}})").camera.freelookStartPerspective == 2,
              "stored Freelook starting view is read");
        check(!decodeSettings(R"({"camera":{"freeCameraToggle":false}})").camera.freeCameraToggle,
              "stored FreeCamera activation is read");
        check(decodeSettings(R"({"camera":{"freelookStartPerspective":99}})").camera.freelookStartPerspective == 2,
              "invalid Freelook starting view is bounded");
    }
    check(input::actions[static_cast<size_t>(input::Action::Freelook)].behavior == input::Behavior::Hold
          && input::actions[static_cast<size_t>(input::Action::Freelook)].defaultKey == 0,
          "Freelook is an independent unassigned hold action");
    check(input::actions[static_cast<size_t>(input::Action::FreeCamera)].behavior == input::Behavior::Toggle
          && input::actions[static_cast<size_t>(input::Action::FreeCamera)].defaultKey == 0,
          "FreeCamera is an independent unassigned toggle action");
    for (auto action : {input::Action::OpenHotkeys, input::Action::OpenHudLayout})
        check(input::actions[static_cast<size_t>(action)].behavior == input::Behavior::Press
              && input::actions[static_cast<size_t>(action)].feature == "settings",
              "openers of screens no feature owns group with the settings keys");
    check(input::actions[static_cast<size_t>(input::Action::OpenShapes)].feature == "shapes"
          && input::actions[static_cast<size_t>(input::Action::OpenWaypoints)].feature == "waypoints"
          && input::actions[static_cast<size_t>(input::Action::OpenWorldMap)].feature == "worldMap",
          "a screen opener sits with the feature that owns the screen");
    check(input::actions[static_cast<size_t>(input::Action::OpenHotkeys)].defaultKey == 0
          && input::defaultChord(input::Action::OpenHotkeys).empty(),
          "OpenHotkeys is unbound by default");
    check(decodeSettings(R"({"interface":{"gameplayHints":false}})").ui.automationStatus,
          "removed gameplay hints key loads without error");
    check(!old.inspection.itemDetailsTags && !old.inspection.itemDetailsNbt, "item tags and NBT stay out of tooltips until asked for (L-319)");
    {
        auto off = decodeSettings(R"({"inspection":{"itemDetails":false}})").inspection;
        auto split = decodeSettings(R"({"inspection":{"itemDetails":false,"itemDetailsStew":true,"itemDetailsId":true}})").inspection;
        check(old.inspection.itemTooltip && off.itemTooltip,
              "the tooltip lines' main switch is on for an older file, whatever its Item details was (L-319)");
        check(old.inspection.itemDetailsStew && old.inspection.itemDetailsId && !off.itemDetailsStew && !off.itemDetailsId
              && split.itemDetailsStew && split.itemDetailsId && !split.itemDetails,
              "a file from before the stew's effect and the ID had switches keeps what Item details showed (L-319)");
    }
    check(old.inspection.shulkerPreviews && old.inspection.bundlePreviews && old.inspection.emptyPreviews,
          "older files retain the existing preview behavior including empty containers");
    check(decodeSettings(R"({"inspection":{"emptyShulkerPreviews":true,"emptyBundlePreviews":true}})").inspection.emptyPreviews
              && !decodeSettings(R"({"inspection":{"emptyShulkerPreviews":false}})").inspection.emptyPreviews
              && !decodeSettings(R"({"inspection":{"emptyBundlePreviews":false,"emptyShulkerPreviews":true}})").inspection.emptyPreviews
              && decodeSettings(R"({"inspection":{"emptyBundlePreviews":false,"emptyPreviews":true}})").inspection.emptyPreviews
              && decodeSettings(R"({"inspection":{"hideShulkerContents":false}})").inspection.emptyPreviews,
          "the two old Show empty switches load into the one, hidden if either hid them; the one's own key wins (L-448)");
    auto partial = decodeSettings(R"({"camera":{"magnification":6}})");
    check(!old.visuals.hideOffhand, "existing settings keep the offhand visible");
    check(partial.camera.magnification == 6 && !partial.camera.zoomToggle, "missing fields use defaults");
    for (auto invalid : {R"({"version":999})", R"({"version":4294967297})", R"({"version":1.5})",
                         R"({"version":true})", "[]", "{"}) {
        bool rejected = false;
        try { (void)decodeSettings(invalid); } catch (...) { rejected = true; }
        check(rejected, "invalid or future settings must be rejected");
    }
    {
        auto mixed = decodeSettings(R"({"camera":true,"map":{"minimap":true,"size":"large","rotate":false},
            "inventory":{"sorting":false,"restockThreshold":[]},"orderedBindings":true,
            "bindings":{"sort":[{"device":"key","code":75}]},"hud":{"info":{"dx":123,"scale":"huge","shadow":false}}})");
        Settings defaults;
        check(mixed.camera.magnification == defaults.camera.magnification && mixed.map.minimap && !mixed.map.rotate
              && mixed.hud.minimap.scale == defaults.hud.minimap.scale && !mixed.inventory.sorting
              && mixed.inventory.restockThreshold == defaults.inventory.restockThreshold,
              "wrong section and field types keep defaults without discarding valid settings");
        check(mixed.bindings[static_cast<size_t>(input::Action::Sort)] == input::Chord{{input::Device::Key, 75}}
              && mixed.hud.info.dx == 123 && !mixed.hud.info.shadow && mixed.hud.info.scale == defaults.hud.info.scale,
              "bindings and valid HUD fields survive unrelated type errors");
        for (auto const* section : {"interaction", "information", "visuals", "overlays", "bindings", "camera", "map",
                                   "schematic", "lighting", "inspection", "inventory", "interface", "hud"}) {
            auto skipped = decodeSettings(std::string("{\"") + section + "\":[],\"extension\":{\"keep\":true}}");
            check(skipped.camera.magnification == defaults.camera.magnification,
                  "every non-object settings section is skipped");
        }
        auto fields = decodeSettings(R"({"camera":{"magnification":"6","zoomToggle":1,"freeCameraSpeed":null},
            "map":{"worldMapList":4294967297,"waypointsWorld":18446744073709551615},
            "interaction":{"restrictionHeight":"3"},"hud":{"info":{"dx":1e300}}})");
        check(fields.camera.magnification == defaults.camera.magnification && !fields.camera.zoomToggle
              && fields.camera.freeCameraSpeed == defaults.camera.freeCameraSpeed
              && fields.map.worldMapList == defaults.map.worldMapList && fields.map.waypointsWorld == defaults.map.waypointsWorld
              && fields.interaction.restrictionHeight == defaults.interaction.restrictionHeight && fields.hud.info.dx == defaults.hud.info.dx,
              "wrong scalar types and overflowing numbers never narrow into settings");
        auto unknownMode = decodeSettings(R"({"interaction":{"breakingMode":"mystery","placementMode":"plane"},
            "camera":{"magnification":7}})");
        check(unknownMode.interaction.restrictionShape == interaction::RestrictionMode::Layer
              && unknownMode.camera.magnification == 7,
              "an unknown restriction mode falls back without discarding other settings");
    }
    auto path = std::filesystem::temp_directory_path() /
        ("lamium-settings-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
            auto broken = path; broken += ".broken";
            std::filesystem::remove(broken, ignored);
        }
    } cleanup{path};
    {
        auto broken = path; broken += ".broken";
        { std::ofstream file(broken); file << "older backup"; }
        { std::ofstream file(path); file << "{invalid settings"; }
        bool recovered = false;
        auto restored = readSettings(path, &recovered);
        std::ifstream backup(broken);
        std::string bytes{std::istreambuf_iterator<char>(backup), {}};
        check(recovered && bytes == "{invalid settings" && restored.camera.magnification == Settings{}.camera.magnification
              && readSettings(path).bindings == Settings{}.bindings,
              "invalid JSON replaces the old broken backup before saving defaults");
    }
    writeSettings(path, disabledTrading);
    check(!readSettings(path).inventory.repeatTrades, "disabled repeated trading survives saving");
    {
        // L-337: "Map size" merges into the minimap's HUD scale once.
        using Map = Settings::Map;
        check(Map::scaleFromLegacySize(100, 20) == 100, "the default map size keeps the scale");
        check(Map::scaleFromLegacySize(100, 30) == 150 && Map::scaleFromLegacySize(150, 10) == 75,
              "the new scale is the old one times size / 20");
        check(Map::scaleFromLegacySize(110, 23) == 125, "the result rounds to the 5 % step");
        check(Map::scaleFromLegacySize(100, 80) == 250 && Map::scaleFromLegacySize(100, 4) == 50,
              "a size outside the old 10-50 % reads as its nearest end");
        check(Map::scaleFromLegacySize(200, 50) == 400 && Map::scaleFromLegacySize(50, 10) == 25,
              "the result stays within 25-400 %");
        // The inventory grid's slot went from 18 to 20 units (L-357): an older scale keeps the grid's size.
        auto oldGrid = decodeSettings(R"({"hud":{"inventory":{"scale":100}}})");
        check(oldGrid.hud.inventory.scale == 90, "an inventory scale saved for the 18-unit slot becomes 90 %");
        auto newGrid = decodeSettings(R"({"hud":{"inventory":{"scale":100,"cell":20}}})");
        check(newGrid.hud.inventory.scale == 100, "a scale saved for the 20-unit slot is kept");
        check(decodeSettings(R"({"hud":{"inventory":{"scale":50}}})").hud.inventory.scale == 45,
              "the converted scale keeps its proportion inside 25-400 %");
        check(decodeSettings(R"({"hud":{"inventory":{"scale":110}}})").hud.inventory.scale == 100
              && decodeSettings(R"({"hud":{"inventory":{"scale":150}}})").hud.inventory.scale == 135,
              "the converted scale rounds to the 5 % step");
        check(decodeSettings(R"({"map":{"minimap":true}})").hud.inventory.scale == 100, "no saved grid keeps the default");
        auto none = decodeSettings(R"({"hud":{"minimap":{"scale":120}},"map":{"minimap":true,"side":288}})");
        check(none.hud.minimap.scale == 120, "a file without map.size keeps its scale");
        { std::ofstream file(path, std::ios::trunc); file << R"({"hud":{"minimap":{"scale":120}},"map":{"size":30}})"; }
        auto converted = readSettings(path);
        check(converted.hud.minimap.scale == 135, "a file with map.size converts on load, then to the larger side (180 %, three quarters)");
        writeSettings(path, converted);
        std::ifstream file(path);
        std::string saved{std::istreambuf_iterator<char>(file), {}};
        file.close();
        check(saved.find("\"size\"") == std::string::npos, "saving removes map.size");
        // L-469: the placement mode nothing read leaves the file the same way. L-15: the breaking mode and band
        // beside it leave too, as the shape and rows they load as.
        { std::ofstream old(path, std::ios::trunc); old << R"({"interaction":{"breakingMode":"column","breakingBand":3,"placementMode":"column"}})"; }
        auto placed = readSettings(path);
        writeSettings(path, placed);
        std::ifstream placedFile(path);
        std::string rewritten{std::istreambuf_iterator<char>(placedFile), {}};
        placedFile.close();
        check(placed.interaction.restrictionShape == interaction::RestrictionMode::Line && rewritten.find("placementMode") == std::string::npos
              && rewritten.find("breakingMode") == std::string::npos && rewritten.find("breakingBand") == std::string::npos
              && rewritten.find("\"restrictionShape\": \"line\"") != std::string::npos,
              "saving removes the old placement and breaking modes and writes the shape");
        {
            // L-472: a row's own key is saved under its option's id beside the actions' and leaves the file when unbound.
            for (auto const& action : input::actions)
                check(!settings::find(action.id), "no action id is an option id: both name a key in the file's bindings");
            auto fileText = [&] {
                std::ifstream in(path);
                return std::string{std::istreambuf_iterator<char>(in), {}};
            };
            auto const zoom = static_cast<size_t>(input::Action::Zoom);
            input::Chord const z{{input::Device::Key, 'Z'}}, k{{input::Device::Key, 'K'}}, ctrlWheel{{input::Device::Key, 0xA2}, {input::Device::Wheel, 1}};
            { std::ofstream old(path, std::ios::trunc); old << R"({"orderedBindings":true,"bindings":{"zoom":[{"device":"key","code":90}]}})"; }
            auto keyed = readSettings(path);
            writeSettings(path, keyed);
            check(keyed.bindings.rows.empty() && keyed.bindings[zoom] == z && fileText().find("null") == std::string::npos
                  && fileText().find("\"map.") == std::string::npos && fileText().find("\"inventory.") == std::string::npos,
                  "an old file has no row keys, and saving it adds none");
            input::setBinding(keyed.bindings, input::Target("map.waypointsWorld"), k);
            input::setBinding(keyed.bindings, input::Target("interaction.sneakPlacementPacket"), ctrlWheel);
            writeSettings(path, keyed);
            auto again = readSettings(path);
            check(again.bindings.rows == input::RowKeys{{"interaction.sneakPlacementPacket", ctrlWheel}, {"map.waypointsWorld", k}}
                  && again.bindings[zoom] == z && fileText().find("\"map.waypointsWorld\"") != std::string::npos,
                  "a switch row's and a choice row's key survive a restart, the action's key beside them");
            input::setBinding(again.bindings, input::Target("map.waypointsWorld"), std::nullopt);
            writeSettings(path, again);
            check(readSettings(path).bindings.rows == input::RowKeys{{"interaction.sneakPlacementPacket", ctrlWheel}}
                  && fileText().find("\"map.waypointsWorld\"") == std::string::npos && fileText().find("null") == std::string::npos,
                  "an unbound row's key leaves the file");
            again.bindings = {}; // Hotkeys' reset
            writeSettings(path, again);
            auto const reset = readSettings(path);
            check(reset.bindings.rows.empty() && !reset.bindings[zoom] && fileText().find("sneakPlacementPacket\":[") == std::string::npos,
                  "Hotkeys' reset takes the row keys out with the action overrides");
            auto const stored = decodeSettings(R"({"orderedBindings":true,"bindings":{
                "interaction.attackTicks":[{"device":"key","code":75}],"inventory.transferWheelOne":[{"device":"key","code":75}],
                "visuals.hideWeather":[{"device":"key","code":75}],"map.waypoints":[{"device":"key","code":75}],
                "hud.info.shadow":[{"device":"key","code":75}],"no.such":[{"device":"key","code":75}],
                "map.waypointsWorld":[],"interaction.sneakPlacementInvert":[{"device":"key","code":999}],"map.radarFaces":[{"device":"key","code":75}]}})");
            check(stored.bindings.rows == input::RowKeys{{"map.radarFaces", k}},
                  "a number row, a gesture's switch, a row with an action's key, a feature's switch, a layout option, an unknown id, "
                  "an empty and an invalid chord keep no row key");
        }
        { std::ofstream back(path, std::ios::trunc); back << R"({"hud":{"minimap":{"scale":135}},"map":{"side":288}})"; }
        check(readSettings(path).hud.minimap.scale == 135, "a converted file does not convert again");
        // L-457: the side at 100 % went from a fifth of the screen's height to 288 px at 1080p, 96 blocks by default.
        check(Map::fromSmallerSide(100, 128).scale == 100 && Map::fromSmallerSide(100, 128).zoom == map::defaultZoomIndex,
              "an untouched minimap takes the new side and range");
        check(Map::fromSmallerSide(150, 128).scale == 115 && map::blocksAcross(Map::fromSmallerSide(150, 128).zoom) == 128
                  && Map::fromSmallerSide(100, 64).scale == 75 && map::blocksAcross(Map::fromSmallerSide(100, 64).zoom) == 64
                  && Map::fromSmallerSide(25, 128).scale == 25 && Map::fromSmallerSide(400, 256).scale == 300,
              "a changed minimap keeps about its side and its range");
        auto untouched = decodeSettings(R"({"hud":{"minimap":{"scale":100}},"map":{"minimap":true,"range":128}})");
        check(untouched.hud.minimap.scale == 100 && map::blocksAcross(untouched.map.zoom) == 96, "an older file's untouched minimap gets the new defaults");
        auto sized = decodeSettings(R"({"hud":{"minimap":{"scale":150}},"map":{"range":128}})");
        check(sized.hud.minimap.scale == 115 && map::blocksAcross(sized.map.zoom) == 128, "an older file's enlarged minimap keeps its look");
        auto ranged = decodeSettings(R"({"map":{"range":64}})");
        check(ranged.hud.minimap.scale == 75 && map::blocksAcross(ranged.map.zoom) == 64, "an older file's other range keeps the map's side");
        check(ranged.hud.minimap.standardText && !sized.hud.minimap.standardText && !untouched.hud.minimap.standardText,
              "a converted minimap's text keeps about its size: standard from 100 %, else still following the scale");
        check(decodeSettings("{}").hud.minimap.scale == 100 && map::blocksAcross(decodeSettings("{}").map.zoom) == 96
                  && decodeSettings(R"({"camera":true})").hud.minimap.scale == 100,
              "a new install starts at the new defaults");
        writeSettings(path, sized);
        auto again = readSettings(path);
        check(again.hud.minimap.scale == 115 && map::blocksAcross(again.map.zoom) == 128, "the side converts once");
        Settings chosen;
        chosen.hud.minimap.scale = 100, chosen.map.zoom = map::zoomIndexFor(128);
        writeSettings(path, chosen);
        check(readSettings(path).hud.minimap.scale == 100 && map::blocksAcross(readSettings(path).map.zoom) == 128,
              "100 % and 128 blocks chosen after the change are kept");
    }
    {
        // L-501: only the container view hangs beside the crosshair.
        Settings kept;
        kept.hud.container.scale = 125;
        writeSettings(path, kept);
        auto back = readSettings(path).hud.container;
        check(back.anchor == ui::Anchor::BesideCrosshair && back.dx == 12 && back.scale == 125, "its place survives a save");
        check(decodeSettings(R"({"hud":{"target":{"anchor":9}}})").hud.target.anchor == ui::Anchor::TopCenter
                  && decodeSettings(R"({"hud":{"container":{"anchor":10}}})").hud.container.anchor == ui::Anchor::BesideCrosshair
                  && decodeSettings(R"({"hud":{"container":{"anchor":-1}}})").hud.container.anchor == ui::Anchor::BesideCrosshair,
              "an anchor the element cannot have is its default");
    }
    {
        // L-357: standard-size text, off unless chosen (maintainer 2026-11-30).
        check(!decodeSettings(R"({"hud":{"target":{"scale":150}}})").hud.target.standardText
                  && !decodeSettings(R"({"hud":{"minimap":{"scale":150}}})").hud.minimap.standardText,
              "a saved element without the choice follows its scale");
        check(!decodeSettings("{}").hud.durability.standardText && !decodeSettings("{}").hud.info.standardText
                  && decodeSettings("{}").hud.minimap.standardText,
              "a new install starts the minimap's text at the standard size, the others following their scale (L-457)");
        check(decodeSettings(R"({"hud":{"durability":{"scale":150,"standardText":true}}})").hud.durability.standardText,
              "a saved choice of the standard size is kept");
        Settings sized;
        sized.hud.minimap.standardText = false;
        sized.hud.playerList.standardText = true;
        writeSettings(path, sized);
        auto back = readSettings(path);
        check(!back.hud.minimap.standardText && back.hud.playerList.standardText, "the text choice survives a save");
        // A minimap saved with "Text size": the nearer choice (150 % x 65 % = 0.975, nearer the standard 1).
        check(decodeSettings(R"({"map":{"textSize":65},"hud":{"minimap":{"scale":150}}})").hud.minimap.standardText
                  && !decodeSettings(R"({"map":{"textSize":100},"hud":{"minimap":{"scale":150}}})").hud.minimap.standardText
                  && !decodeSettings(R"({"map":{"textSize":65},"hud":{"minimap":{"scale":150,"standardText":false}}})").hud.minimap.standardText,
              "an old text size converts once to the nearer text choice");
        Settings converted = decodeSettings(R"({"map":{"textSize":65},"hud":{"minimap":{"scale":150}}})");
        writeSettings(path, converted);
        check(readSettings(path).hud.minimap.standardText, "a converted text choice survives a save and does not convert again");
    }
    {
        // L-435: a file from before Zoom smoothness lost its switch keeps a chosen strength after a save.
        { std::ofstream file(path, std::ios::trunc); file << R"({"camera":{"smoothZoom":false,"zoomSmooth":false,"zoomSmoothness":50}})"; }
        Settings chosen = readSettings(path);
        check(chosen.camera.zoomSmoothness == 0, "an old off switch reads as 0 %");
        chosen.camera.zoomSmoothness = 60;
        writeSettings(path, chosen);
        check(readSettings(path).camera.zoomSmoothness == 60, "a strength chosen after the change survives the next load");
    }
    {
        Settings target;
        target.information.targetSchematic = false;
        writeSettings(path, target);
        check(!readSettings(path).information.targetSchematic, "hidden schematic information survives restart");
    }
    {
        Settings target;
        target.information.slimeChunk = true;
        target.map.worldMapSlime = true;
        writeSettings(path, target);
        auto loaded = readSettings(path);
        check(loaded.information.slimeChunk && loaded.map.worldMapSlime, "the slime chunk line and map layer survive a restart");
        target.map.mapMarks = false;
        target.map.marksShownOn = 2;
        target.map.radarShownOn = 1;
        target.map.slimeShownOn = 0;
        writeSettings(path, target);
        loaded = readSettings(path);
        check(!loaded.map.mapMarks && loaded.map.marksShownOn == 2 && loaded.map.radarShownOn == 1 && loaded.map.slimeShownOn == 0,
              "the map headings' switches and map choices survive a restart");
    }
    {
        auto encoded = [&](Settings const& value) {
            writeSettings(path, value);
            std::ifstream file(path);
            return std::string(std::istreambuf_iterator<char>(file), {});
        };
        // A present but empty section must give the same values as a missing one,
        // so load fallbacks cannot drift from the defaults in Settings.h.
        auto defaults = encoded(Settings{});
        for (auto section : {"bindings", "camera", "hud", "information", "inspection", "interaction",
                             "interface", "inventory", "lighting", "map", "overlays", "visuals"})
            check(encoded(decodeSettings(std::string(R"({")") + section + R"(":{}})")) == defaults,
                  "an empty settings section decodes to the defaults");
    }
    {
        Settings selected;
        selected.camera.freeCameraWorldFixed = false;
        selected.visuals.hideEffects = false;
        selected.visuals.hideWeather = selected.visuals.hideParticles = true;
        writeSettings(path,selected);
        auto restored = readSettings(path);
        check(!restored.camera.freeCameraWorldFixed, "the Player reference survives saving and restarting");
        check(!restored.visuals.hideEffects && restored.visuals.hideWeather && restored.visuals.hideParticles,
              "saving a disabled master retains both selected effects across restart");
    }
    // Exercise the actual UI accessors through disk persistence. This catches
    // options which appear editable but are omitted from encoding or decoding.
    std::unordered_set<std::string_view> ids;
    for (auto const& option : settings::options) {
        check(ids.insert(option.id).second, "option identities are unique");
        check(settings::find(option.id) == &option, "stable option lookup");
        for (auto locale : ui::translations::locales)
            check(!ui::translations::find(option.label, locale).empty(), "option labels exist");
        Settings edited;
        option.adjust(edited, 1);
        // A setting whose default is its top (ghost size, L-424) is edited downward.
        if (option.read(edited) == option.read(Settings{})) {
            edited = Settings{};
            option.adjust(edited, -1);
        }
        check(option.read(edited) != option.read(Settings{}), "editing changes the target value");
        for (auto const& other : settings::options)
            if (other.id != option.id)
                check(other.read(edited) == other.read(Settings{}), "editing preserves unrelated options");
        writeSettings(path, edited);
        auto restored = readSettings(path);
        // The Auto Attack/Use switches are session state: a new game must not
        // start clicking, so they load switched off.
        bool session = option.id == "interaction.autoAttack" || option.id == "interaction.autoUse";
        for (auto const& other : settings::options)
            check(session ? other.read(restored) == other.read(Settings{}) : other.read(restored) == other.read(edited),
                  "all options survive disk round trip; session switches load off");
    }
    check(settings::find("unknown") == nullptr, "unknown option lookup is safe");
    {
        auto legacy = decodeSettings("{}");
        for (auto const& binding : legacy.bindings) check(!binding, "legacy settings fall back to Lamium defaults");
        auto configured = decodeSettings(R"({"bindings":{"zoom":[{"device":"key","code":90},{"device":"key","code":51}],"sort":[],"nightvision":[{"device":"key","code":16},{"device":"wheel","code":1}]}})");
        writeSettings(path, configured);
        check(readSettings(path).bindings == configured.bindings, "chords, wheel and explicit unbound survive restart");
        auto const border = static_cast<size_t>(input::Action::ChunkBorders);
        input::Chord f3b{{input::Device::Key, 0x72}, {input::Device::Key, 0x42}}, bf3{f3b[1], f3b[0]};
        check(decodeSettings(R"({"bindings":{"chunkborders":[{"device":"key","code":66},{"device":"key","code":114}]}})")
            .bindings[border] == f3b, "sorted legacy chords regain F3-first press order");
        auto ordered = decodeSettings(R"({"orderedBindings":true,"bindings":{"chunkborders":[{"device":"key","code":66},{"device":"key","code":114}]}})");
        check(ordered.bindings[border] == bf3, "saved press order is kept as written");
        writeSettings(path, ordered);
        check(readSettings(path).bindings[border] == bf3, "press order survives restart");
        configured.bindings[static_cast<size_t>(input::Action::Zoom)].reset();
        writeSettings(path, configured);
        check(!readSettings(path).bindings[static_cast<size_t>(input::Action::Zoom)], "reset removes only the override");
        check(readSettings(path).bindings[static_cast<size_t>(input::Action::Sort)]->empty(), "reset preserves another unbound action");
        auto locked = decodeSettings(R"({"bindings":{"settings":[]}})"
        );
        check(!locked.bindings[static_cast<size_t>(input::Action::Settings)],
              "stored empty settings binding recovers the default");
        auto remapped = decodeSettings(R"({"bindings":{"settings":[{"device":"key","code":70}]}})"
        );
        check(remapped.bindings[static_cast<size_t>(input::Action::Settings)]
                  == input::Chord{input::Token{input::Device::Key, 70}},
              "non-empty settings binding still loads");
        for (auto invalid : {R"({"bindings":[]})", R"({"bindings":{"zoom":true}})",
                             R"({"bindings":{"zoom":[{"device":"wheel","code":1}]}})",
                             R"({"bindings":{"sort":[{"device":"key","code":4294967350}]}})",
                             R"({"bindings":{"sort":[{"device":"key","code":51.5}]}})"}) {
            auto skipped = decodeSettings(invalid);
            check(!skipped.bindings[static_cast<size_t>(input::Action::Zoom)]
                  && !skipped.bindings[static_cast<size_t>(input::Action::Sort)],
                  "malformed bindings keep their defaults without integer narrowing");
        }
        auto mixed = decodeSettings(R"({"bindings":{"zoom":[{"device":true,"code":4}],
            "sort":[{"device":"key","code":75}]},"camera":{"magnification":6}})");
        check(!mixed.bindings[static_cast<size_t>(input::Action::Zoom)]
              && mixed.bindings[static_cast<size_t>(input::Action::Sort)] == input::Chord{{input::Device::Key, 75}}
              && mixed.camera.magnification == 6, "one malformed binding leaves other bindings and settings intact");
    }
    {
        std::ofstream initial(path);
        initial << R"({"version":1,"extension":{"keep":true},"camera":{"futureField":42}})";
    }
    old.lighting.nightVision = true;
    old.inventory.sorting = false;
    old.inventory.sortContainers = false;
    old.inventory.transfer = true;
    old.inventory.handRestock = true;
    old.inventory.restockFromHotbar = false;
    old.inventory.transferWheelOne = false;
    old.inventory.transferWheelStack = false;
    old.inventory.transferDragStack = false;
    old.inventory.transferDragOne = false;
    old.inventory.transferWheelMatching = false;
    old.inventory.transferWheelAll = false;
    old.inventory.transferClickMatching = false;
    old.inventory.transferClickAll = false;
    old.inventory.transferDragKeepOne = false;
    old.inventory.transferDropMatching = false;
    old.inventory.transferDropHovered = false;
    old.ui.automationStatus = false;
    old.interaction.attackTicks = 12;
    old.camera.freelookToggle = true;
    old.camera.freelookStartPerspective = 2;
    old.camera.freeCameraToggle = false;
    old.interaction.useTicks = 34;
    old.interaction.attackClicks = 3;
    old.interaction.useClicks = 4;
    writeSettings(path, old);
    auto loaded = readSettings(path);
    check(loaded.inventory.handRestock && !loaded.inventory.restockFromHotbar,
          "restock switch and hotbar source preference survive disk round trip");
    check(loaded.interaction.attackTicks == 12 && loaded.interaction.useTicks == 34
          && loaded.interaction.attackClicks == 3 && loaded.interaction.useClicks == 4,
          "independent attack and use intervals and click rates survive disk round trip");
    check(loaded.camera.magnification == 3.5f && loaded.lighting.nightVision && loaded.camera.freelookToggle
          && loaded.camera.freelookStartPerspective == 2 && !loaded.camera.freeCameraToggle, "disk round trip");
    check(!loaded.inventory.sorting && !loaded.inventory.sortContainers && loaded.inventory.transfer,
          "inventory switches survive saves");
    check(!loaded.inventory.transferWheelOne && !loaded.inventory.transferWheelStack
          && !loaded.inventory.transferDragStack && !loaded.inventory.transferDragOne,
          "transfer gesture switches survive saves");
    check(!loaded.inventory.transferWheelMatching && !loaded.inventory.transferWheelAll
          && !loaded.inventory.transferClickMatching && !loaded.inventory.transferClickAll
          && !loaded.inventory.transferDragKeepOne && !loaded.inventory.transferDropMatching
          && !loaded.inventory.transferDropHovered
          && loaded.inventory.transferDropOne, "new transfer switches survive saves");
    auto legacyTransfer = decodeSettings(R"({"inventory":{"transfer":false,"transferDragOne":false}})");
    check(!legacyTransfer.inventory.transfer && !legacyTransfer.inventory.transferDragOne
          && legacyTransfer.inventory.transferWheelMatching && legacyTransfer.inventory.transferWheelAll
          && legacyTransfer.inventory.transferClickMatching && legacyTransfer.inventory.transferClickAll
          && legacyTransfer.inventory.transferDragKeepOne && legacyTransfer.inventory.transferCursorMatching
          && legacyTransfer.inventory.transferDropOne && legacyTransfer.inventory.transferDropKeepOne
          && legacyTransfer.inventory.transferDropAll && legacyTransfer.inventory.transferDropMatching
          && legacyTransfer.inventory.transferDropHovered, "older settings retain old choices and default new gestures on");
    check(!loaded.ui.automationStatus, "hidden automation status survives restart");
    auto contents = [&]() {
        std::ifstream file(path);
        return std::string{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    };
    auto saved = contents();
    check(saved.find("futureField") != std::string::npos && saved.find("extension") != std::string::npos,
          "unknown fields survive saves");
#ifdef _WIN32
    auto handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    check(handle != INVALID_HANDLE_VALUE, "lock destination for replacement failure test");
    bool rejected = false;
    try { writeSettings(path, Settings{}); } catch (...) { rejected = true; }
    CloseHandle(handle);
    check(rejected && contents() == saved, "failed replacement must preserve previous settings");
    auto temporary = path; temporary += ".tmp";
    check(!std::filesystem::exists(temporary), "failed save cleans its temporary file");
#endif
}
