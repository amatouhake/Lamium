#pragma once
class IClientInstance;
namespace lamium::information {
// The Beacon range key (L-173): the aimed beacon's range becomes an ordinary
// shape, saved and listed like any other, sized by the pyramid the client
// reads; a toast says what was made or why nothing was.
void beaconRangeShape(IClientInstance& client);
}
