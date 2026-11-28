#pragma once

#include "server_exports.h"

#include <cstddef>

namespace pub::Reputation
{
struct FactionEmpathyRate
{
    unsigned int Group;
    float Rate;
};

// Apply the direct change followed by the supplied empathy rates in their existing order.
SERVER_API void __cdecl ApplyFactionChangeSet(int vibeHandle, float delta, unsigned int group,
                                              const FactionEmpathyRate* rates, std::size_t count);
}
