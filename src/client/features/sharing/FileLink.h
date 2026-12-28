#pragma once
#include "features/sharing/FileQueue.h"
namespace lamium::sharing::files {
// Sends and receives the files of shared schematics. The session of the
// placements (SchematicSession.h) says which; client thread but for replies.
void start();
void stop();
void leave(); // Forgets everything on its way.
void frame(); // Only while the server side offers them.
void put(std::string name, std::string bytes);
void get(std::string name, std::uint32_t size);
void keepGets(std::vector<std::string> const& wanted);
float progress(std::string const& name);
std::vector<FileQueue::Ended> takeEnded();
}
