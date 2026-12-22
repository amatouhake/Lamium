#include "features/schematic/BlockChanges.h"
#include "app/Runtime.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/BlockSourceListener.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/actor/BlockActor.h"
#include <atomic>

namespace lamium::schematic::changes {
namespace {
Inbox inbox;
std::atomic<bool> collecting{false};
// Which source the listener was added to: compared with the source read
// this frame, never dereferenced (AGENTS.md rule 2).
std::atomic<BlockSource*> attached{nullptr};
Trust trust;

// Every call was seen on the frame's thread (the probe, 2026-11-30); the
// inbox takes any. Brightness comes by the ten thousand a second: nothing.
struct Listener final : BlockSourceListener {
    void onSourceCreated(BlockSource&) override {}
    void onSourceDestroyed(BlockSource& source) override {
        BlockSource* was = &source;
        attached.compare_exchange_strong(was, nullptr);
    }
    void onAreaChanged(BlockSource&, BlockPos const& min, BlockPos const& max) override {
        if (!collecting) return;
        try { inbox.area({min.x, min.y, min.z, max.x, max.y, max.z}); } catch (...) {}
    }
    void onBlockChanged(BlockSource&, BlockPos const& pos, uint, Block const& block, Block const&, int, ActorBlockSyncMessage const*,
                        BlockChangedEventTarget, Actor*) override {
        if (!collecting) return;
        try { inbox.cell({pos.x, pos.y, pos.z, block.isAir()}); } catch (...) {}
    }
    void onBrightnessChanged(BlockSource&, BlockPos const&) override {}
    // A sign's text, a shulker box's opening: the block stays, its ghost's
    // marks may not.
    void onBlockEntityChanged(BlockSource&, BlockActor& entity) override {
        if (!collecting) return;
        try {
            auto const& pos = entity.getPosition();
            inbox.cell({pos.x, pos.y, pos.z, false});
        } catch (...) {}
    }
    void onEntityChanged(BlockSource&, Actor&) override {}
    void onBlockEvent(BlockSource&, int, int, int, int, int) override {}
} listener;
} // namespace

void listen(BlockSource& region) {
    // What changed while nothing was kept is for the hashing to find.
    if (!collecting.exchange(true)) hurry(std::chrono::milliseconds(2500));
    if (attached.load() == &region) return;
    // A source it was on before is left alone: whether it still lives is
    // not known, and it is not told when one is destroyed.
    attached = &region;
    try {
        region.addListener(listener);
    } catch (...) {
        attached = nullptr;
        return;
    }
    // What changed before it listened is for the hashing to find.
    hurry(std::chrono::milliseconds(2500));
    try {
        Runtime::instance().self().getLogger().info("Schematic ghosts: told of block changes by the player's block source");
    } catch (...) {}
}
bool listening() { return collecting && attached.load() != nullptr; }
void forget() {
    attached = nullptr;
    inbox.take();
}
void rest() {
    if (collecting.exchange(false)) inbox.take();
}
void quiet(BlockSource* live) {
    collecting = false;
    if (auto* on = attached.load(); on && on == live) {
        try { live->removeListener(listener); } catch (...) {}
    }
    attached = nullptr;
    inbox.take();
}
Inbox::Taken take() { return inbox.take(); }
void hurry(std::chrono::nanoseconds time) { trust.hurry(std::chrono::steady_clock::now(), time); }
bool told() { return trust.told(listening(), std::chrono::steady_clock::now()); }
} // namespace lamium::schematic::changes
