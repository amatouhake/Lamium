#pragma once
#include <cstddef>
#include <optional>
#include <vector>

namespace lamium::inspection::lockedTrades {
// Pure parts of the locked-trade tooltip (L-129).
// The trade list shows the packet's recipes grouped by tier in packet order:
// the index-th entry under a tier header is the index-th recipe of that tier.
inline std::optional<std::size_t> recipeAt(std::vector<int> const& recipeTiers, int tier, int index) {
    if (index < 0) return std::nullopt;
    int seen = 0;
    for (std::size_t i = 0; i < recipeTiers.size(); ++i)
        if (recipeTiers[i] == tier && seen++ == index) return i;
    return std::nullopt;
}
}
