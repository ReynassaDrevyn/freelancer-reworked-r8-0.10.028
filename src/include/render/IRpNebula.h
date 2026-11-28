#pragma once

#include "dacom.h"
#include <array>
#include <cstdint>

inline constexpr char RpNebulaInterface[] = "Reworked_IRpNebula_1";
inline constexpr char RpNebulaEffectsInterface[] = "Reworked_IRpNebula_5";
inline constexpr char RpNebulaAsteroidInterface[] = "Reworked_IRpNebula_3";
inline constexpr char RpNebulaPrewarmInterface[] = "Reworked_IRpNebula_4";

struct FRpNebulaDraw
{
    // Match the register layout of the M13 spatial reference shaders.
    std::array<float, 104 * 4> march{};
    std::array<float, 6 * 4> composite{};
    std::array<float, 4> bounds{0.f, 0.f, 1.f, 1.f}; // normalized left, top, right, bottom
};

struct FRpNebulaSurface
{
    unsigned width = 0, height = 0;
    unsigned lowWidth = 0, lowHeight = 0;
};

struct IRpNebula : IDAComponent
{
    virtual bool DACOM_API UploadNebulaNoise(unsigned extent, const std::uint32_t* bgra) = 0;
    // When false with a nonzero width, this HDR pass still needs its noise resource.
    virtual bool DACOM_API GetNebulaSurface(float scale, FRpNebulaSurface* surface) = 0;
    virtual bool DACOM_API QueueNebula(const FRpNebulaDraw* draw) = 0;
    // The effects methods are available through RpNebulaEffectsInterface.
    virtual bool DACOM_API BeginNebulaEffects(bool fadingAsteroids) = 0;
    virtual void DACOM_API EndNebulaEffects() = 0;
    // Only the asteroid mask interface exposes these methods.
    virtual void DACOM_API TrackNebulaAsteroids() = 0;
    virtual void DACOM_API SetUnfoggedAsteroids(bool unfogged) = 0;
    // One step per frame in Classic. Modern entry submits the remaining steps together.
    virtual void DACOM_API PrewarmNebula(unsigned extent, const std::uint32_t* bgra,
                                         float scale, unsigned samples, bool duringEntry) = 0;
};
