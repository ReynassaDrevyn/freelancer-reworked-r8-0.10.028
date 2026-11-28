// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#pragma once

#include <cmath>

// Private Thorn arithmetic. FUN_06f21000 and its vector helpers retain
// extended x87 values only where the retail listing omits a float store.
namespace ThornSplineMath
{
    // Three-component helpers in plain float arithmetic. Every input is read before the first
    // output is written, so a destination may alias a source.
    inline void Scale(float* Dst, const float* Src, float Factor)
    {
        const float X = Factor * Src[0];
        const float Y = Factor * Src[1];
        const float Z = Factor * Src[2];
        Dst[0] = X;
        Dst[1] = Y;
        Dst[2] = Z;
    }

    inline void Add(float* Dst, const float* A, const float* B)
    {
        const float X = A[0] + B[0];
        const float Y = A[1] + B[1];
        const float Z = A[2] + B[2];
        Dst[0] = X;
        Dst[1] = Y;
        Dst[2] = Z;
    }

    inline void SubtractVector(float* Dst, const float* A, const float* B)
    {
        const float X = A[0] - B[0];
        const float Y = A[1] - B[1];
        const float Z = A[2] - B[2];
        Dst[0] = X;
        Dst[1] = Y;
        Dst[2] = Z;
    }

    inline void Negate(float* Dst, const float* Src)
    {
        const float X = -Src[0];
        const float Y = -Src[1];
        const float Z = -Src[2];
        Dst[0] = X;
        Dst[1] = Y;
        Dst[2] = Z;
    }

    // Catmull-Rom position: 0.5 * (2 P1 + (P2 - P0) U + (2 P0 - 5 P1 + 4 P2 - P3) U^2
    //                              + (3 P1 - P0 - 3 P2 + P3) U^3).
    // The grouping below is the retail evaluation order; keep it, float sums are not associative.
    inline void CatmullRom3D(const float* P0, const float* P1, const float* P2,
                             const float* P3, float U, float* ResultVector)
    {
        const float U2 = U * U;
        const float U3 = U2 * U;
        float Result[3];
        for (int Axis = 0; Axis < 3; ++Axis)
        {
            const float V0 = P0[Axis];
            const float V1 = P1[Axis];
            const float V2 = P2[Axis];
            const float V3 = P3[Axis];
            const float Linear = (-V0 + V2) * U;
            const float Quadratic = (((V0 + V0) - 5.0f * V1) + 4.0f * V2 - V3) * U2;
            const float Cubic = (((3.0f * V1 + -V0) - 3.0f * V2) + V3) * U3;
            Result[Axis] = (2.0f * V1 + (Linear + (Quadratic + Cubic))) * 0.5f;
        }
        ResultVector[0] = Result[0];
        ResultVector[1] = Result[1];
        ResultVector[2] = Result[2];
    }

    // The sample index is unsigned.
    inline float SampleParameter(int Index, float Step)
    {
        return static_cast<float>(static_cast<unsigned int>(Index)) * Step;
    }

    inline void Lerp3D(const float* A, const float* B, float Fraction, float* ResultVector)
    {
        const float X = A[0] + (B[0] - A[0]) * Fraction;
        const float Y = A[1] + (B[1] - A[1]) * Fraction;
        const float Z = A[2] + (B[2] - A[2]) * Fraction;
        ResultVector[0] = X;
        ResultVector[1] = Y;
        ResultVector[2] = Z;
    }

    // Normalised Catmull-Rom derivative. A zero-length derivative divides by zero, as before.
    inline void CatmullRomTangent3D(const float* P0, const float* P1, const float* P2,
                                    const float* P3, float U, float* ResultVector)
    {
        const float TwoU = U + U;
        const float ThreeU2 = U * U * 3.0f;
        float Tangent[3];
        for (int Axis = 0; Axis < 3; ++Axis)
        {
            const float V0 = P0[Axis];
            const float V1 = P1[Axis];
            const float V2 = P2[Axis];
            const float V3 = P3[Axis];
            const float Quadratic = (((V0 + V0) - 5.0f * V1) + 4.0f * V2 - V3) * TwoU;
            const float Cubic = (((3.0f * V1 + -V0) - 3.0f * V2) + V3) * ThreeU2;
            Tangent[Axis] = ((-V0 + V2) + (Quadratic + Cubic)) * 0.5f;
        }
        const float Inverse =
            1.0f / std::sqrt((Tangent[0] * Tangent[0] + Tangent[1] * Tangent[1]) + Tangent[2] * Tangent[2]);
        ResultVector[0] = Inverse * Tangent[0];
        ResultVector[1] = Inverse * Tangent[1];
        ResultVector[2] = Inverse * Tangent[2];
    }
}
