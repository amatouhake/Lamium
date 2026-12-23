#pragma once
#include "features/information/TargetInfo.h"
#include "ui/HudEditorLayout.h"
#include <optional>
class MinecraftUIRenderContext;
namespace lamium::information::containerLook {
// "Look into containers" (L-501): while its key is held, the aimed chest's,
// barrel's or shulker box's contents in the look of its own window.
void setHeld(bool held);
bool held();
// Where it was drawn; nothing while no container is aimed at or no answer has come.
std::optional<ui::hud_editor::Box> draw(MinecraftUIRenderContext&, float width, float height, ui::HudElement const&,
                                        std::optional<ViewRay> const& ray);
// A large chest with a few items, for the layout editor; `measureOnly` places it and draws nothing.
ui::hud_editor::Box drawSample(MinecraftUIRenderContext&, float width, float height, ui::HudElement const&, bool measureOnly);
}
