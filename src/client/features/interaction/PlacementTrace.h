#pragma once
#include <string>
class Block;
namespace lamium::interaction::placementTrace {
void start();
void stop();
#ifdef LAMIUM_PLACEMENT_TRACE
// One line among the trace's own, and a block as its name and states.
void note(std::string const& text) noexcept;
std::string blockText(Block const& block);
#endif
}
