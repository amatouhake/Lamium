#include "features/research/WorldProbe.h"
#ifdef LAMIUM_WORLD_PROBE
#include "app/Runtime.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/TextComponent.h"
#include "mc/client/gui/controls/SpriteComponent.h"
#include "mc/client/gui/VisibilityFlag.h"
#include "mc/deps/core/resource/ResourceLocation.h"
#include "mc/client/gui/controls/VisualTree.h"
#include "mc/client/gui/screens/ScreenController.h"
#include "mc/client/gui/screens/ScreenView.h"
#include "mc/client/gui/screens/ScreenEvent.h"
#include "mc/client/gui/screens/controllers/CraftingScreenController.h"
#include "mc/client/gui/screens/ToggleChangeEventData.h"
#include "mc/client/gui/controls/UIPropertyBag.h"
#include "mc/deps/json/Value.h"
#include "mc/world/inventory/InventoryOptions.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/screens/controllers/ContainerScreenController.h"
#include "mc/client/gui/screens/controllers/BundleHelper.h"
#include "mc/world/containers/managers/controllers/AnvilContainerManagerController.h"
#include "mc/world/containers/managers/controllers/ContainerManagerController.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/deps/ecs/gamerefs_entity/EntityContext.h"
#include "mc/entity/components/AgeableComponent.h"
#include "mc/entity/components_json_legacy/BreedableComponent.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/actor/monster/EnderDragon.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/item/enchanting/Enchant.h"
#include "mc/world/item/enchanting/EnchantResult.h"
#include "mc/world/item/enchanting/EnchantUtils.h"
#include "mc/world/item/enchanting/EnchantmentInstance.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/VanillaStates.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include "mc/world/level/block/actor/ComparatorBlockActor.h"
#include "mc/world/level/block/actor/BeaconBlockActor.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/world/redstone/circuit/CircuitSystem.h"
#include "mc/world/redstone/circuit/CircuitSceneGraph.h"
#include "mc/world/redstone/circuit/components/BaseCircuitComponent.h"
#include "mc/client/renderer/ActorShaderManager.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/common/Brightness.h"
#include "mc/deps/core/math/Vec4.h"
#include <optional>
#include "mc/deps/core/math/Color.h"
#include "mc/deps/vanilla_components/ActorDataFlagComponent.h"
#include "mc/entity/components/PlayerInputRequestComponent.h"
#include "mc/input/MoveInputState.h"
#include "mc/world/actor/provider/MobGliding.h"
#include "mc/world/actor/provider/PlayerMovement.h"
#include "mc/deps/shared_types/legacy/actor/ArmorSlot.h"
#include <cmath>
#include <map>
#include "mc/world/phys/AABB.h"
#include <chrono>
#include <format>
#include <stdexcept>
#include <utility>

// What the client can read, every 5 s and bounded; nothing is written:
// L-249 the client level's chunk tick range, L-33 the age and breeding
// components of nearby actors, L-30 the Ender Dragon's part boxes, L-414 the
// redstone near the player as the client holds it.
namespace lamium::researchTrace::worldProbe {
namespace {
using Clock = std::chrono::steady_clock;
template <class... Args>
void log(std::format_string<Args...> format, Args&&... args) noexcept {
    try { Runtime::instance().self().getLogger().info("{}", std::format(format, std::forward<Args>(args)...)); }
    catch (...) {}
}
Clock::time_point last = Clock::now() - std::chrono::hours(1);
unsigned lines = 0;
bool enchantsListed = false;
// L-170, once: the enchantment registry, and what the held item accepts.
void listEnchants(LocalPlayer& player) {
    ItemStack const& held = player.getSelectedItem();
    log("probe L-170 held={} enchantSlot={:#x}", held.getTypeName(), held.mItem ? held.mItem->getEnchantSlot() : 0);
    for (auto const& enchant : Enchant::mEnchants()) {
        if (!enchant) continue;
        Enchant::Type const type = enchant->mEnchantType;
        int const most = enchant->getMaxLevel();
        EnchantmentInstance wanted;
        wanted.mEnchantType = type;
        wanted.mLevel = most;
        auto const answer = EnchantUtils::canEnchant(held, wanted, false);
        std::string conflicts;
        for (auto const& other : Enchant::mEnchants())
            if (other && other.get() != enchant.get() && !enchant->isCompatibleWith(other->mEnchantType))
                conflicts += std::format("{} ", static_cast<int>(static_cast<Enchant::Type>(other->mEnchantType)));
        ++lines;
        log("probe L-170 enchant={} id={} frequency={} maxLevel={} primary={:#x} secondary={:#x} compatibility={} "
            "disabled={} held={} conflicts={}",
            static_cast<int>(type), static_cast<HashedString const&>(enchant->mStringId).getString(),
            static_cast<int>(static_cast<Enchant::Frequency>(enchant->mFrequency)), most,
            static_cast<int>(enchant->mPrimarySlots), static_cast<int>(enchant->mSecondarySlots),
            static_cast<int>(enchant->mCompatibility), static_cast<bool>(enchant->mIsDisabled),
            static_cast<int>(static_cast<EnchantResultType>(answer.result)), conflicts);
    }
}
// L-414: within 4 blocks, each redstone part's block state, a comparator's
// block actor output and the client dimension's circuit graph strength.
void redstone(LocalPlayer& player) {
    auto& region = player.getDimensionBlockSource();
    auto& dimension = player.getDimension();
    CircuitSystem* circuit = dimension.mCircuitSystem.get();
    auto* all = circuit ? &circuit->mSceneGraph->mAllComponents : nullptr;
    ++lines;
    log("probe L-414 circuitSystem={} components={}", circuit != nullptr, all ? all->size() : 0);
    Vec3 const here = player.getPosition();
    BlockPos const base{static_cast<int>(std::floor(here.x)), static_cast<int>(std::floor(here.y)) - 1,
                        static_cast<int>(std::floor(here.z))};
    int found = 0;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -4; dx <= 4; ++dx)
            for (int dz = -4; dz <= 4; ++dz) {
                BlockPos const pos{base.x + dx, base.y + dy, base.z + dz};
                Block const& block = region.getBlock(pos);
                std::string const name{block.getTypeName()};
                bool const comparator = name.find("comparator") != std::string::npos;
                if (!comparator && name.find("redstone") == std::string::npos && name.find("repeater") == std::string::npos
                    && name.find("lever") == std::string::npos)
                    continue;
                if (++found > 16) return;
                int const signal = block.getState<int>(VanillaStates::RedstoneSignal()).value_or(-1);
                int output = -1;
                if (comparator)
                    if (auto const* actor = static_cast<BlockSource const&>(region).getBlockEntity(pos))
                        output = static_cast<ComparatorBlockActor const*>(actor)->mOutput;
                int strength = -1, oldStrength = -1;
                if (all)
                    if (auto it = all->find(pos); it != all->end() && it->second) {
                        strength = it->second->mStrength;
                        oldStrength = it->second->mOldStrength;
                    }
                ++lines;
                log("probe L-414 at={},{},{} block={} signal={} comparatorOutput={} graphStrength={} graphOld={}", pos.x, pos.y,
                    pos.z, name, signal, output, strength, oldStrength);
            }
}
// TypedStorage of a trivial type is the type itself; of others a wrapper.
template <class T>
decltype(auto) val(T const& v) {
    if constexpr (requires { v.get(); }) return v.get(); else return (v);
}
// L-449: which actor shader paths the level's renderer calls, per actor type.
std::map<std::string, unsigned> overlayCalls, setupCalls, staticCalls;
std::string hookResults;
unsigned constantsCalls = 0;
void countCall(std::map<std::string, unsigned>& calls, Actor& actor) noexcept {
    try { if (calls.size() < 64) ++calls[std::string{actor.getTypeName()}]; else ++calls["(more)"]; } catch (...) {}
}
std::string drain(std::map<std::string, unsigned>& calls) {
    std::string text;
    for (auto const& [name, count] : calls) text += std::format("{}:{} ", name, count);
    calls.clear();
    return text;
}
// L-71: glide intent, gliding flag, fall-fly ticks and the worn chest item, logged when they change.
std::string lastGlide;
unsigned glideLines = 0;
void glide(LocalPlayer& player) {
    auto request = player.getEntityContext().tryGetComponent<PlayerInputRequestComponent>();
    std::string const chest{player.getArmor(SharedTypes::Legacy::ArmorSlot::Torso).getTypeName()};
    auto line = std::format("intent={} fly={} gliding={} fallFlyTicks={} onGround={} chest={}",
        request ? static_cast<int>(val(request->mHasGlideIntent)) : -1,
        request ? static_cast<int>(val(request->mHasFlyIntent)) : -1, player.isGliding(),
        MobGliding::getFallFlyTicks(player.getEntityContext()), player.isOnGround(), chest);
    if (line == lastGlide || glideLines >= 600) return;
    lastGlide = line;
    ++glideLines;
    log("probe L-71 {}", line);
}
// L-153: the direction flags the move vector is made from and the result, logged when they change.
std::string lastMove;
unsigned moveLines = 0;
LL_STATIC_HOOK(ProbeMoveHook, ll::memory::HookPriority::Low, &PlayerMovement::calculateMoveVector, Vec2,
    MoveInputState const& state, bool flying, ActorDataFlagComponent const& data, bool water, SneakingComponent const* sneak) {
    auto move = origin(state, flying, data, water, sneak);
    try {
        auto const& flags = val(state.mFlagValues);
        auto bit = [&](MoveInputState::Flag f) { return flags.test(static_cast<size_t>(f)) ? 1 : 0; };
        Vec2 const analog = val(state.mAnalogMoveVector);
        auto line = std::format("up={} down={} left={} right={} upLeft={} upRight={} analog={:.2f},{:.2f} move={:.2f},{:.2f}",
            bit(MoveInputState::Flag::Up), bit(MoveInputState::Flag::Down), bit(MoveInputState::Flag::Left),
            bit(MoveInputState::Flag::Right), bit(MoveInputState::Flag::UpLeft), bit(MoveInputState::Flag::UpRight),
            analog.x, analog.y, move.x, move.y);
        if (line != lastMove && moveLines < 600) { lastMove = line; ++moveLines; log("probe L-153 {}", line); }
    } catch (...) {}
    return move;
}
LL_TYPE_INSTANCE_HOOK(ProbeOverlayHook, ll::memory::HookPriority::Low, ActorShaderManager,
    &ActorShaderManager::$_getOverlayColor, mce::Color, Actor& actor, float a) {
    countCall(overlayCalls, actor);
    return origin(actor, a);
}
using ActorSetup = void (ActorShaderManager::*)(ScreenContext&, BaseActorRenderContext&, Actor&, float) const;
LL_TYPE_INSTANCE_HOOK(ProbeSetupHook, ll::memory::HookPriority::Low, ActorShaderManager,
    static_cast<ActorSetup>(&ActorShaderManager::setupShaderParameters), void, ScreenContext& screen,
    BaseActorRenderContext& context, Actor& actor, float a) {
    countCall(setupCalls, actor);
    origin(screen, context, actor, a);
}
using SetupA = void (*)(ScreenContext&, BaseActorRenderContext&, Actor&, mce::Color const&, float, Vec4 const&);
LL_STATIC_HOOK(ProbeSetupA, ll::memory::HookPriority::Low, static_cast<SetupA>(&ActorShaderManager::setupShaderParameters), void,
    ScreenContext& s, BaseActorRenderContext& c, Actor& actor, mce::Color const& o, float f, Vec4 const& uv) {
    countCall(staticCalls, actor); origin(s, c, actor, o, f, uv);
}
using SetupD = void (*)(ScreenContext&, BaseActorRenderContext&, Actor&, mce::Color const&, mce::Color const&,
    mce::Color const&, Vec4 const&, float, float, bool);
LL_STATIC_HOOK(ProbeSetupD, ll::memory::HookPriority::Low, static_cast<SetupD>(&ActorShaderManager::setupShaderParameters), void,
    ScreenContext& s, BaseActorRenderContext& c, Actor& actor, mce::Color const& o, mce::Color const& t, mce::Color const& t2,
    Vec4 const& uv, float br, float f, bool enchanted) {
    countCall(staticCalls, actor); origin(s, c, actor, o, t, t2, uv, br, f, enchanted);
}
// L-173: a nearby beacon's pyramid level as the client's block actor holds it.
void beacons(LocalPlayer& player) {
    auto const& region = static_cast<BlockSource const&>(player.getDimensionBlockSource());
    Vec3 const here = player.getPosition();
    BlockPos const base{static_cast<int>(std::floor(here.x)), static_cast<int>(std::floor(here.y)) - 1,
                        static_cast<int>(std::floor(here.z))};
    for (int dy = -4; dy <= 2; ++dy)
        for (int dx = -6; dx <= 6; ++dx)
            for (int dz = -6; dz <= 6; ++dz) {
                BlockPos const pos{base.x + dx, base.y + dy, base.z + dz};
                if (region.getBlock(pos).getTypeName() != "minecraft:beacon") continue;
                auto const* actor = region.getBlockEntity(pos);
                ++lines;
                if (!actor) { log("probe L-173 beacon at={},{},{} actor=null", pos.x, pos.y, pos.z); continue; }
                auto const& beacon = *static_cast<BeaconBlockActor const*>(actor);
                log("probe L-173 beacon at={},{},{} levels={} levelsSet={}", pos.x, pos.y, pos.z, val(beacon.mNumLevels),
                    val(beacon.mNumLevelsSet));
            }
}
void probe(LocalPlayer& player) {
    try { glide(player); } catch (...) {}
    if (Clock::now() - last < std::chrono::seconds(5) || lines >= 4000) return;
    last = Clock::now();
    if (!enchantsListed) { enchantsListed = true; listEnchants(player); }
    redstone(player);
    beacons(player);
    ++lines;
    log("probe L-449 hooks={} overlayColor=[{}] setup=[{}] static=[{}]", hookResults, drain(overlayCalls), drain(setupCalls), drain(staticCalls));
    auto& level = player.getLevel();
    ++lines;
    log("probe L-249 chunkTickRange={} dimension={}", level.getChunkTickRange(), static_cast<int>(player.getDimensionId()));
    Vec3 const here = player.getPosition();
    int listed = 0;
    for (auto* actor : level.getRuntimeActorList()) {
        if (!actor || actor == &player) continue;
        Vec3 const at = actor->getPosition();
        float const dx = at.x - here.x, dy = at.y - here.y, dz = at.z - here.z;
        bool const dragon = actor->getTypeName() == "minecraft:ender_dragon";
        // Fish and dropped items crowd out the actors worth reading.
        auto age = actor->getEntityContext().tryGetComponent<AgeableComponent>();
        auto breed = actor->getEntityContext().tryGetComponent<BreedableComponent>();
        bool const plain = !dragon && !actor->isBaby() && !age && !breed;
        if (!dragon && (dx * dx + dy * dy + dz * dz > 24 * 24 || (plain && listed >= 4))) continue;
        if (plain) ++listed;
        ++lines;
        log("probe L-33 highlighted={} actor={} baby={} ageable={} age={} breedable={} loveTimer={} breedCooldown={}",
            static_cast<bool>(val(actor->mHighlightedThisFrame)), actor->getTypeName(), actor->isBaby(), static_cast<bool>(age), age ? static_cast<int>(age->mAge) : 0,
            static_cast<bool>(breed), breed ? static_cast<int>(breed->mLoveTimer) : 0,
            breed ? static_cast<int>(breed->mBreedCooldown) : 0);
        if (!dragon) continue;
        auto& parts = static_cast<EnderDragon&>(*actor);
        std::pair<char const*, AABB*> const boxes[]{{"head", parts.mHead}, {"neck", parts.mNeck}, {"body", parts.mBody},
            {"tail1", parts.mTail1}, {"tail2", parts.mTail2}, {"tail3", parts.mTail3}, {"wing1", parts.mWing1},
            {"wing2", parts.mWing2}};
        auto const& whole = actor->getAABB();
        ++lines;
        log("probe L-30 dragon pos={:.1f},{:.1f},{:.1f} aabb={:.1f},{:.1f},{:.1f}..{:.1f},{:.1f},{:.1f}", at.x, at.y, at.z,
            whole.min.x, whole.min.y, whole.min.z, whole.max.x, whole.max.y, whole.max.z);
        for (auto const& [name, box] : boxes) {
            ++lines;
            if (!box) { log("probe L-30 part={} null", name); continue; }
            log("probe L-30 part={} {:.1f},{:.1f},{:.1f}..{:.1f},{:.1f},{:.1f}", name,
                box->min.x, box->min.y, box->min.z, box->max.x, box->max.y, box->max.z);
        }
    }
}
LL_TYPE_INSTANCE_HOOK(ProbeHook, ll::memory::HookPriority::Low, LevelRendererPlayer,
    &LevelRendererPlayer::getFov, float, float alpha, bool variable) {
    float result = origin(alpha, variable);
    try {
        if (auto* player = static_cast<IClientInstance&>(mClientInstance).getLocalPlayer()) probe(*player);
    } catch (...) {}
    return result;
}
// L-170: the anvil screen's name, its controls' boxes (once per opening),
// and once a second the game's own cost and what the slots hold.
ll::event::ListenerPtr screenListener;
Clock::time_point lastScreen = Clock::now() - std::chrono::hours(1);
void const* treeOf = nullptr;
unsigned screenLines = 0;
int ticksHere = 0;
float viewWidth = 0;
// Only the larger boxes narrower than the screen: the window and its parts.
void boxes(UIControl const& control, int depth) {
    if (depth > 16 || screenLines >= 400) return;
    if ((static_cast<int>(control.mVisible) & 1) == 0) return;
    glm::vec2 const at = *control.mCachedPosition, size = *control.mSize;
    if (size.x >= 60 && size.y >= 12 && size.x < viewWidth - 1) {
        ++screenLines;
        log("probe L-170 control depth={} name={} at={:.0f},{:.0f} size={:.0f}x{:.0f}", depth, *control.mName, at.x, at.y,
            size.x, size.y);
    }
    for (auto const& child : *control.mChildren)
        if (child) boxes(*child, depth + 1);
}
void anvilScreen(ll::event::AfterUIRenderEvent& event) {
    auto& view = event.screenView();
    if (!view.mHasFocus || !view.mController || !view.mController->_isContainerScreen() || screenLines >= 400) return;
    std::string const name = view.getScreenName();
    if (name.find("anvil") == std::string::npos) { treeOf = nullptr; return; }
    auto& screen = static_cast<ContainerScreenController&>(*view.mController);
    auto manager = screen.mContainerManagerController;
    if (!manager) return;
    if (treeOf != &view) {
        treeOf = &view;
        ticksHere = 0;
        glm::vec2 const size = *view.mSize;
        viewWidth = size.x;
        ++screenLines;
        log("probe L-170 screen={} view={:.0f}x{:.0f} containerType={}", name, size.x, size.y,
            static_cast<int>(manager->getContainerType()));
    }
    if (Clock::now() - lastScreen < std::chrono::seconds(1)) return;
    lastScreen = Clock::now();
    // The first frames are not laid out yet.
    if (++ticksHere == 2)
        if (auto* tree = view.mVisualTree.get(); tree && tree->mRootControl) boxes(*tree->mRootControl.get(), 0);
    std::string held;
    size_t visited = 0;
    for (auto const& [collection, container] : manager->mContainers.get()) {
        if (++visited > 32) break;
        if (!container) continue;
        int const size = manager->getContainerSize(collection);
        if (size > 4) { held += std::format(" {}[{}]", collection, size); continue; }
        for (int i = 0; i < size; ++i) {
            auto const& item = manager->getItemStack(collection, i);
            held += item.isNull() ? std::format(" {}[{}]=empty", collection, i)
                                  : std::format(" {}[{}]={} repairCost={}", collection, i, item.getTypeName(),
                                        item.getBaseRepairCost());
        }
    }
    ++screenLines;
    log("probe L-170 anvil cost={}{}", static_cast<int>(static_cast<AnvilContainerManagerController&>(*manager).mCost), held);
}
// L-448: the bundle tooltip's state while the pointer and the wheel move: the
// selected index, the hovered slot and the cached layout (shown, hidden, the
// shown order's container indices), logged when any of it changes.
std::string lastBundle;
unsigned bundleLines = 0;
bool bundleHidePhase() { return std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count() / 3 % 2 == 1; }
void bundleScreen(ll::event::AfterUIRenderEvent& event) {
    auto& view = event.screenView();
    if (bundleLines >= 600 || !view.mController || !view.mController->_isContainerScreen()) return;
    auto& screen = static_cast<ContainerScreenController&>(*view.mController);
    auto const& active = val(val(screen.mBundleHelper).mActiveBundleData);
    auto const& slot = val(active.mSlotData);
    auto const selected = val(active.mSelectedCollectionIndex);
    std::string line = std::format("state={} minimized={} selected={} slot={}[{}]", static_cast<int>(val(active.mBundleState)),
        val(active.mMinimizedTooltip), selected ? std::to_string(*selected) : std::string{"none"}, val(slot.mCollectionName),
        val(slot.mCollectionIndex));
    if (auto const& layout = val(active.mCachedBundleTooltipLayoutData)) {
        line += std::format(" layout rows={} cols={} shown={} hidden={} hiddenItems={} order=", val(layout->numRows),
            val(layout->numCols), val(layout->numShownItemStacks), val(layout->numHiddenItemStacks), val(layout->hiddenItemsCount));
        auto const& map = val(layout->itemOrderToContainerIndexMap);
        auto const& keys = map.keys();
        auto const& values = map.values();
        for (size_t i = 0; i < keys.size() && i < values.size() && i < 64; ++i) line += std::format("{}:{},", keys[i], values[i]);
    } else {
        line += " layout=none";
    }
    if (auto manager = screen.mContainerManagerController; manager && !val(slot.mCollectionName).empty()) {
        auto const& bundle = manager->getItemStack(val(slot.mCollectionName), val(slot.mCollectionIndex));
        if (!bundle.isNull()) {
            int filled = 0;
            for (int i = 0; i < 64; ++i)
                if (!BundleHelper::getItemStackFromBundle(screen, bundle, i).isNull()) ++filled;
            line += std::format(" item={} stacks={}", bundle.getTypeName(), filled);
        }
    }
    if (val(active.mBundleState) == ActiveBundleData::BundleState::Hovered) line += std::format(" hidden={}", bundleHidePhase());
    if (line == lastBundle) return;
    lastBundle = line;
    ++bundleLines;
    log("probe L-448 {}", line);
}
// L-448 round 2: the bundle panel's controls (visible ones, relative to the panel), and the texts and sprites its
// parts drew this frame, logged when they change: what the game draws for the chosen cell and the name line.
bool underPanel(UIControl& control) {
    std::shared_ptr<UIControl> at = control.mParent.lock();
    if (*control.mName == "bundle_cursor_tooltip") return true;
    for (int depth = 0; at && depth < 14; ++depth, at = at->mParent.lock())
        if (*at->mName == "bundle_cursor_tooltip") return true;
    return false;
}
std::string panelDrawn, lastPanelDrawn, lastPanelTree;
unsigned panelLines = 0;
glm::vec2 panelAt{};
void panelTree(UIControl const& control, int depth, std::string& out) {
    if (depth > 10 || out.size() > 6000 || (static_cast<int>(control.mVisible) & 1) == 0) return;
    glm::vec2 const at = *control.mCachedPosition - panelAt, size = *control.mSize;
    out += std::format(" | {}{} {:.0f},{:.0f} {:.0f}x{:.0f} a={:.2f}", std::string(static_cast<size_t>(depth), '.'), *control.mName, at.x, at.y,
        size.x, size.y, static_cast<float>(control.mAlpha));
    for (auto const& child : *control.mChildren)
        if (child) panelTree(*child, depth + 1, out);
}
void bundlePanel(ll::event::AfterUIRenderEvent& event) {
    auto& view = event.screenView();
    if (panelLines >= 400 || !view.mVisualTree) return;
    auto panel = view.mVisualTree->getControlByName("bundle_cursor_tooltip", true);
    std::string drawn = std::exchange(panelDrawn, {});
    if (!panel || (static_cast<int>(panel->mVisible) & 1) == 0) return;
    panelAt = *panel->mCachedPosition;
    std::string tree;
    panelTree(*panel, 0, tree);
    if (tree != lastPanelTree) {
        lastPanelTree = tree;
        ++panelLines;
        log("probe L-448 panel at={:.0f},{:.0f} hidden={} tree{}", panelAt.x, panelAt.y, bundleHidePhase(), tree);
    }
    if (!drawn.empty() && drawn != lastPanelDrawn) {
        lastPanelDrawn = drawn;
        ++panelLines;
        log("probe L-448 panel drew{}", drawn);
    }
}
LL_TYPE_INSTANCE_HOOK(ProbePanelText, ll::memory::HookPriority::Normal, TextComponent, &TextComponent::$render, void,
    UIRenderContext& context) {
    try {
        UIControl& owner = mOwner;
        if (panelDrawn.size() < 4000 && underPanel(owner))
            panelDrawn += std::format(" | text {} '{}' {:.0f},{:.0f}", *owner.mName, *mLabel, owner.mCachedPosition->x - panelAt.x,
                owner.mCachedPosition->y - panelAt.y);
    } catch (...) {}
    origin(context);
}
LL_TYPE_INSTANCE_HOOK(ProbePanelSprite, ll::memory::HookPriority::Normal, SpriteComponent, &SpriteComponent::render, void,
    UIRenderContext& context) {
    try {
        UIControl& owner = mOwner;
        if (panelDrawn.size() < 4000 && underPanel(owner))
            panelDrawn += std::format(" | sprite {} {} {:.0f},{:.0f} {:.0f}x{:.0f}", *owner.mName, mResourceLocation->mPath->value,
                owner.mCachedPosition->x - panelAt.x, owner.mCachedPosition->y - panelAt.y, owner.mSize->x, owner.mSize->y);
    } catch (...) {}
    origin(context);
}
// Every other 3 s the panel is invisible for the screen's draw and restored right after, as FreeCamera hides the
// hotbar (L-191): whether it goes, and whether the wheel still chooses while it is gone.
LL_TYPE_INSTANCE_HOOK(ProbeBundleHide, ll::memory::HookPriority::Normal, ScreenView, &ScreenView::render, void,
    UIRenderContext& context) {
    std::shared_ptr<UIControl> panel;
    auto was = ::ui::VisibilityFlag::None;
    try {
        if (bundleHidePhase() && mVisualTree)
            if ((panel = mVisualTree->getControlByName("bundle_cursor_tooltip", true))) {
                was = static_cast<::ui::VisibilityFlag>(panel->mVisible);
                panel->mVisible = ::ui::VisibilityFlag::None;
            }
    } catch (...) { panel.reset(); }
    struct Restore {
        std::shared_ptr<UIControl>& panel;
        ::ui::VisibilityFlag was;
        ~Restore() { if (panel) panel->mVisible = was; }
    } restore{panel, was};
    origin(context);
}
// L-368: the game's recipe book toggle on the inventory screen, before and
// after the game handles it. The controller is kept as an identity only.
void const* inventoryController = nullptr;
void const* bookViewOf = nullptr;
unsigned bookLines = 0;
// Per inventory screen: the first press of the book's toggle is swallowed
// (step 1), about a second later Lamium calls the game's handler itself
// (step 2), later presses pass.
int bookStep = 0;
std::chrono::steady_clock::time_point bookSwallowed;
std::string layoutText(ScreenController& self) {
    std::string text;
    if (&self == inventoryController) {
        auto& crafting = static_cast<CraftingScreenController&>(self);
        text += std::format("layout={} saved={}", static_cast<int>(crafting.mLayout), static_cast<int>(crafting.mSavedLayout));
    }
    if (auto client = ll::service::getClientInstance())
        if (auto* player = client->getLocalPlayer()) {
            InventoryOptions const& options = player->mInventoryOptions;
            text += std::format(" options inv={} craft={} left={} right={} filtering={}", static_cast<int>(options.mLayoutInv),
                static_cast<int>(options.mLayoutCraft), static_cast<int>(options.mLeftInventoryTab),
                static_cast<int>(options.mRightInventoryTab), static_cast<bool>(options.mFiltering));
        }
    return text;
}
void bookScreen(ll::event::AfterUIRenderEvent& event) {
    auto& view = event.screenView();
    if (!view.mHasFocus || !view.mController) return;
    std::string const name = view.getScreenName();
    if (name.find("inventory") == std::string::npos && name.find("crafting") == std::string::npos) return;
    inventoryController = &*view.mController;
    if (bookViewOf == &view || bookLines >= 300) return;
    bookViewOf = &view;
    bookStep = 0;
    ++bookLines;
    log("probe L-368 screen={} handlers(layout_toggle)={} {}", name,
        view.mController->mToggleChangeEventCallbackMap->count(552703756u), layoutText(*view.mController));
}
LL_TYPE_INSTANCE_HOOK(ProbeBookHook, ll::memory::HookPriority::Normal, ScreenController, &ScreenController::$handleEvent,
    ::ui::ViewRequest, ScreenEvent& event) {
    bool traced = false;
    try {
        if (bookLines < 300 && event.type == ScreenEventType::ToggleChangeEvent) {
            traced = true;
            ++bookLines;
            auto const& toggle = event.data->toggle.get();
            log("probe L-368 toggle id={} index={} state={} clicked={} inventory={} handlers={} {}", static_cast<unsigned>(toggle.id),
                static_cast<int>(toggle.index), static_cast<bool>(toggle.state), static_cast<bool>(toggle.toggledByButtonClick),
                this == inventoryController, mToggleChangeEventCallbackMap->count(toggle.id), layoutText(*this));
        } else if (bookLines < 300 && event.type == ScreenEventType::ButtonEvent && this == inventoryController) {
            auto const& button = event.data->button.get();
            traced = true;
            ++bookLines;
            log("probe L-368 button id={} state={} {}", static_cast<unsigned>(button.id), static_cast<int>(button.state),
                layoutText(*this));
        }
        if (traced && bookStep == 0 && this == inventoryController && event.type == ScreenEventType::ToggleChangeEvent
            && event.data->toggle.get().id == 552703756u) {
            bookStep = 1;
            bookSwallowed = std::chrono::steady_clock::now();
            log("probe L-368 swallowed {}", layoutText(*this));
            return ::ui::ViewRequest::ConsumeEvent;
        }
        if (bookStep == 1 && this == inventoryController
            && std::chrono::steady_clock::now() - bookSwallowed > std::chrono::milliseconds(1500)) {
            bookStep = 2;
            auto& crafting = static_cast<CraftingScreenController&>(static_cast<ScreenController&>(*this));
            int const index = static_cast<int>(crafting.mLayout) == 2 ? 1 : 2;
            auto found = mToggleChangeEventCallbackMap->find(552703756u);
            if (found != mToggleChangeEventCallbackMap->end() && !found->second.empty()) {
                UIPropertyBag bag;
                ToggleChangeEventData data{};
                data.id = 552703756u;
                data.index = index;
                data.state = true;
                data.toggledByButtonClick = true;
                data.properties = &bag;
                log("probe L-368 call index={} before {}", index, layoutText(*this));
                auto request = found->second.front()(data);
                log("probe L-368 call result={} after {}", static_cast<int>(request), layoutText(*this));
            }
        }
    } catch (...) {}
    auto result = origin(event);
    if (traced) try { log("probe L-368 after result={} {}", static_cast<int>(result), layoutText(*this)); } catch (...) {}
    return result;
}
bool installed = false;
}
void start() {
    installed = ProbeHook::hook(true) == 0;
    hookResults = std::format("book:{} move:{} overlay:{} setup:{} a:{} d:{} ", ProbeBookHook::hook(true), ProbeMoveHook::hook(true),
        ProbeOverlayHook::hook(true), ProbeSetupHook::hook(true), ProbeSetupA::hook(true),
        ProbeSetupD::hook(true));
    hookResults += std::format("panel:{}{}{} ", ProbePanelText::hook(true), ProbePanelSprite::hook(true), ProbeBundleHide::hook(true));
    if (!installed) throw std::runtime_error("Could not install the world probe");
    screenListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::AfterUIRenderEvent>(
        [](auto& event) {
            try { anvilScreen(event); } catch (...) {}
            try { bundleScreen(event); } catch (...) {}
            try { bundlePanel(event); } catch (...) {}
            try { bookScreen(event); } catch (...) {}
        });
    Runtime::instance().self().getLogger().warn("World probe enabled (L-249, L-33, L-30, L-71, L-153, L-173, L-368, L-414, L-448, L-449; read only but the bundle panel, hidden every other 3 s)");
}
void stop() {
    if (screenListener) { ll::event::EventBus::getInstance().removeListener(screenListener); screenListener.reset(); }
    ProbeMoveHook::unhook(true);
    ProbeBookHook::unhook(true);
    ProbeOverlayHook::unhook(true);
    ProbeSetupHook::unhook(true);
    ProbeSetupA::unhook(true); ProbeSetupD::unhook(true);
    ProbePanelText::unhook(true); ProbePanelSprite::unhook(true); ProbeBundleHide::unhook(true);
    if (installed && ProbeHook::unhook(true)) installed = false;
}
}
#else
namespace lamium::researchTrace::worldProbe { void start() {} void stop() {} }
#endif
