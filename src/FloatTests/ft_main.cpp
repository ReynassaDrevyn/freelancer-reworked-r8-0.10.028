// Freelancer Reworked: float-switch checks -- driver, trigonometry, spline helpers, math engine.

#include "ft_emit.h"

#include <cfloat>
#include <cstdio>
#include <cstring>

#include "x87_trig.h"
#include "../Thorn/SplineMath.h"

// The math engine is a file-local class; pull the file in so the checks can reach it.
#define DllMain X86MathDllMain
#include "../x86math/x86math.cpp"
#undef DllMain

void FtRunParamCurve();
void FtRunSplinePath();
void FtRunScene();
void FtRunThornLua();
extern "C" void FtRunLuaVm(void);

namespace
{
    FILE* G_Out = nullptr;
    unsigned int G_State = 0x2545F491u;
}

extern "C" void FtGroup(const char* Name)
{
    std::fprintf(G_Out, "G %s\n", Name);
    G_State = 0x2545F491u; // every group starts from the same sequence
}

extern "C" void FtF(float Value)
{
    unsigned int Bits;
    std::memcpy(&Bits, &Value, sizeof(Bits));
    std::fprintf(G_Out, "f %08x\n", Bits);
}

extern "C" void FtD(double Value)
{
    unsigned long long Bits;
    std::memcpy(&Bits, &Value, sizeof(Bits));
    std::fprintf(G_Out, "d %016llx\n", Bits);
}

extern "C" void FtI(long long Value)
{
    std::fprintf(G_Out, "i %lld\n", Value);
}

extern "C" unsigned int FtNext(void)
{
    G_State ^= G_State << 13;
    G_State ^= G_State >> 17;
    G_State ^= G_State << 5;
    return G_State;
}

extern "C" float FtDyadic(int Range, int Shift)
{
    const int Value = static_cast<int>(FtNext() % static_cast<unsigned int>(2 * Range + 1)) - Range;
    return static_cast<float>(Value) / static_cast<float>(1 << Shift);
}

extern "C" float FtUnit(void) { return FtDyadic(65536, 16); }

extern "C" float FtFraction(void)
{
    return static_cast<float>(static_cast<int>(FtNext() % 1025u)) / 1024.0f;
}

namespace
{
    void EmitFloats(const float* Values, int Count)
    {
        for (int Index = 0; Index < Count; ++Index)
            FtF(Values[Index]);
    }

    void RandomFloats(float* Values, int Count, int Range, int Shift)
    {
        for (int Index = 0; Index < Count; ++Index)
            Values[Index] = FtDyadic(Range, Shift);
    }

    void TestTrig()
    {
        FtGroup("trig.sin_cos");
        for (int Index = 0; Index < 1500; ++Index)
        {
            const double Angle = FtDyadic(1 << 20, 16); // [-16, 16]
            FtD(X87Sin(Angle));
            FtF(X87SinF(Angle));
            FtD(X87Cos(Angle));
            FtF(X87CosF(Angle));
        }
        FtGroup("trig.sin_cos_large");
        for (int Index = 0; Index < 500; ++Index)
        {
            const double Angle = FtDyadic(1 << 22, 8); // [-16384, 16384]
            FtD(X87Sin(Angle));
            FtD(X87Cos(Angle));
        }
        FtGroup("trig.tan");
        for (int Index = 0; Index < 1000; ++Index)
        {
            const double Angle = FtDyadic(98304, 16); // [-1.5, 1.5]
            FtD(X87Tan(Angle));
            FtF(X87TanF(Angle));
        }
        FtGroup("trig.atan");
        for (int Index = 0; Index < 1000; ++Index)
        {
            const double X = FtDyadic(1 << 22, 12);
            const double Y = FtDyadic(1 << 22, 12);
            FtD(X87Atan(X));
            FtF(X87AtanF(X));
            FtD(X87Atan2(Y, X));
            FtF(X87Atan2F(Y, X));
        }
    }

    void TestSplineMath()
    {
        using namespace ThornSplineMath;
        FtGroup("splinemath.vector_ops");
        for (int Index = 0; Index < 300; ++Index)
        {
            float A[3], B[3], R[3];
            RandomFloats(A, 3, 1 << 20, 10);
            RandomFloats(B, 3, 1 << 20, 10);
            const float Factor = FtDyadic(1 << 14, 10);
            Scale(R, A, Factor);
            EmitFloats(R, 3);
            Add(R, A, B);
            EmitFloats(R, 3);
            SubtractVector(R, A, B);
            EmitFloats(R, 3);
            Negate(R, A);
            EmitFloats(R, 3);
            FtF(SampleParameter(static_cast<int>(FtNext() % 4096u), FtFraction()));
        }
        FtGroup("splinemath.catmull_rom");
        for (int Index = 0; Index < 1500; ++Index)
        {
            float P[4][3], R[3];
            for (int Point = 0; Point < 4; ++Point)
                RandomFloats(P[Point], 3, 1 << 20, 10); // [-1024, 1024]
            const float U = FtFraction();
            CatmullRom3D(P[0], P[1], P[2], P[3], U, R);
            EmitFloats(R, 3);
            Lerp3D(P[1], P[2], U, R);
            EmitFloats(R, 3);
        }
        FtGroup("splinemath.catmull_rom_tangent");
        for (int Index = 0; Index < 1500; ++Index)
        {
            float P[4][3], R[3];
            for (int Point = 0; Point < 4; ++Point)
                RandomFloats(P[Point], 3, 1 << 20, 10);
            CatmullRomTangent3D(P[0], P[1], P[2], P[3], FtFraction(), R);
            EmitFloats(R, 3);
        }
    }

    void RandomMatrix(FMatrix& M) { RandomFloats(&M.D[0][0], 9, 1 << 18, 16); } // [-4, 4]

    void RandomTransform(FTransform& X)
    {
        RandomMatrix(X.Rotation);
        RandomFloats(&X.Translation.X, 3, 1 << 20, 8);
    }

    void RandomQuat(FQuaternion& Q)
    {
        do
        {
            RandomFloats(&Q.W, 4, 65536, 16);
        } while (Q.W == 0.0f && Q.X == 0.0f && Q.Y == 0.0f && Q.Z == 0.0f);
    }

    // Exact rotations: a signed permutation matrix with determinant +1.
    void SignedPermutation(FMatrix& M, unsigned int Pick)
    {
        static const int Perm[6][3] = {{0, 1, 2}, {1, 2, 0}, {2, 0, 1}, {0, 2, 1}, {2, 1, 0}, {1, 0, 2}};
        const int Which = static_cast<int>(Pick % 6u);
        const bool bOdd = Which >= 3;
        float Sign[3] = {(Pick & 8u) ? -1.0f : 1.0f, (Pick & 16u) ? -1.0f : 1.0f, 1.0f};
        Sign[2] = (Sign[0] * Sign[1] < 0.0f) != bOdd ? -1.0f : 1.0f;
        std::memset(&M, 0, sizeof(M));
        for (int Row = 0; Row < 3; ++Row)
            M.D[Row][Perm[Which][Row]] = Sign[Row];
    }

    void TestMathEngine()
    {
        X86MathDllMain(nullptr, DLL_PROCESS_ATTACH, nullptr);
        I3DMathEngine* Math = G_Engine;

        FtGroup("x86math.matrix");
        for (int Index = 0; Index < 400; ++Index)
        {
            FMatrix A, B, D;
            RandomMatrix(A);
            RandomMatrix(B);
            FtF(Math->Det(A));
            FtI(Math->Inverse(D, A));
            EmitFloats(&D.D[0][0], 9);
            Math->Scale(D, A, FtDyadic(1 << 12, 8));
            EmitFloats(&D.D[0][0], 9);
            Math->MulMatrix(D, A, B);
            EmitFloats(&D.D[0][0], 9);
            Math->MulMatrix(A, A, B); // aliased destination
            EmitFloats(&A.D[0][0], 9);
        }

        FtGroup("x86math.transform");
        for (int Index = 0; Index < 400; ++Index)
        {
            FTransform X, Y, D;
            FVector V, R;
            RandomTransform(X);
            RandomTransform(Y);
            RandomFloats(&V.X, 3, 1 << 20, 8);
            Math->MulTransform(D, X, Y);
            EmitFloats(&D.Rotation.D[0][0], 12);
            Math->TransformXform(R, X, V);
            EmitFloats(&R.X, 3);
            Math->TransformMatrix(R, X.Rotation, V);
            EmitFloats(&R.X, 3);
            Math->Rotate(R, X, V);
            EmitFloats(&R.X, 3);
            Math->InverseRotate(R, X, V);
            EmitFloats(&R.X, 3);
            Math->TransposeTransform(R, X.Rotation, V);
            EmitFloats(&R.X, 3);
            Math->InverseTransform(R, X, V);
            EmitFloats(&R.X, 3);
            float W = 0.0f;
            FtI(Math->GeneralInverse(D, W, X));
            EmitFloats(&D.Rotation.D[0][0], 12);
            FtF(W);
            R = V;
            Math->TransformMatrix(R, X.Rotation, R); // aliased vector
            EmitFloats(&R.X, 3);
            Math->MulTransform(X, X, Y); // aliased destination
            EmitFloats(&X.Rotation.D[0][0], 12);
        }

        FtGroup("x86math.quaternion");
        for (int Index = 0; Index < 600; ++Index)
        {
            FQuaternion P, Q, D;
            FMatrix M;
            FVector V, R;
            RandomQuat(P);
            RandomQuat(Q);
            RandomFloats(&V.X, 3, 1 << 20, 8);
            Math->MulQuat(D, P, Q);
            EmitFloats(&D.W, 4);
            Math->TransformQuat(R, P, V);
            EmitFloats(&R.X, 3);
            Math->QuaternionToMatrix(M, Q);
            EmitFloats(&M.D[0][0], 9);
            const float T = FtFraction();
            Math->QuatSlerp(D, P, Q, T);
            EmitFloats(&D.W, 4);
            Math->QuatSlerp(P, P, Q, T); // aliased destination
            EmitFloats(&P.W, 4);
        }

        FtGroup("x86math.matrix_to_quaternion");
        for (int Index = 0; Index < 600; ++Index)
        {
            FMatrix M;
            FQuaternion D;
            if ((Index & 3) == 0)
                SignedPermutation(M, FtNext());
            else
                RandomMatrix(M);
            // Bias the diagonal so every branch (positive trace and each dominant axis) is hit.
            if ((Index & 3) == 1)
                M.D[Index % 3][Index % 3] += 8.0f;
            if ((Index & 3) == 2)
                M.D[Index % 3][Index % 3] -= 16.0f;
            Math->MatrixToQuaternion(D, M);
            EmitFloats(&D.W, 4);
        }

        FtGroup("x86math.sqrt");
        for (int Index = 0; Index < 1500; ++Index)
        {
            const float X = static_cast<float>(static_cast<int>(FtNext() % 16777215u) + 1) /
                            static_cast<float>(1 << (FtNext() % 24u));
            float R = 0.0f;
            Math->InvSqrt(R, X);
            FtF(R);
            Math->Sqrt(R, X);
            FtF(R);
        }

        FtGroup("x86math.transform_lists");
        for (int Index = 0; Index < 300; ++Index)
        {
            // Entries of 0 and 1 select the specialised row kernels; cover the combinations.
            FTransform X;
            unsigned int Classes = FtNext();
            for (int Entry = 0; Entry < 9; ++Entry)
            {
                const unsigned int Class = Classes % 3u;
                Classes /= 3u;
                (&X.Rotation.D[0][0])[Entry] = Class == 0u ? 0.0f : Class == 1u ? 1.0f : FtDyadic(1 << 18, 16);
            }
            RandomFloats(&X.Translation.X, 3, 1 << 20, 8);
            FVector Source[5], Result[5];
            RandomFloats(&Source[0].X, 15, 1 << 20, 8);
            Math->TransformListMatrix(Result, X.Rotation, Source, 5);
            EmitFloats(&Result[0].X, 15);
            Math->TransformListXform(Result, X, Source, 5);
            EmitFloats(&Result[0].X, 15);
            Math->TransposeTransformList(Result, X.Rotation, Source, 5);
            EmitFloats(&Result[0].X, 15);
            Math->InverseTransformList(Result, X, Source, 5);
            EmitFloats(&Result[0].X, 15);
        }
    }
}

int main(int ArgCount, char** Args)
{
    if (ArgCount < 2)
    {
        std::fprintf(stderr, "usage: float_tests <output file> [--pc24]\n");
        return 2;
    }
    G_Out = std::fopen(Args[1], "w");
    if (G_Out == nullptr)
        return 2;
#if defined(_M_IX86)
    // The retail game ran with the x87 precision lowered to 24 bits (Direct3D 8 did that), and
    // a 32-bit SSE2 build still evaluates some float expressions on the x87 stack.
    if (ArgCount > 2 && std::strcmp(Args[2], "--pc24") == 0)
        _controlfp(_PC_24, _MCW_PC);
#endif
    TestTrig();
    TestSplineMath();
    TestMathEngine();
    FtRunParamCurve();
    FtRunSplinePath();
    FtRunScene();
    FtRunLuaVm(); // opens the Lua state used by the next group
    FtRunThornLua();
    FtGroup("end");
    FtI(1);
    std::fclose(G_Out);
    return 0;
}
