#pragma once
#include "features/interaction/MiningSession.h"
#include "features/interaction/RestrictionRegion.h"
#include <string>
#include <utility>
class Player;
class BlockPos;
namespace lamium::interaction::breaking {
void start();
void stop();
void reset();
// Mining-session gates for the client's own player (MiningSession.cpp). The
// first block of an attack press anchors the region (L-15).
mining::Gate startGate(Player&, BlockPos const&, unsigned char face);
mining::Gate continueGate(Player&, BlockPos const&, unsigned char face);
bool allows(Player&, BlockPos const&);
// The region of the press in progress, if any.
std::optional<RestrictionRegion> region();
// The region while its faces show after the press anchored it, with their
// opacity (L-15).
std::optional<std::pair<RestrictionRegion, float>> faces();
// The shared shape key (L-15): its release steps the saved shape; held, the
// wheel steps the height instead. Each says the new value in a toast.
void cycleShape(int steps);
// The height as the toast and the status say it: by direction, a Wall's as
// its depth (heightWords).
std::string heightText(RestrictionMode mode, int height);
void stepHeight(int steps);
void shapeKeyPressed();
void shapeKeyReleased();
}
