// Freelancer Reworked: portable replacements for the retail x87 idioms (M15-M17).

#pragma once

#include <cmath>
#include <cstring>

// The retail float-to-integer conversion (MSVCRT ftol): truncate toward zero to a signed
// 64-bit value and keep the low 32 bits. NaN and values outside the 64-bit range give 0,
// the low half of the x87 "integer indefinite", instead of undefined behaviour.
inline int FlTruncToInt(double Value)
{
    if (!(Value > -9223372036854775808.0 && Value < 9223372036854775808.0))
        return 0;
    return static_cast<int>(static_cast<unsigned int>(static_cast<unsigned long long>(static_cast<long long>(Value))));
}

// Round to nearest, ties to even: what a bare FISTP does under the default rounding mode.
// NaN and out-of-range values give the 32-bit integer indefinite, as FISTP dword does.
inline int FlRoundToInt(double Value)
{
    if (!(Value >= -2147483648.5 && Value <= 2147483647.5))
        return static_cast<int>(0x80000000u);
    const double Rounded = std::nearbyint(Value);
    if (!(Rounded >= -2147483648.0 && Rounded <= 2147483647.0))
        return static_cast<int>(0x80000000u);
    return static_cast<int>(Rounded);
}

inline unsigned int FlFloatBits(float Value)
{
    unsigned int Bits;
    std::memcpy(&Bits, &Value, sizeof(Bits));
    return Bits;
}

inline float FlFloatFromBits(unsigned int Bits)
{
    float Value;
    std::memcpy(&Value, &Bits, sizeof(Value));
    return Value;
}
