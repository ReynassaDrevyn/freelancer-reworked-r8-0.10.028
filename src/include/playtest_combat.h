#pragma once

#include <cstdint>

namespace playtest {
constexpr uint64_t CombatWindowMs = 4000;

constexpr bool RecentCombatEvent(uint64_t now, uint64_t event) {
    return event != 0 && now >= event && now - event < CombatWindowMs;
}

constexpr bool InCombat(unsigned nearbyHostiles, uint64_t now, uint64_t shot, uint64_t damage) {
    return nearbyHostiles != 0 || RecentCombatEvent(now, shot) || RecentCombatEvent(now, damage);
}
}
