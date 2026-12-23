#pragma once
// L-299 research: makes a deliberate client-only hotbar swap (F8 arms a swap of the held slot with the next
// one, F9 of the two slots right of the held one, for the next item use in the air) and logs the inventory
// traffic and lasting client/server slot differences around it. Read only apart from that swap. Only active with `xmake f --desync_probe=y`.
namespace lamium::inventory::game::desyncProbe {
void start();
void stop();
}
