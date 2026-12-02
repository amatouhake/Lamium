#pragma once
// L-442 research: logs the world's translucent (Blend) chunk queue the camera renders, every ten
// seconds, read only. Only active with `xmake f --blend_queue_probe=y`.
namespace lamium::schematic::blendQueueProbe {
void start();
void stop();
}
