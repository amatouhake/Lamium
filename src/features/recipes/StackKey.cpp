#include "features/recipes/StackKey.h"
#include "app/Capabilities.h"
#include "app/Versions.h"
#include "features/recipes/ItemKey.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/world/item/ItemStackBase.h"
#include <atomic>
#include <functional>
#include <memory>
#include <span>

namespace lamium::recipes {
namespace {
// Published whole: keys are made on the client thread, but nothing here relies on it.
using Learned = std::map<std::string, std::vector<std::string>, std::less<>>;
std::atomic<std::shared_ptr<Learned const>> learned;
std::string snbtOf(CompoundTagVariant const& value) { return value.toSnbt(SnbtFormat::Minimize); }
}
void learnIdentityTags(std::map<std::string, std::vector<std::string>, std::less<>> tags) {
    learned.store(tags.empty() ? nullptr : std::make_shared<Learned const>(std::move(tags)));
}
StackTags stackTags(ItemStackBase const& stack) {
    StackTags out;
    if (stack.isNull() || !versionSensitiveAllowed(capabilities::Id::ItemDetails)) return out;
    auto const* user = stack.mUserData.get();
    if (!user || user->mTags.size() > 64) return out;
    for (auto const& [tag, value] : user->mTags) {
        std::string text = snbtOf(value);
        if (text.size() > maxKeyData) text = std::string(1, longValue) + std::to_string(text.size());
        out.emplace(tag, std::move(text));
    }
    return out;
}
std::string stackKey(ItemStackBase const& stack) {
    if (stack.isNull()) return {};
    std::string const name = stack.getTypeName();
    if (name.empty() || name.size() > 200) return {};
    int const aux = stack.getAuxValue();
    std::string data;
    // The name first: no other item's data is read.
    // The fixed table first; then what the creative list taught for this name.
    std::span<IdentityTag const> tags = identityTags(name);
    std::vector<IdentityTag> taught;
    auto const known = tags.empty() ? learned.load() : nullptr; // held while its strings are viewed
    if (known)
        if (auto found = known->find(name); found != known->end()) {
            for (auto const& tag : found->second) taught.push_back({tag, {}});
            tags = taught;
        }
    if (!tags.empty() && versionSensitiveAllowed(capabilities::Id::ItemDetails))
        if (auto const* user = stack.mUserData.get())
            data = identityData(tags, [&](std::string_view tag) -> std::optional<std::string> {
                auto found = user->mTags.find(tag);
                if (found == user->mTags.end()) return std::nullopt;
                return snbtOf(found->second);
            });
    if (name.size() + data.size() > 390) data.clear(); // a saved key holds 400 bytes
    return itemKey(name, aux == anyAux ? 0 : aux, data);
}
}
