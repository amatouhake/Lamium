#pragma once
#include "features/information/TargetInfo.h"
#include <vector>
namespace lamium::information::serverContents {
// The aimed container's contents as Lamium's server side reads them
// (docs/SERVER.md). Without the server_companion build option, or on a server
// without it, nothing is sent and no row is added.
void start();
void stop();
// Once a frame of play: introduces the client to the server side.
void frame();
// Rows for a chest, barrel or shulker box at this place; asks when needed.
void appendRows(std::vector<TargetInfo::DetailRow>& rows, int dimension, int x, int y, int z);
}
