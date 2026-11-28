#pragma once
#include "common_goods.h"
// Shared by GotoBehavior and DockBehavior. Initialization remains at each owner.
struct FProximityWatcher
{
    BaseWatcher Watcher;
    float Unknown08; // near distance
    float Unknown0c; // far distance
    float Unknown10; // cruise speed multiplier
    unsigned Flags14;
    unsigned SavedFlags18;
};
