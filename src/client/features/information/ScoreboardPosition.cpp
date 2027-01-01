#include "features/information/ScoreboardPosition.h"
#include "features/information/ChatPosition.h"
#include "features/information/PositionedHud.h"
#include "app/Runtime.h"
#include "app/Versions.h"
#include "app/CapabilityHooks.h"
#include "ui/Localization.h"
#include "ui/Widgets.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/SpriteComponent.h"
#include "mc/client/gui/controls/TextComponent.h"
#include "mc/client/gui/controls/VisualTree.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "ll/api/service/TargetedBedrock.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <utility>

namespace lamium::information::scoreboardPosition {
namespace {
bool installed = false, installedText = false, installedSprite = false;
std::optional<positioned_hud::Seen> seen;
std::mutex seenMutex;
std::atomic<bool> warnedClip{false};
using Frame = positioned_hud::Frame;
thread_local Frame const* active = nullptr;
// No game references or control changes: layout stays entirely vanilla.
struct RenderScope {
    Frame const* previous = std::exchange(active, nullptr);
    std::optional<Frame> frame;
    ~RenderScope() { active = previous; }
    void prepare(ScreenView const& view) {
        auto settings = Runtime::instance().snapshot();
        frame = positioned_hud::frame(view, installedText && installedSprite, settings->information.placesScoreboard(),
            settings->hud.scoreboard, !settings->information.showScoreboard, capabilities::Id::ScoreboardPosition);
        if (frame) active = &*frame;
    }
};
void prepare(positioned_hud::Translation& translation, UIControl& control) {
    if (!active) return;
    // The sidebar's parts sit a few panels under it; a clipping panel on the
    // way would cut a moved part, so that leaves the sidebar vanilla. Hiding
    // moves nothing, so it works under a clipping panel too.
    auto found = positioned_hud::ancestor(control, sidebarControl);
    if (!found.control) return;
    if (active->hidden) { translation.skip = true; return; }
    if (found.clipped) return;
    if (found.control->mClipsChildren) {
        if (!warnedClip.exchange(true))
            Runtime::instance().self().getLogger().warn("Scoreboard position: the sidebar clips its parts; it stays vanilla");
        return;
    }
    if (found.control->mCachedPositionDirty) found.control->_setCachedPosition();
    glm::vec2 at = *found.control->mCachedPosition, size = *found.control->mSize;
    translation.apply(control, *active, {at.x, at.y, size.x, size.y});
    if (translation.owner) positioned_hud::rememberSize(seenMutex, seen, size.x, size.y, *active);
}
// For this draw only: Translation puts the control's place and size back.
void roomForText(positioned_hud::Translation const& translation, TextComponent const& text) {
    if (!translation.owner || translation.scale == 1) return;
    UIControl& control = *translation.owner;
    ::ui::TextAlignment const alignment = text.mAlignment;
    float const side = alignment == ::ui::TextAlignment::Center ? .5f : alignment == ::ui::TextAlignment::Right ? 1.f : 0.f;
    glm::vec2 at = *control.mCachedPosition, size = *control.mSize;
    auto const span = labelSpan(at.x, translation.size.x, control.mMaxSize->x, translation.scale, side);
    control.mCachedPosition = glm::vec2{span.x, at.y};
    control.mSize = glm::vec2{span.width, size.y};
}
}
LL_TYPE_INSTANCE_HOOK(ScoreboardHudRender, ll::memory::HookPriority::Normal, ScreenView,
    &ScreenView::render, void, UIRenderContext& context) {
    RenderScope scope;
    try { scope.prepare(*this); } catch (...) {}
    origin(context);
}
LL_TYPE_INSTANCE_HOOK(ScoreboardTextRender, ll::memory::HookPriority::Normal, TextComponent,
    &TextComponent::$render, void, UIRenderContext& context) {
    positioned_hud::Translation translation;
    try {
        prepare(translation, mOwner);
        roomForText(translation, *this);
    } catch (...) {}
    if (translation.skip) return;
    positioned_hud::TextScale scale(*this, translation);
    origin(context);
}
LL_TYPE_INSTANCE_HOOK(ScoreboardBackgroundRender, ll::memory::HookPriority::Normal, SpriteComponent,
    &SpriteComponent::render, void, UIRenderContext& context) {
    positioned_hud::Translation translation;
    try { prepare(translation, mOwner); } catch (...) {}
    if (translation.skip) return;
    origin(context);
}
std::optional<ui::hud_editor::Box> preview(MinecraftUIRenderContext& context, float width, float height,
                                           ui::HudElement const& element, bool outline) {
    float w = sampleWidth, h = sampleHeight;
    {
        std::lock_guard lock(seenMutex);
        if (seen && seen->screenW == width && seen->screenH == height) { w = seen->width; h = seen->height; }
    }
    auto box = chatPosition::placed(width, height, w, h, element);
    if (!box || outline) return box;
    // Sample only; the gameplay sidebar is still rendered by vanilla.
    float z = chatPosition::zoom(element);
    ui::fill(context, box->x, box->y, box->w, box->h, ui::palette::panel, .5f);
    ui::labelScaled(context, box->x, box->y + z, box->w, ui::translated("scoreboardPosition.sample"), z,
                    ui::palette::text, ui::Align::Center, false);
    int rows = std::min(3, static_cast<int>((box->h - 10 * z) / (10 * z)));
    for (int i = 0; i < rows; ++i) {
        float y = box->y + (11 + 10 * static_cast<float>(i)) * z;
        ui::labelScaled(context, box->x + 2 * z, y, std::max(0.f, box->w - 14 * z), i == 0 ? "Steve" : i == 1 ? "Alex" : "Noor", z,
                        ui::palette::text, ui::Align::Left, false);
        ui::labelScaled(context, box->x, y, std::max(0.f, box->w - 2 * z), std::to_string(12 - 4 * i), z,
                        ui::palette::warning, ui::Align::Right, false);
    }
    context.flushText(0, std::nullopt);
    return box;
}
void start() noexcept {
    positioned_hud::start<ScoreboardHudRender, ScoreboardTextRender, ScoreboardBackgroundRender>(
        capabilities::Id::ScoreboardPosition, installed, installedText, installedSprite,
        "Scoreboard position cannot hook the HUD components; the scoreboard stays vanilla");
}
void stop() {
    positioned_hud::stop<ScoreboardHudRender, ScoreboardTextRender, ScoreboardBackgroundRender>(
        capabilities::Id::ScoreboardPosition, installed, installedText, installedSprite, seenMutex, seen);
}
}
