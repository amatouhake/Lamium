#include "features/information/PositionedHud.h"
#include "app/Versions.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/controls/TextComponent.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/VisualTree.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/player/LocalPlayer.h"

namespace lamium::information::positioned_hud {
std::optional<Frame> frame(ScreenView const& view, bool hooksReady, bool wanted, ui::HudElement const& element,
                           bool hidden, capabilities::Id capability) {
    if (!hooksReady) return std::nullopt;
    auto& runtime = Runtime::instance();
    if (!runtime.enabled() || !wanted) return std::nullopt;
    // The rendered HUD is authoritative; the screen stack can still name a
    // menu during its first returning HUD draw.
    auto* tree = view.mVisualTree.get();
    if (!tree || !std::string_view(*tree->mRootControlName).ends_with(".hud_screen")) return std::nullopt;
    auto client = ll::service::getClientInstance();
    if (!client || !client->getLocalPlayer()) return std::nullopt;
    if (!versionSensitiveAllowed(capability)) return std::nullopt;
    glm::vec2 size = *view.mSize;
    return Frame{size.x, size.y, element, hidden};
}
Ancestor ancestor(UIControl& control, bool (*matches)(std::string_view)) {
    Ancestor result;
    auto panel = control.mParent.lock();
    for (int depth = 0; panel && depth < 16; ++depth) {
        if (matches(*panel->mName)) break;
        result.clipped = result.clipped || panel->mClipsChildren;
        panel = panel->mParent.lock();
    }
    if (panel && matches(*panel->mName)) result.control = std::move(panel);
    return result;
}
Translation::~Translation() {
    if (!owner) return;
    owner->mCachedPosition = position;
    owner->mSize = size;
}
void Translation::apply(UIControl& control, Frame const& frame, ui::hud_editor::Box const& panel) {
    if (control.mCachedPositionDirty) control._setCachedPosition();
    position = *control.mCachedPosition;
    auto next = chatPosition::translated(frame.width, frame.height, panel, {position.x, position.y}, frame.element);
    if (!next) return;
    scale = chatPosition::zoom(frame.element);
    // The part's own size, not the panel's.
    size = *control.mSize;
    owner = &control;
    control.mCachedPosition = glm::vec2{next->x, next->y};
    if (scale != 1) control.mSize = size * scale;
}
void roomForText(Translation const& translation, TextComponent const& text) {
    if (!translation.owner || translation.scale == 1) return;
    UIControl& control = *translation.owner;
    ::ui::TextAlignment const alignment = text.mAlignment;
    float const side = alignment == ::ui::TextAlignment::Center ? .5f : alignment == ::ui::TextAlignment::Right ? 1.f : 0.f;
    glm::vec2 at = *control.mCachedPosition, size = *control.mSize;
    auto const span = chatPosition::labelSpan(at.x, translation.size.x, control.mMaxSize->x, translation.scale, side);
    control.mCachedPosition = glm::vec2{span.x, at.y};
    control.mSize = glm::vec2{span.width, size.y};
}
TextScale::TextScale(TextComponent& component, Translation const& translation) {
    if (!translation.owner || translation.scale == 1) return;
    owner = &component;
    font = component.mFontScaleFactor;
    line = component.mLineHeight;
    component.mFontScaleFactor = font * translation.scale;
    component.mLineHeight = line * translation.scale;
}
TextScale::~TextScale() {
    if (!owner) return;
    owner->mFontScaleFactor = font;
    owner->mLineHeight = line;
}
}
