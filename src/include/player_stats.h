#pragma once

#include "credits.h"

// Shared by the Content producer and the client's local stats receiver. The
// header is followed by ship-kill pairs and then faction-reputation pairs.
struct FPlayerStatsBlock
{
    int TotalMissions;
    int RandomMissionsAborted;
    int RandomMissionsFailed;
    float TotalTimeSeconds;
    Credits TotalCashEarned;
    int SystemsVisited;
    int BasesVisited;
    int JumpHolesFound;
    int ShipKillCount;
    int Level;
    int ReputationCount;
    Credits Worth;
    Credits NextLevelRequirement;
};
