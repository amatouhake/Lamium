#include "features/map/WaypointMarkers.h"
#include "features/camera/FreeCameraHide.h"
#include "features/camera/CameraSessions.h"
#include "features/map/WaypointSession.h"
#include "features/map/Waypoints.h"
#include "features/map/WaypointDiamondDraw.h"
#include "app/Runtime.h"
#include "ui/Localization.h"
#include "ui/Widgets.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/screen/MinecraftUIRenderContext.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/deps/renderer/MatrixStack.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <format>
#include <mutex>

namespace lamium::map::markers {
namespace {
std::mutex mutex;
std::optional<CameraView> camera; // Owned copy of the last rendered camera.
std::atomic<bool> held{false};
// The world position of the camera for the frame. setupCamera works in
// camera-relative space (its position reads 0, 0, 0), so the entity pass
// supplies it.
std::optional<Vec3> cameraWorld;
bool hooked = false;
bool logged = false;

// Runs outside the other camera hooks (FreeCamera, Zoom), so it copies the
// camera they produced.
LL_TYPE_INSTANCE_HOOK(CameraCopyHook, ll::memory::HookPriority::Highest, LevelRendererPlayer,
    &LevelRendererPlayer::setupCamera, void, mce::Camera& renderCamera, float alpha) {
    origin(renderCamera, alpha);
    try {
        if (renderCamera.viewMatrixStack->stack->empty() || renderCamera.projectionMatrixStack->stack->empty()) return;
        auto view = *renderCamera.viewMatrixStack->top()._m;
        auto projection = *renderCamera.projectionMatrixStack->top()._m;
        auto eye = *renderCamera.mPosition;
        CameraView copy;
        copy.x = eye.x;
        copy.y = eye.y;
        copy.z = eye.z;
        // The view matrix's rotation rows are the camera axes; it looks down -z.
        copy.right = {view[0][0], view[1][0], view[2][0]};
        copy.up = {view[0][1], view[1][1], view[2][1]};
        copy.forward = {-view[0][2], -view[1][2], -view[2][2]};
        copy.scaleX = projection[0][0];
        copy.scaleY = projection[1][1];
        bool finite = std::isfinite(copy.x) && std::isfinite(copy.y) && std::isfinite(copy.z)
            && std::isfinite(copy.scaleX) && std::isfinite(copy.scaleY) && copy.scaleX > 0 && copy.scaleY > 0;
        std::lock_guard lock(mutex);
        camera = finite ? std::optional(copy) : std::nullopt;
        if (finite && cameraWorld && !logged) {
            logged = true;
            Runtime::instance().self().getLogger().info(
                "Waypoint markers: camera at {:.1f} {:.1f} {:.1f} (setup {:.1f} {:.1f} {:.1f}), forward {:.2f} {:.2f} {:.2f}, scale {:.3f} x {:.3f}",
                cameraWorld->x, cameraWorld->y, cameraWorld->z, copy.x, copy.y, copy.z, copy.forward[0], copy.forward[1],
                copy.forward[2], copy.scaleX, copy.scaleY);
        }
    } catch (...) {}
}

LL_TYPE_INSTANCE_HOOK(CameraPositionHook, ll::memory::HookPriority::Normal, LevelRendererPlayer,
    &LevelRendererPlayer::$renderEntityEffects, void, BaseActorRenderContext& context) {
    origin(context);
    try {
        if (!context.mImpl) return;
        Vec3 position = context.mImpl->mCameraPosition;
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) return;
        std::lock_guard lock(mutex);
        cameraWorld = position;
    } catch (...) {}
}
bool positionHooked = false;
// One screen pixel's size one block from the eye, from the last HUD frame; 1080 pixels at 70 degrees until then.
std::atomic<double> pixelSize{2 / (1.428 * 1080)};
ui::Rgb rgb(std::uint32_t color) { return {channel(color, 0) / 255.f, channel(color, 1) / 255.f, channel(color, 2) / 255.f}; }
void cross(MinecraftUIRenderContext& context, float cx, float cy, ui::Rgb color) {
    for (int pass = 0; pass < 2; ++pass)
        for (int i = -2; i <= 2; ++i)
            for (int sign : {1, -1}) {
                float x = cx + i - .5f, y = cy + sign * i - .5f;
                if (pass == 0) ui::fill(context, x - 1, y - 1, 3, 3, ui::palette::shade, .85f);
                else ui::fill(context, x, y, 1, 1, color);
            }
}
}

std::optional<CameraView> lastCamera() {
    std::lock_guard lock(mutex);
    if (!camera || !cameraWorld) return std::nullopt;
    auto view = *camera;
    view.x = cameraWorld->x;
    view.y = cameraWorld->y;
    view.z = cameraWorld->z;
    return view;
}
std::vector<WorldMark> shown(IClientInstance& client, Settings::Map const& settings) {
    std::vector<WorldMark> marks;
    if (!settings.waypoints || !worldMarkersShown(settings.waypointsWorld, held.load())) return marks;
    if (client.getOptions().getHideHud() || camera::freeCameraHide::hudHidden()) return marks;
    auto* player = client.getLocalPlayer();
    if (!player) return marks;
    auto view = lastCamera();
    if (!view) return marks;
    auto feet = player->getFeetPos();
    bool free = CameraSessions::instance().blocksPerspective();
    double distanceX = free ? view->x : feet.x, distanceY = free ? view->y : feet.y, distanceZ = free ? view->z : feet.z;
    bool const horizontal = settings.waypointMeasure == 1;
    int dimension = static_cast<int>(player->getDimensionId());
    auto set = waypoints::current();
    for (auto const& w : set.waypoints) {
        if (!w.visible || !sideShown(set, w)) continue;
        auto at = shownPosition(w.x, w.y, w.z, w.dimension, dimension, settings.waypointsCrossScale);
        if (!at) continue;
        double distance = waypointDistance(at->x - distanceX, at->y - distanceY, at->z - distanceZ, horizontal);
        if (settings.waypointDistance > 0 && distance > settings.waypointDistance) continue;
        marks.push_back({at->x, at->y, at->z, distance, w.name, w.color, w.temporary, w.death, isShared(w)});
    }
    return marks;
}
double pixelAtUnitDistance() { return pixelSize.load(); }
void draw(MinecraftUIRenderContext& context, float width, float height, Settings::Map const& settings) {
    float pixel = context.mClient.getGuiData()->mInvGuiScale;
    if (!(pixel > 0) || !std::isfinite(pixel)) pixel = 1;
    if (auto view = lastCamera(); view && height > 0) {
        double size = 2 / (view->scaleY * (height / pixel));
        if (std::isfinite(size) && size > 0) pixelSize = size;
    }
    auto marks = shown(context.mClient, settings);
    if (marks.empty()) return;
    auto view = lastCamera();
    if (!view) return;
    struct Marker { double sx, sy, distance; std::string name; int color; bool temporary, cross, shared; };
    std::vector<Marker> shownMarkers;
    for (auto& m : marks)
        // Aim at the middle of the block above the marked one, at eye level.
        if (auto p = project(*view, m.x, m.y + 1.5, m.z, width, height, 12))
            shownMarkers.push_back({p->x, p->y, m.distance, std::move(m.name), m.color, m.temporary, m.cross, m.shared});
    // Far ones first, so nearer markers sit on top.
    std::sort(shownMarkers.begin(), shownMarkers.end(), [](Marker const& a, Marker const& b) { return a.distance > b.distance; });
    constexpr float textScale = .75f;
    auto snap = [pixel](float v) { return std::round(v / pixel) * pixel; };
    for (auto const& m : shownMarkers) {
        // Whole screen pixels, not GUI units: a unit is several pixels, and
        // rounding to it made markers jump while the player moved.
        float x = snap(static_cast<float>(m.sx)), y = snap(static_cast<float>(m.sy));
        auto const color = rgb(waypointColors[static_cast<size_t>(clampColor(m.color))]);
        if (m.shared) drawSharedHalo(context, x, y, m.cross ? smallCross : HaloShape::diamond(7), color);
        if (m.cross) cross(context, x, y, color);
        else drawWaypointDiamond(context, x, y, 7, color, {1.f, m.temporary});
        float below = y + (m.shared ? 7 : 5);
        if (nearCrosshair(m.sx, m.sy, width, height)) {
            float w = ui::textWidthScaled(context, m.name, textScale);
            ui::labelScaled(context, x - w / 2, below, w + 2, m.name, textScale, ui::palette::text, ui::Align::Left, true);
            below += 10 * textScale;
        }
        auto distance = ui::translated("waypoint.meters", static_cast<int>(std::lround(m.distance)));
        float w = ui::textWidthScaled(context, distance, textScale);
        ui::labelScaled(context, x - w / 2, below, w + 2, distance, textScale, ui::palette::dim, ui::Align::Left, true);
    }
    context.flushText(0, std::nullopt);
}
void setHidden(bool down) { held = down; }
void start() {
    if (!hooked) hooked = CameraCopyHook::hook(true) == 0;
    if (!positionHooked) positionHooked = CameraPositionHook::hook(true) == 0;
    if (!positionHooked && hooked && CameraCopyHook::unhook(true)) hooked = false;
    // Without the camera copy the world markers stay off; the rest works.
    if (!hooked) Runtime::instance().self().getLogger().warn("Waypoint world markers unavailable");
}
void stop() {
    if (hooked && CameraCopyHook::unhook(true)) hooked = false;
    if (positionHooked && CameraPositionHook::unhook(true)) positionHooked = false;
    std::lock_guard lock(mutex);
    camera.reset();
    cameraWorld.reset();
}
}
