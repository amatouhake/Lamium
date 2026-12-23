#include "features/map/Teleport.h"
#include "features/map/Minimap.h"
#include "app/Runtime.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/network/packet/CommandRequestPacket.h"
#include "mc/network/packet/CommandRequestPacketPayload.h"
#include "mc/server/commands/AutomationPlayerCommandOrigin.h"
#include "mc/server/commands/CommandContext.h"
#include "mc/server/commands/CommandOriginData.h"
#include "mc/server/commands/CommandOriginType.h"
#include "mc/server/commands/CommandPermissionLevel.h"
#include "mc/server/commands/CurrentCmdVersion.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/storage/LevelData.h"
#include <exception>
#include <format>
#include <memory>
#include <utility>

namespace lamium::map {
namespace {
void log(std::string const& text) {
    static int lines = 0;
    if (++lines > 20) return;
    try { Runtime::instance().self().getLogger().info("Map teleport: {}", text); } catch (...) {}
}
}
bool canTeleportTo(IClientInstance& client, int targetDimension) {
    auto* player = client.getLocalPlayer();
    if (!player) return false;
    auto& level = player->getLevel();
    bool cheats = level.getLevelData().mCheatsEnabled, commands = level.hasCommandsEnabled();
    int permission = static_cast<int>(player->getCommandPermissionLevel());
    auto listed = teleportListed();
    // What the world reports, once per world and list, to confirm in game.
    static std::pair<void const*, int> reported{};
    if (reported != std::pair<void const*, int>{&level, listed ? *listed : -1}) {
        reported = {&level, listed ? *listed : -1};
        log(std::format("teleport flags: cheats {} commands {} permission {} listed {}", cheats, commands, permission,
                        listed ? (*listed ? "yes" : "no") : "unknown"));
    }
    return canTeleport(listed, commands, permission, static_cast<int>(player->getDimensionId()), targetDimension);
}
std::optional<TeleportTarget> teleportTarget(IClientInstance& client, int x, int y, int z, int targetDimension) {
    if (!canTeleportTo(client, targetDimension)) return std::nullopt;
    return TeleportTarget{x, y, z};
}
// The ordinary command request a typed /tp sends; the server checks it.
bool sendTeleport(IClientInstance& client, TeleportTarget target) {
    auto* player = client.getLocalPlayer();
    if (!player) return false;
    try {
        auto command = teleportCommand(target.x, target.y, target.z);
        CommandContext context(command, std::make_unique<AutomationPlayerCommandOrigin>("", *player),
                               static_cast<int>(CurrentCmdVersion::Latest));
        CommandRequestPacketPayload payload(context, false);
        payload.mOrigin->mType = CommandOriginType::Player;
        CommandRequestPacket packet(payload);
        player->sendNetworkPacket(packet);
        return true;
    } catch (std::exception const& error) {
        log(std::format("teleport failed: {}", error.what()));
        return false;
    }
}
}
