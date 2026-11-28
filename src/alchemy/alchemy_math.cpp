// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "alchemy_math.h"

#include <cmath>
#include <float.h>

// These private numeric kernels use /O2 /Oi /fp:fast in every configuration.
// The actual MSVC output must inherit the caller's x87 control word: the three
// math instructions, FILD qword, and one FSTP dword to the final destination.
// The CRT math alternatives change precision or select SSE; unoptimized float
// assignments can reload an intermediate float and signal a denormal operand.
#pragma intrinsic(sin, cos, sqrt)

namespace AlchemyImpl
{
    __declspec(noinline) double ComputeAlchemyFpuSine(const double& Angle)
    {
        return std::sin(Angle);
    }

    __declspec(noinline) double ComputeAlchemyFpuCosine(const double& Angle)
    {
        return std::cos(Angle);
    }

    // 06243c80..06243c88: publish the raw zero after FCOS, before a waiting
    // store of its result can deliver a pending x87 exception.
    __declspec(noinline) double ComputeAlchemyFpuCosineAndClear(const double& Angle, float& ZeroOut)
    {
        const double Result = std::cos(Angle);
        volatile unsigned long* const ZeroBits = reinterpret_cast<volatile unsigned long*>(&ZeroOut);
        *ZeroBits = 0;
        return Result;
    }

    __declspec(noinline) double ComputeAlchemyFpuSquareRoot(const double& Value)
    {
        return std::sqrt(Value);
    }

    __declspec(noinline) double ComputeAlchemyFpuWideInteger(const std::int64_t& Value)
    {
        return static_cast<double>(Value);
    }

    __declspec(noinline) void StoreAlchemyFpuFloat(float& Out, const double& Value)
    {
        Out = Value;
    }

    // Truncation toward zero, as the retail _ftol.
    __declspec(noinline) std::int64_t ConvertAlchemyFpuInteger(const double& Value)
    {
        return static_cast<std::int64_t>(Value);
    }
}
