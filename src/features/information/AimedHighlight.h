#pragma once
class IClientInstance;
namespace lamium::information {
// The Highlight aimed block and Highlight aimed entity actions: add the aimed
// type to its highlight list or take it off, save, and say so in a toast.
// They live with the target card, whose aim they share (L-480).
void highlightAimedBlock(IClientInstance& client);
void highlightAimedEntity(IClientInstance& client);
}
