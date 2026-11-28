#pragma once

#include "dacom.h"

inline constexpr char RpPlanetInterface[] = "Reworked_IRpPlanet_1";

struct IRpPlanet : IDAComponent
{
    virtual void DACOM_API ConfigurePlanetGraphics(bool atmosphere, bool gasBands) = 0;
    virtual bool DACOM_API UsesGasBands() const = 0;
    virtual void DACOM_API SetGasBands(bool active) = 0;
    // Zero restores the ordinary material. A positive value is the authored shell-height ratio.
    virtual void DACOM_API SetAtmosphereLayer(float shellHeight) = 0;
};
