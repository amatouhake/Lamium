#include "features/map/PlayerPositions.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/legacy/ActorUniqueID.h"
#include "mc/world/actor/player/PlayerListEntry.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/PlayerLocationReceiver.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace lamium::map {
std::vector<KnownPlayerChunk> otherPlayerChunks(LocalPlayer& self) {
    std::vector<KnownPlayerChunk> out;
    Vec3 const own = self.getPosition();
    if (!std::isfinite(own.x) || !std::isfinite(own.z)) return out;
    auto& level = self.getLevel();
    auto const selfId = self.getOrCreateUniqueID();
    auto const& dimension = self.getDimension();
    std::vector<ActorUniqueID> loadedPlayers;
    auto add = [&](double x, double z, bool locator) {
        double const dx = x - own.x, dz = z - own.z;
        out.push_back({dx * dx + dz * dz, overlay::simulated::chunkAt(x, z), locator});
    };
    for (auto* actor : level.getRuntimeActorList()) {
        if (!actor || actor == &self || !actor->hasType(ActorType::Player)) continue;
        loadedPlayers.push_back(actor->getOrCreateUniqueID());
        if (&actor->getDimension() != &dimension) continue;
        Vec3 const at = actor->getPosition();
        if (std::isfinite(at.x) && std::isfinite(at.z)) add(at.x, at.z, false);
    }
    // Loaded players are authoritative. The locator fills only players the
    // client has not loaded; it hides sneaking, hidden or absent players by
    // removing their positions.
    if (auto receiver = level.getPlayerLocationReceiver()) {
        auto const& playerList = level.getPlayerList();
        for (auto const& entry : *receiver->mCurrentPlayerLocationData) {
            ActorUniqueID const& id = entry.first;
            std::optional<Vec3> const& at = entry.second;
            if (!at || id == selfId) continue;
            if (std::find(loadedPlayers.begin(), loadedPlayers.end(), id) != loadedPlayers.end()) continue;
            auto listed = std::find_if(playerList.begin(), playerList.end(), [&](auto const& player) { return *player.second.mId == id; });
            if (listed == playerList.end()) continue;
            if (std::isfinite(at->x) && std::isfinite(at->z)) add(at->x, at->z, true);
        }
    }
    return out;
}
} // namespace lamium::map
