#pragma once
#include "common/Messages.h"
class ServerPlayer;
namespace lamium::server {
// Server thread only. Changes nothing: it opens no container, so it makes no
// loot, plays no sound and moves no lid.
common::ContainerReply readContainer(ServerPlayer& player, common::ContainerRequest const& request, double reach);
}
