#pragma once
#include <optional>
class ItemStack;
class ScreenView;
namespace lamium::inspection::lockedTrades {
// Shows every trader level in the vanilla trade screen (L-129). The client
// already receives all levels' trades; vanilla's list hides levels beyond the
// next locked one. Display only: locked rows keep vanilla's locked look and
// cannot be selected.
bool start();
void stop();
// The item under the pointer in an open trade's row, from the offer the client holds: the game shows its hover text
// without telling a slot. None elsewhere. Client thread, while the screen is drawn.
std::optional<ItemStack> openItemUnder(ScreenView const&);
}
