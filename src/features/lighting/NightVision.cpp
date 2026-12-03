#include "features/lighting/NightVision.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "features/lighting/VisionCheck.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/memory/Memory.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/screens/InGamePlayScreen.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/deps/core/utility/NonOwnerPointer.h"
#include "mc/deps/minecraft_renderer/framebuilder/FrameBuilder.h"
#include "mc/deps/minecraft_renderer/framebuilder/RenderPlayerVisionDescription.h"
#include "mc/options/GraphicsMode.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/effect/EffectDuration.h"
#include "mc/world/effect/MobEffectInstance.h"
#include "mc/client/renderer/ptexture/BaseLightData.h"
#include "mc/client/renderer/ptexture/BaseLightTextureImageBuilder.h"
#include "mc/client/world/level/dimension/NetherLightTextureImageBuilder.h"
#include <Windows.h>
#include <cstring>
#include <intrin.h>
#include <functional>
#include <variant>

namespace lamium {
namespace {
LL_TYPE_INSTANCE_HOOK(BaseLightHook, ll::memory::HookPriority::Normal, BaseLightTextureImageBuilder,
    &BaseLightTextureImageBuilder::$createBaseLightTextureData, std::unique_ptr<BaseLightData>,
    IClientInstance* client, BaseLightData const& previous) {
    auto data = origin(client, previous);
    NightVision::instance().apply(data.get());
    return data;
}
LL_TYPE_INSTANCE_HOOK(NetherLightHook, ll::memory::HookPriority::Normal, NetherLightTextureImageBuilder,
    &NetherLightTextureImageBuilder::$createBaseLightTextureData, std::unique_ptr<BaseLightData>,
    IClientInstance* client, BaseLightData const& previous) {
    auto data = origin(client, previous);
    NightVision::instance().apply(data.get());
    return data;
}
bool baseInstalled = false;
bool netherInstalled = false;

// Vibrant Visuals does not read the light texture: it is told about the
// player's vision by a description the frame builder is given each frame
// (L-444). The builder is an interface without symbols, so the overload that
// takes it is hooked by its virtual slot and passed a copy with night vision
// on. Nothing of the game's is written.
using mce::framebuilder::FrameBuilder;
using VisionVariant = std::variant<
    std::reference_wrapper<mce::framebuilder::RenderFlameBillboardDescription const>,
    std::reference_wrapper<mce::framebuilder::BlitFlipbookTextureDescription const>,
    std::reference_wrapper<mce::framebuilder::RenderParticleDescription const>,
    std::reference_wrapper<mce::framebuilder::RenderPlayerVisionDescription const>,
    std::reference_wrapper<mce::framebuilder::RenderShadowDescription const>,
    std::reference_wrapper<mce::framebuilder::FadeToBlackDescription const>,
    std::reference_wrapper<mce::framebuilder::RenderCameraAimAssistHighlightDescription const>,
    std::reference_wrapper<mce::framebuilder::FullscreenEffectDescription const>,
    std::reference_wrapper<mce::framebuilder::gamecomponents::EditorHighlightConfiguration const>>;
// The variant as the game passes it: by address, the reference first.
struct RawVariant { void const* ref; std::int8_t which; };
struct RawVision { bool enabled; float scale, fog, sky, darkness; };
static_assert(sizeof(RawVision) == sizeof(mce::framebuilder::RenderPlayerVisionDescription) && sizeof(RawVision) == 20);
constexpr int insertOverloads = 6, visionKind = 3;

std::uintptr_t visionTarget = 0;
bool visionInstalled = false, renderInstalled = false, visionRefused = false;
std::atomic<void*> visionBuilder{nullptr};
std::atomic<DWORD> renderThread{0};
std::atomic<bool> advancedGraphics{false}; // Vibrant Visuals or ray tracing.
std::atomic<int> graphicsMode{-1};
lighting::VisionTrust visionTrust; // Render thread only.
int visionAppliedMode = -1; // Render thread only: logged once a mode.
bool visionTrusted = false, visionMissLogged = false; // Render thread only: logged once.
std::atomic<bool> otherThreadLogged{false};

void visionLog(char const* text) noexcept {
    try { Runtime::instance().self().getLogger().info("Night Vision under Vibrant Visuals: {}", text); } catch (...) {}
}
void refuseVision(char const* why) {
    if (!visionRefused) visionLog(why);
    visionRefused = true;
}

LL_TYPE_INSTANCE_HOOK(VisionInsert, ll::memory::HookPriority::Normal, FrameBuilder, visionTarget, void,
    RawVariant* description) {
    bool const vision = this == visionBuilder.load(std::memory_order_relaxed) && description->which == visionKind
        && description->ref;
    bool const here = GetCurrentThreadId() == renderThread.load(std::memory_order_relaxed);
    if (vision && !here && !otherThreadLogged.exchange(true))
        visionLog("alternative 3 arrives on another thread than the renderer's; those are left vanilla");
    if (vision && here) {
        RawVision vision;
        std::memcpy(&vision, description->ref, sizeof(vision));
        lighting::VisionValues values;
        std::memcpy(&values.enabled, description->ref, 1);
        values.scale = vision.scale; values.fog = vision.fog; values.sky = vision.sky; values.darkness = vision.darkness;
        bool const shaped = lighting::visionShaped(values);
        bool const trusted = visionTrust.note(shaped);
        if (trusted && !visionTrusted) { visionTrusted = true; visionLog("the slot carries the player's vision"); }
        if (!trusted && !visionMissLogged && (!shaped || visionTrust.inFrame > lighting::VisionTrust::perFrame)) {
            visionMissLogged = true;
            try {
                Runtime::instance().self().getLogger().info("Night Vision under Vibrant Visuals: passed on as it is and "
                    "counting again: {} in this frame, first byte {}, scale {}, fog {}, sky {}, darkness {}",
                    visionTrust.inFrame, values.enabled, values.scale, values.fog, values.sky, values.darkness);
            } catch (...) {}
        }
        if (trusted && advancedGraphics.load(std::memory_order_relaxed) && NightVision::instance().enabled()
            && versionSensitiveAllowed(capabilities::Id::NightVision)) {
            // Whether the builder copies the description or keeps the
            // reference is not known: the copy outlives the call.
            thread_local RawVision copy;
            copy = vision;
            copy.enabled = true;
            copy.scale = 1;
            RawVariant changed{&copy, static_cast<std::int8_t>(visionKind)};
            if (int mode = graphicsMode.load(std::memory_order_relaxed); mode != visionAppliedMode) {
                visionAppliedMode = mode;
                try {
                    Runtime::instance().self().getLogger().info(
                        "Night Vision under Vibrant Visuals: the vision is passed with night vision on (graphics mode {})", mode);
                } catch (...) {}
            }
            origin(&changed);
            return;
        }
    }
    origin(description);
}

bool gameMemory(void const* address, bool code) {
    MEMORY_BASIC_INFORMATION page{};
    if (!VirtualQuery(address, &page, sizeof(page)) || page.State != MEM_COMMIT
        || page.AllocationBase != GetModuleHandleW(nullptr)
        || (page.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    auto protection = page.Protect & 0xff;
    bool const runs = protection == PAGE_EXECUTE || protection == PAGE_EXECUTE_READ
        || protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    return code ? runs : !runs;
}
bool variantLayoutHolds() {
    mce::framebuilder::RenderPlayerVisionDescription vision{};
    VisionVariant variant{std::cref(vision)};
    if (sizeof(VisionVariant) != 16 || sizeof(RawVariant) != 16) return false;
    RawVariant raw{};
    std::memcpy(&raw, &variant, sizeof(raw));
    return raw.ref == &vision && raw.which == visionKind;
}
// Render thread, every frame: cheap once bound.
void bindVision(FrameBuilder* builder) {
    if (visionRefused || !builder) return;
    static auto const before = ll::memory::getVtableIndex(&FrameBuilder::_getTextureResourceService);
    static auto const after = ll::memory::getVtableIndex(&FrameBuilder::_initiateTDR);
    static auto const slot = ll::memory::getVtableIndex(
        static_cast<void (FrameBuilder::*)(VisionVariant)>(&FrameBuilder::_insert));
    // The six overloads lie between their neighbours in the class; a class
    // that changed shape is left alone.
    if (!before || !after || !slot || *after != *before + insertOverloads + 1 || *slot <= *before || *slot >= *after
        || *after > 512)
        return refuseVision("the frame builder's insert overloads are not where the headers put them; left vanilla");
    auto** table = *reinterpret_cast<void***>(builder);
    if (!gameMemory(table, false)) return refuseVision("the frame builder's virtual table is outside the game; left vanilla");
    void* target = table[*slot];
    if (visionInstalled) {
        if (reinterpret_cast<std::uintptr_t>(target) != visionTarget)
            return refuseVision("the frame builder's implementation changed; left vanilla");
        if (builder != visionBuilder.load()) { visionBuilder = builder; visionTrust = {}; }
        return;
    }
    if (!variantLayoutHolds()) return refuseVision("the description variant is not laid out as assumed; left vanilla");
    for (unsigned i = *before + 1; i < *after; ++i) {
        if (!gameMemory(table[i], true)) return refuseVision("an insert entry is outside game code; left vanilla");
        // A shared implementation would bring other overloads' calls here.
        if (i != *slot && table[i] == target) return refuseVision("two insert slots share one implementation; left vanilla");
    }
    visionTarget = reinterpret_cast<std::uintptr_t>(target);
    visionBuilder = builder;
    if (VisionInsert::hook() != 0) return refuseVision("the insert hook could not be installed; left vanilla");
    visionInstalled = true;
    try { Runtime::instance().self().getLogger().info("Night Vision under Vibrant Visuals: bound at virtual slot {}", *slot); }
    catch (...) {}
}

// A mod that draws the world itself takes night vision from what the game
// makes of the player's effect, which the renderer hooks above never reach
// (L-444). While the option is on the question by id is answered for the
// local player; no effect is given and nothing is sent. The game asks in
// three places, each twice: under the play screen's render (what such a mod
// follows), under the fog setup (the Nether's and the End's sky under Fancy
// changed with it) and for the light texture data. Only the first is
// answered, and an asker outside the game's own code. The answer is made
// once and never freed: it can be asked for from any thread.
bool effectInstalled = false; // Render thread, and stop().
bool effectRefused = false;
std::atomic<bool> effectLogged{false};
bool inGameImage(void const* address) {
    static auto const image = [] {
        auto const* base = reinterpret_cast<std::uint8_t const*>(GetModuleHandleW(nullptr));
        auto const* headers = reinterpret_cast<IMAGE_NT_HEADERS const*>(
            base + reinterpret_cast<IMAGE_DOS_HEADER const*>(base)->e_lfanew);
        return std::pair{base, base + headers->OptionalHeader.SizeOfImage};
    }();
    return address >= image.first && address < image.second;
}
thread_local int playScreenDepth = 0;
LL_TYPE_INSTANCE_HOOK(EffectScreen, ll::memory::HookPriority::Normal, InGamePlayScreen,
    &InGamePlayScreen::$render, void, ScreenContext& context, FrameRenderObject const& frame) {
    struct Scope { Scope() { ++playScreenDepth; } ~Scope() { --playScreenDepth; } } scope;
    origin(context, frame);
}
bool screenInstalled = false;
LL_TYPE_INSTANCE_HOOK(EffectAnswer, ll::memory::HookPriority::Normal, Actor,
    static_cast<MobEffectInstance const* (Actor::*)(uint) const>(&Actor::getEffect),
    MobEffectInstance const*, uint id) {
    void const* asker = _ReturnAddress();
    auto const* real = origin(id);
    try {
        if (!lighting::answersForEffect(real != nullptr, id, NightVision::instance().reports())
            || (playScreenDepth == 0 && inGameImage(asker)) || !isLocalPlayer() || !versionSensitiveAllowed(capabilities::Id::NightVision))
            return real;
        static MobEffectInstance const* const answer = [] {
            EffectDuration duration; duration.mValue = 20 * 60 * 60; // Long enough never to blink.
            return new MobEffectInstance(lighting::nightVisionEffect, duration);
        }();
        if (!effectLogged.exchange(true)) visionLog("other mods are told the player has the effect");
        return answer;
    } catch (...) { return real; }
}

LL_TYPE_INSTANCE_HOOK(VisionPreRender, ll::memory::HookPriority::Normal, LevelRenderer,
    &LevelRenderer::preRenderUpdate, void,
    ScreenContext& context, LevelRenderPreRenderUpdateParameters& parameters) {
    try {
        renderThread = GetCurrentThreadId();
        visionTrust.frame();
        auto& client = static_cast<IClientInstance&>(mClientInstance);
        auto const mode = client.getOptions().getGraphicsMode();
        graphicsMode = static_cast<int>(mode);
        advancedGraphics = mode == GraphicsMode::Advanced || mode == GraphicsMode::RayTraced;
        if (!effectInstalled && !effectRefused && NightVision::instance().reports()) {
            if (!screenInstalled) screenInstalled = EffectScreen::hook() == 0;
            effectInstalled = screenInstalled && EffectAnswer::hook() == 0;
            if (!effectInstalled) effectRefused = true;
            visionLog(effectInstalled ? "the effect question is hooked for other mods"
                : "the effect question could not be hooked; left vanilla");
        }
        // Bound the first time it is wanted; players without the setting,
        // or in other graphics modes, never get the hook.
        if (advancedGraphics.load() && NightVision::instance().enabled()
            && capabilities::registry().status(capabilities::Id::NightVision).canProbe())
            bindVision(static_cast<Bedrock::NonOwnerPointer<FrameBuilder> const&>(context.frameBuilder).get());
    } catch (...) {
        // This frame only: refusing is for what bindVision itself finds wrong.
        static bool told = false;
        if (!told) { told = true; visionLog("the renderer could not be read this frame; tried again on the next"); }
    }
    origin(context, parameters);
}

}
NightVision& NightVision::instance() { static NightVision instance; return instance; }
bool NightVision::start() {
    if (running) return true;
    capabilities::begin(capabilities::Id::NightVision);
    try {
        if (!baseInstalled) baseInstalled = BaseLightHook::hook() == 0;
        if (!baseInstalled) { capabilities::hooks(capabilities::Id::NightVision,false); stop(); return false; }
        if (!netherInstalled) netherInstalled = NetherLightHook::hook() == 0;
        if (!netherInstalled) { capabilities::hooks(capabilities::Id::NightVision,false); stop(); return false; }
        // Vibrant Visuals' part binds from the renderer; without it the
        // light texture part still works.
        if (!renderInstalled) renderInstalled = VisionPreRender::hook() == 0;
        if (!renderInstalled) visionLog("the renderer hook could not be installed; left vanilla");
        running = true;
        capabilities::ready(capabilities::Id::NightVision);
        return true;
    } catch (std::exception const& error) {
        capabilities::hooks(capabilities::Id::NightVision,false);
        Runtime::instance().self().getLogger().error("Lighting initialization failed: {}", error.what());
        stop();
        return false;
    }
}
void NightVision::stop() {
    capabilities::stop(capabilities::Id::NightVision);
    running = false;
    // The binder first, or it could put the insert hook back.
    if (renderInstalled && VisionPreRender::unhook()) renderInstalled = false;
    if (!renderInstalled && visionInstalled && VisionInsert::unhook()) visionInstalled = false;
    if (!visionInstalled) {
        visionBuilder = nullptr; visionTarget = 0; visionTrust = {}; visionRefused = false;
        visionAppliedMode = -1; visionTrusted = visionMissLogged = false; otherThreadLogged = false;
    }
    if (!renderInstalled && effectInstalled && EffectAnswer::unhook()) effectInstalled = false;
    if (!effectInstalled && screenInstalled && EffectScreen::unhook()) screenInstalled = false;
    if (!effectInstalled) { effectLogged = false; effectRefused = false; }
    if (netherInstalled && NetherLightHook::unhook()) netherInstalled = false;
    if (baseInstalled && BaseLightHook::unhook()) baseInstalled = false;
    if (baseInstalled || netherInstalled || renderInstalled || visionInstalled || effectInstalled || screenInstalled) {
        capabilities::fail(capabilities::Id::NightVision,capabilities::Reason::RemovalFailed);
        Runtime::instance().self().getLogger().error("Could not remove a lighting hook");
    }
}
void NightVision::apply(BaseLightData* data) const {
    if (!data || !enabled() || !versionSensitiveAllowed(capabilities::Id::NightVision)) return;
    // Modify newly produced render data so the game's light-texture cache sees
    // the change on both enable and disable. No player effect is added.
    data->mNightvisionActive = true;
    data->mNightvisionScale = 1.0f;
    if (data->mUnderwaterVision) data->mUnderwaterScale = 1.0f;
    data->mDarkenWorldAmount = 0.0f;
    data->mPreviousDarkenWorldAmount = 0.0f;
    data->mDarknessFactor = 0.0f;
    data->mDarknessFactorPreviousFrame = 0.0f;
    // A low Brightness darkens the light curve's low end, which Night Vision
    // shows as dark rings around light sources (L-121). The texture is built
    // with full gamma; the Brightness option itself stays as the player set it.
    float gamma = data->mGamma;
    if (gamma != loggedGamma.exchange(gamma))
        try { Runtime::instance().self().getLogger().info("Night Vision: light gamma {} ({})", gamma, even.load() ? "even -> 1" : "vanilla"); } catch (...) {}
    if (even.load() && gamma < 1.0f) data->mGamma = 1.0f;
}
}
