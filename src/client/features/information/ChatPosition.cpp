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

namespace lamium::information::chatPosition {
namespace {
bool installed = false, installedText = false, installedSprite = false;
std::optional<positioned_hud::Seen> seen;
std::mutex seenMutex;
using Frame = positioned_hud::Frame;
thread_local Frame const* active = nullptr;
// No game references or control changes: layout stays entirely vanilla.
struct RenderScope {
    Frame const* previous = std::exchange(active, nullptr);
    std::optional<Frame> frame;
    ~RenderScope() { active = previous; }
    void prepare(ScreenView const& view) {
        auto settings = Runtime::instance().snapshot();
        frame = positioned_hud::frame(view, installedText && installedSprite, settings->information.placesChat(),
            settings->hud.chat, !settings->information.showChat, capabilities::Id::ChatPosition);
        if (frame) active = &*frame;
    }
};
void prepare(positioned_hud::Translation& translation, UIControl& control) {
    if (!active) return;
    std::string const& name = *control.mName;
    if (name != "chat_text" && name != "chat_background") return;
    // A clipping panel on the way would cut a moved part, so that leaves the
    // chat where it is; hiding moves nothing and works either way.
    auto found = positioned_hud::ancestor(control, [](std::string_view part) { return part == "chat_panel"; });
    if (!found.control) return;
    auto parent = found.control->mParent.lock();
    if (!parent || *parent->mName != "chat_stack") return;
    if (active->hidden) { translation.skip = true; return; }
    if (found.clipped || found.control->mClipsChildren || parent->mClipsChildren) return;
    if (found.control->mCachedPositionDirty) found.control->_setCachedPosition();
    glm::vec2 at = *found.control->mCachedPosition, size = *found.control->mSize;
    translation.apply(control, *active, {at.x, at.y, size.x, size.y});
    if (translation.owner) positioned_hud::rememberSize(seenMutex, seen, size.x, size.y, *active);
}
}
LL_TYPE_INSTANCE_HOOK(ChatHudRender, ll::memory::HookPriority::Normal, ScreenView,
    &ScreenView::render, void, UIRenderContext& context) {
    RenderScope scope;
    try { scope.prepare(*this); } catch (...) {}
    origin(context);
}
LL_TYPE_INSTANCE_HOOK(ChatTextRender, ll::memory::HookPriority::Normal, TextComponent,
    &TextComponent::$render, void, UIRenderContext& context) {
    positioned_hud::Translation translation;
    try { prepare(translation, mOwner); } catch (...) {}
    if (translation.skip) return;
    positioned_hud::TextScale scale(*this, translation);
    origin(context);
}
LL_TYPE_INSTANCE_HOOK(ChatBackgroundRender, ll::memory::HookPriority::Normal, SpriteComponent,
    &SpriteComponent::render, void, UIRenderContext& context) {
    positioned_hud::Translation translation;
    try { prepare(translation, mOwner); } catch (...) {}
    if (translation.skip) return;
    origin(context);
}
std::optional<ui::hud_editor::Box> preview(MinecraftUIRenderContext& context, float width, float height,
                                         ui::HudElement const& element) {
    float w = width * .4f, h = std::min(27.f, height);
    {
        std::lock_guard lock(seenMutex);
        if (seen && seen->screenW == width && seen->screenH == height) {
            w = seen->width;
            h = std::max(h, seen->height);
        }
    }
    auto box = placed(width, height, w, h, element);
    if (!box) return {};
    // Sample only; the gameplay chat is still rendered by vanilla.
    float z = zoom(element), row = 9 * z;
    int lines = std::min(3, static_cast<int>(box->h / row));
    for (int i = 0; i < lines; ++i) {
        float y = box->y + box->h - static_cast<float>(lines - i) * row;
        ui::fill(context, box->x, y, box->w, row, ui::palette::panel, .5f);
        ui::labelScaled(context, box->x + 2 * z, y, std::max(0.f, box->w - 5 * z), ui::translated("chatPosition.sample"),
                        z, ui::palette::text, ui::Align::Left, true);
    }
    context.flushText(0, std::nullopt);
    return box;
}
void start() noexcept {
    positioned_hud::start<ChatHudRender, ChatTextRender, ChatBackgroundRender>(capabilities::Id::ChatPosition,
        installed, installedText, installedSprite,
        "Chat position cannot hook the HUD components; chat stays vanilla");
}
void stop() {
    positioned_hud::stop<ChatHudRender, ChatTextRender, ChatBackgroundRender>(capabilities::Id::ChatPosition,
        installed, installedText, installedSprite, seenMutex, seen);
}
}
