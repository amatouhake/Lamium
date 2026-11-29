#pragma once
// L-426 probe (xmake f --block_change_probe=y): which block changes the
// client is told of through a listener on the player's block source, and on
// which thread, logged every 5 s. Nothing in Lamium acts on them yet: it
// decides whether the periodic hashing of every ghost section can become a
// slow safety net.
class BlockSource;
namespace lamium::schematic::blockprobe {
#ifdef LAMIUM_BLOCK_CHANGE_PROBE
// Once a frame with the player's block source: listens on it and reports.
void frame(BlockSource& region);
// The listener stays where it was added (whether an earlier source still
// lives is not known) and goes quiet.
void stop();
#endif
} // namespace lamium::schematic::blockprobe
