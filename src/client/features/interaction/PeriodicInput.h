#pragma once
#include "features/interaction/AutoClick.h"
#include <string>
class IClientInstance;
namespace lamium::interaction {
// The mode as toasts and the status line name it: "Hold", "Fast click (while held)".
std::string autoModeText(AutoMode mode, bool heldOnly);
}
// Auto Attack / Auto Use (the files keep the Periodic name of the first mode).
// The switches and modes live in Settings; this adapter follows them each
// client tick and feeds vanilla's own attack/use callbacks.
namespace lamium::interaction::periodic {
enum class Action { Attack, Use };
void start();
void stop();
// Focus loss, screen and dimension changes: forget the physical held state
// and release any synthetic press. The switches stay on. Callable from input
// events: it acts on the next input update or client tick.
void interrupt();
// World exit: switch both off.
void endSession();
// On, but gameplay input is not ours right now (menu, death, detached camera).
bool paused(IClientInstance& client);
// Replay the registered vanilla use edge for a separate bound trigger.
bool sendUseEdge(IClientInstance& client, bool down);
// The attack button as vanilla's handlers last received it, from the player
// or from Auto Attack; `press` changes with every new press (L-15).
struct ButtonState { bool held; unsigned press; };
ButtonState attackButton();
// The use button the same way; the placement restriction anchors per press (L-15).
ButtonState useButton();
// Swift mining (L-493): the client player broke a block. At the next input
// update, if the attack button is still held, one release+press pair follows,
// clearing the game's post-break cooldown (SwiftMining.h).
void swiftMined();
}
