#pragma once
#include "overlay/ShapeCollection.h"
#include <string_view>

namespace lamium::overlay {
// Versioned definition-only document. Runtime IDs and derived geometry are not
// persisted. Decoding validates the whole collection before returning it.
std::vector<ShapeDefinition> decodeShapes(std::string_view);
// The whole file: the player's own, and the shared ones (docs/SHARED-SHAPES.md) they do not show.
struct ShapeFile {
    std::vector<ShapeDefinition> shapes;
    std::vector<uint64_t> hiddenShared;
};
ShapeFile decodeShapeFile(std::string_view);
std::string encodeShapes(std::vector<ShapeDefinition> const&, std::vector<uint64_t> const& hiddenShared = {});
}
