#pragma once
#include "app/CapabilityHooks.h"
#include "app/Runtime.h"
#include "features/information/ChatPosition.h"
#include <glm/vec2.hpp>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>

class ScreenView;
class TextComponent;
class UIControl;

namespace lamium::information::positioned_hud {
struct Frame { float width, height; ui::HudElement element; bool hidden = false; };
struct Seen { float width, height, screenW, screenH; };
struct Ancestor { std::shared_ptr<UIControl> control; bool clipped = false; };

// The frame scope shared by the game HUD parts: only the rendered HUD in a
// world, with every component hook present and the capability verified.
std::optional<Frame> frame(ScreenView const& view, bool hooksReady, bool wanted, ui::HudElement const& element,
                           bool hidden, capabilities::Id capability);
// The nearest ancestor matching `matches`, and whether a panel before it clips
// its children. The matching panel's own clipping is answered separately.
Ancestor ancestor(UIControl& control, bool (*matches)(std::string_view));
inline void rememberSize(std::mutex& mutex, std::optional<Seen>& seen, float width, float height, Frame const& frame) {
    std::lock_guard lock(mutex);
    seen = Seen{width, height, frame.width, frame.height};
}

// A component render occurs after native layout. Restore its cache immediately,
// without invalidating the tree or overwriting positions computed by re-layout.
class Translation {
public:
    UIControl* owner = nullptr;
    glm::vec2 position{}, size{};
    float scale = 1;
    bool skip = false;
    ~Translation();
    void apply(UIControl& control, Frame const& frame, ui::hud_editor::Box const& panel);
};
// Widens a scaled label that is as wide as its text, or the game cuts the text's
// end (chatPosition::labelSpan). For this draw only: Translation puts the
// control's place and size back.
void roomForText(Translation const& translation, TextComponent const& text);
// The element's scale applied to a text render's font and line height, restored
// after the origin call.
class TextScale {
public:
    TextScale(TextComponent& component, Translation const& translation);
    ~TextScale();
private:
    TextComponent* owner = nullptr;
    float font = 0, line = 0;
};

template<class HudHook, class TextHook, class SpriteHook>
void start(capabilities::Id capability, bool& installed, bool& installedText, bool& installedSprite, char const* warning) {
    capabilities::begin(capability);
    try {
        capabilities::attachHook<HudHook>(installed, {capability});
        capabilities::attachHook<TextHook>(installedText, {capability});
        capabilities::attachHook<SpriteHook>(installedSprite, {capability});
        capabilities::hooks(capability, installed && installedText && installedSprite);
        if (!installed || !installedText || !installedSprite) Runtime::instance().self().getLogger().warn(warning);
    } catch (...) { capabilities::hooks(capability, false); }
}
template<class HudHook, class TextHook, class SpriteHook>
void stop(capabilities::Id capability, bool& installed, bool& installedText, bool& installedSprite,
          std::mutex& seenMutex, std::optional<Seen>& seen) {
    capabilities::stop(capability);
    capabilities::detachHook<HudHook>(installed, {capability});
    capabilities::detachHook<TextHook>(installedText, {capability});
    capabilities::detachHook<SpriteHook>(installedSprite, {capability});
    std::lock_guard lock(seenMutex);
    seen.reset();
}
}
