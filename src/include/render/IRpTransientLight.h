#pragma once

#include "dacom.h"

inline constexpr char RpTransientLightInterface[] = "Reworked_IRpTransientLight_1";
inline constexpr unsigned RpTransientLightCapacity = 24;

enum class RpTransientLightSource { Combat, Transit };

struct FRpTransientLight
{
    float position[3];
    float color[3]; // encoded RGB, matching the legacy world light inputs
    float range;
    float seconds;
    RpTransientLightSource source;
};

struct IRpTransientLight : IDAComponent
{
    virtual void DACOM_API ConfigureTransientLights(bool combat, bool transit) = 0;
    virtual void DACOM_API OfferTransientLight(const FRpTransientLight* light) = 0;
    virtual void DACOM_API TickTransientLights(float elapsed) = 0;
    virtual void DACOM_API ClearTransientLights() = 0;
    virtual void DACOM_API SelectTransientLights(const float* position, float objectRadius) = 0;
};
