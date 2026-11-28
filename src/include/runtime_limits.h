#pragma once

#include "common_exports.h"

struct RuntimeLimits
{
    float ShipDrawDistance = 20000.0f;
    float CameraFarPlane = 250000.0f;
    float ArchetypeLodCutoff = 15000.0f;
    float DefaultRadarRange = 2500.0f;
    float ContactQueryRange = 14000.0f;
    float TargetRetentionRange = 10000.0f;
    float NpcNearLifetimeRange = 2500.0f;
    float NpcVisibleLifetimeRange = 4000.0f;
    float NpcSpawnRadius = 2500.0f;
    float NpcSpawnVariation = 50.0f;
    float NpcInitialSpawnRadius = 100.0f;
    float NpcInitialSpawnVariation = 1775.0f;
    float HudSpeedDisplayMax = 999.0f;
    float HudRankDisplayMax = 10000.0f;
    float HudDistanceMetresMax = 2000.0f;
    float HudDistanceDecimalKmMax = 10000.0f;
    float HudDistanceDisplayMax = 99999.0f;
    float StandardFrameLimit = 60.0f;
    float HighFrameLimit = 200.0f;
};

inline constexpr RuntimeLimits kRetailRuntimeLimits{};
extern COMMON_API RuntimeLimits G_RuntimeLimits;

struct RuntimeLimitSpec
{
    const char* Key;
    const char* Label;
    float RuntimeLimits::*Member;
    float Minimum;
    float Maximum;
};

inline constexpr RuntimeLimitSpec kRuntimeLimitSpecs[] = {
    {"DEFAULT_SHIP_DRAW_DISTANCE", "Default ship draw distance", &RuntimeLimits::ShipDrawDistance, 5000.0f, 1.0e7f},
    {"CAMERA_FAR_PLANE", "Camera far plane", &RuntimeLimits::CameraFarPlane, 5000.0f, 1.0e7f},
    {"ARCHETYPE_LOD_CUTOFF", "Archetype LOD cutoff", &RuntimeLimits::ArchetypeLodCutoff, 1.0f, 1.0e7f},
    {"DEFAULT_RADAR_RANGE", "Default radar range", &RuntimeLimits::DefaultRadarRange, 1.0f, 1.0e7f},
    {"CONTACT_QUERY_RANGE", "Contact query range", &RuntimeLimits::ContactQueryRange, 1.0f, 1.0e7f},
    {"TARGET_RETENTION_RANGE", "Target retention range", &RuntimeLimits::TargetRetentionRange, 1.0f, 1.0e7f},
    {"NPC_NEAR_LIFETIME_RANGE", "Nearby NPC persistence range", &RuntimeLimits::NpcNearLifetimeRange, 1.0f, 1.0e7f},
    {"NPC_VISIBLE_LIFETIME_RANGE", "Visible NPC persistence range", &RuntimeLimits::NpcVisibleLifetimeRange, 1.0f, 1.0e7f},
    {"NPC_SPAWN_RADIUS", "Encounter placement radius", &RuntimeLimits::NpcSpawnRadius, 1.0f, 1.0e7f},
    {"NPC_SPAWN_RADIUS_VARIATION", "Encounter radius variation", &RuntimeLimits::NpcSpawnVariation, 0.0f, 1.0e7f},
    {"NPC_INITIAL_SPAWN_RADIUS", "Initial encounter placement radius", &RuntimeLimits::NpcInitialSpawnRadius, 1.0f, 1.0e7f},
    {"NPC_INITIAL_SPAWN_VARIATION", "Initial encounter radius variation", &RuntimeLimits::NpcInitialSpawnVariation, 0.0f, 1.0e7f},
    {"HUD_SPEED_DISPLAY_MAX", "HUD speed display maximum", &RuntimeLimits::HudSpeedDisplayMax, 1.0f, 1.0e7f},
    {"HUD_RANK_DISPLAY_MAX", "HUD rank display maximum", &RuntimeLimits::HudRankDisplayMax, 1.0f, 1.0e7f},
    {"HUD_DISTANCE_METRES_MAX", "HUD distance metre threshold", &RuntimeLimits::HudDistanceMetresMax, 1.0f, 1.0e7f},
    {"HUD_DISTANCE_DECIMAL_KM_MAX", "HUD decimal kilometre threshold", &RuntimeLimits::HudDistanceDecimalKmMax, 1.0f, 1.0e7f},
    {"HUD_DISTANCE_DISPLAY_MAX", "HUD distance display maximum", &RuntimeLimits::HudDistanceDisplayMax, 1.0f, 1.0e7f},
    {"STANDARD_FRAME_LIMIT", "Standard frame limit", &RuntimeLimits::StandardFrameLimit, 1.0f, 1000.0f},
    {"HIGH_FRAME_LIMIT", "High frame limit", &RuntimeLimits::HighFrameLimit, 1.0f, 1000.0f},
};
