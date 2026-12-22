#pragma once
#include "features/recipes/ItemKey.h"
#include "features/recipes/RecipeIndex.h"
#include <map>
#include <string>
#include <vector>

class ItemStackBase;

namespace lamium::recipes {
// L-363: a game stack's key (ItemKey.h): its name, its aux where it is neither 0 nor "any", and the data that
// makes it what it is where reading item data is confirmed for this version (else none, as before). Empty for an
// empty stack or a name too long to be real. Client thread.
std::string stackKey(ItemStackBase const& stack);
// A stack's top-level user data tags as SNBT, for finding what the creative entries of one item differ in
// (`differingTags`); none where reading item data is not confirmed for this version. A value too long to be an
// identity stands as `longValue` and its length; `differingTags` leaves such a tag out.
StackTags stackTags(ItemStackBase const& stack);
// The tags by item name the creative list was found to tell entries apart by (ItemList.cpp, each time the list is
// read); `stackKey` uses them for names outside the fixed table.
void learnIdentityTags(std::map<std::string, std::vector<std::string>, std::less<>> tags);
// The table's item for a game stack, by its key: a firework rocket by its explosions, the ominous banner none.
inline Item itemOf(Index const& index, ItemStackBase const& stack) { return index.findKey(stackKey(stack)); }
}
