// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "retail_layout.h"

#include "x86math.h"

// DACOM-wide result codes (see the note in x86math.h); kept local until dacom.h owns them.

#include <cmath>
#include <cstddef>
#include <cstring>
#include <new>

int CallDacomStricmp(const char* Left, const char* Right);

namespace
{
    const char G_ComponentName[] = "3DMathEngine";
    const char* G_ImplementationId = "x86";
    const float G_MinDet = 1e-8f;
    const unsigned int G_RegisterPriority = 0x40000000u;
    // LAB_06f71170: CMPSB.REPE ECX=0xD — 12 chars + NUL, not CRT strcmp.
    const unsigned int G_ComponentNameBytes = 13;
    static_assert(sizeof(G_ComponentName) == G_ComponentNameBytes, "CMPSB ECX=0xD");

    // DAT_06f74030..06f7442f: 0x400 bytes (06f74430 is a separate guard byte). Readers index
    // with (bits >> 14) & 0x3FF (06f72851/06f728d1).
    unsigned char G_InvSqrtTable[0x400];

    // Retail PE .data at DAT_06f74030 is BSS (on-disk zeros). FUN_06f71010 / DllMain fill all
    // 0x400 entries via FSQRT + FDIVR qword 1.0, then (bits + 0x2000) >> 15. Match that x87 path.
    void BuildInvSqrtTable()
    {
        const double One = 1.0;
        for (unsigned int Index = 0; Index < 0x400; ++Index)
        {
            unsigned int Bits = (Index | 0xFC00u) << 14;
            unsigned int RecipBits = 0;
            union
            {
                unsigned int AsBits;
                float Value;
            } Pun;
            Pun.AsBits = Bits;
            Pun.Value = static_cast<float>(1.0 / std::sqrt(static_cast<double>(Pun.Value)));
            RecipBits = Pun.AsBits;
            G_InvSqrtTable[Index] = static_cast<unsigned char>((RecipBits + 0x2000u) >> 15);
        }
        // 06f7104c / 06f710fb: MOV byte [06f74230],0xFF = base + 0x200. Index 0x200 is the
        // mantissa-1.0 slot (X = 1.0, 4.0, ...): its computed byte wraps to 0x00, retail patches it.
        G_InvSqrtTable[0x200] = 0xFF;
    }

    float TableInvSqrt(float X)
    {
        union
        {
            unsigned int Bits;
            float Value;
        } Pun;
        Pun.Value = X;
        unsigned int Exponent = (Pun.Bits >> 23) & 0xFFu;
        const unsigned int TableIndex = (Pun.Bits >> 14) & 0x3FFu;
        unsigned int Guess = (0x5F000000u - (Exponent << 22)) & 0xFF800000u;
        Guess |= static_cast<unsigned int>(G_InvSqrtTable[TableIndex]) << 15;
        Pun.Bits = Guess;
        float Y = Pun.Value;
        Y = (3.0f - Y * Y * X) * Y * 0.5f;
        Y = (3.0f - Y * Y * X) * Y * 0.5f;
        return Y;
    }

    // LAB_06f71830: Rotate/TransformMatrix literal shared x87 body.
    // Stores precede the next component source reads, including aliased calls.
    void MulVecByMatrix(FVector& Dst, const FMatrix& Matrix, const FVector& Source)
    {
        float* ResultVector = &Dst.X;
        const float* MatrixValues = &Matrix.D[0][0];
        const float* SourceVector = &Source.X;
        // Each component is stored before the next one reads its inputs (Dst may alias Source).
        ResultVector[0] = static_cast<float>(
            (MatrixValues[2] * SourceVector[2] + MatrixValues[1] * SourceVector[1]) +
            MatrixValues[0] * SourceVector[0]);
        ResultVector[1] = static_cast<float>(
            (MatrixValues[5] * SourceVector[2] + MatrixValues[3] * SourceVector[0]) +
            MatrixValues[4] * SourceVector[1]);
        ResultVector[2] = static_cast<float>(
            (MatrixValues[8] * SourceVector[2] + MatrixValues[6] * SourceVector[0]) +
            MatrixValues[7] * SourceVector[1]);
    }

    // LAB_06f718f0: shared InverseRotate/TransposeTransform body. Each
    // output float is stored before the next component reads the source.
    void MulVecByTranspose(FVector& Dst, const FMatrix& Matrix, const FVector& Source)
    {
        float* ResultVector = &Dst.X;
        const float* MatrixValues = &Matrix.D[0][0];
        const float* SourceVector = &Source.X;
        ResultVector[0] = static_cast<float>(
            (MatrixValues[6] * SourceVector[2] + MatrixValues[3] * SourceVector[1]) +
            MatrixValues[0] * SourceVector[0]);
        ResultVector[1] = static_cast<float>(
            (MatrixValues[7] * SourceVector[2] + MatrixValues[1] * SourceVector[0]) +
            MatrixValues[4] * SourceVector[1]);
        ResultVector[2] = static_cast<float>(
            (MatrixValues[8] * SourceVector[2] + MatrixValues[2] * SourceVector[0]) +
            MatrixValues[5] * SourceVector[1]);
    }

    void TransposeMatrix(FMatrix& Dst, const FMatrix& Source)
    {
        Dst.D[0][0] = Source.D[0][0];
        Dst.D[0][1] = Source.D[1][0];
        Dst.D[0][2] = Source.D[2][0];
        Dst.D[1][0] = Source.D[0][1];
        Dst.D[1][1] = Source.D[1][1];
        Dst.D[1][2] = Source.D[2][1];
        Dst.D[2][0] = Source.D[0][2];
        Dst.D[2][1] = Source.D[1][2];
        Dst.D[2][2] = Source.D[2][2];
    }

    void WriteAdjugate(FMatrix& Dst, const FMatrix& Source, float Scale)
    {
        Dst.D[0][0] = (Source.D[1][1] * Source.D[2][2] - Source.D[1][2] * Source.D[2][1]) * Scale;
        Dst.D[1][0] = -(Source.D[1][0] * Source.D[2][2] - Source.D[1][2] * Source.D[2][0]) * Scale;
        Dst.D[2][0] = (Source.D[1][0] * Source.D[2][1] - Source.D[1][1] * Source.D[2][0]) * Scale;
        Dst.D[0][1] = -(Source.D[0][1] * Source.D[2][2] - Source.D[0][2] * Source.D[2][1]) * Scale;
        Dst.D[1][1] = (Source.D[0][0] * Source.D[2][2] - Source.D[0][2] * Source.D[2][0]) * Scale;
        Dst.D[2][1] = -(Source.D[0][0] * Source.D[2][1] - Source.D[0][1] * Source.D[2][0]) * Scale;
        Dst.D[0][2] = (Source.D[0][1] * Source.D[1][2] - Source.D[0][2] * Source.D[1][1]) * Scale;
        Dst.D[1][2] = -(Source.D[0][0] * Source.D[1][2] - Source.D[0][2] * Source.D[1][0]) * Scale;
        Dst.D[2][2] = (Source.D[0][0] * Source.D[1][1] - Source.D[0][1] * Source.D[1][0]) * Scale;
    }

    // Retail FSQRT + FDIVR dword 1.0 (DAT_06f730f8). quat_slerp (LAB_06f724d0)
    // uses this path, not table InvSqrt (FUN_06f72830).
    float RecipSqrtFsqrt(float LenSq)
    {
        const float One = 1.0f;
        return One / std::sqrt(LenSq);
    }

    // FastDot (FUN_06f71af0 + LAB_06f71d60…LAB_06f71f90): classify each row coeff
    // as ==0 / ==1 / other. Retail layout: kernel @ +0xC, saved-ops int @ +0x10.
    // Callers: FUN_06f719b0 (slot 17) and LAB_06f71fb0 (slot 16) only — both wired.
    // Kernels are isolated thiscall / RET 4 / ST0. Slots 16/17 stay DACOM stdcall.
    struct FFastDot
    {
        float A;
        float B;
        float C;
        float (FFastDot::*Kernel)(const FVector* Vec);
        int SavedOps;

        float FastDotZZZ(const FVector* Vec);
        float FastDotZZO(const FVector* Vec);
        float FastDotZZG(const FVector* Vec);
        float FastDotZOZ(const FVector* Vec);
        float FastDotZOO(const FVector* Vec);
        float FastDotZOG(const FVector* Vec);
        float FastDotZGZ(const FVector* Vec);
        float FastDotZGO(const FVector* Vec);
        float FastDotZGG(const FVector* Vec);
        float FastDotOZZ(const FVector* Vec);
        float FastDotOZO(const FVector* Vec);
        float FastDotOZG(const FVector* Vec);
        float FastDotOOZ(const FVector* Vec);
        float FastDotOOO(const FVector* Vec);
        float FastDotOOG(const FVector* Vec);
        float FastDotOGZ(const FVector* Vec);
        float FastDotOGO(const FVector* Vec);
        float FastDotOGG(const FVector* Vec);
        float FastDotGZZ(const FVector* Vec);
        float FastDotGZO(const FVector* Vec);
        float FastDotGZG(const FVector* Vec);
        float FastDotGOZ(const FVector* Vec);
        float FastDotGOO(const FVector* Vec);
        float FastDotGOG(const FVector* Vec);
        float FastDotGGZ(const FVector* Vec);
        float FastDotGGO(const FVector* Vec);
        float FastDotGGG(const FVector* Vec);
    };

    typedef float (FFastDot::*FFastDotKernel)(const FVector* Vec);

    int ClassifyLane(float X)
    {
        if (X == 0.0f)
            return 0;
        if (X == 1.0f)
            return 1;
        return 2;
    }

    float FFastDot::FastDotZZZ(const FVector*) { return 0.0f; }
    float FFastDot::FastDotZZO(const FVector* Vec) { return Vec->Z; }
    float FFastDot::FastDotZZG(const FVector* Vec) { return Vec->Z * C; }
    float FFastDot::FastDotZOZ(const FVector* Vec) { return Vec->Y; }
    float FFastDot::FastDotZOO(const FVector* Vec) { return Vec->Z + Vec->Y; }
    float FFastDot::FastDotZOG(const FVector* Vec) { return Vec->Z * C + Vec->Y; }
    float FFastDot::FastDotZGZ(const FVector* Vec) { return Vec->Y * B; }
    float FFastDot::FastDotZGO(const FVector* Vec) { return Vec->Y * B + Vec->Z; }
    float FFastDot::FastDotZGG(const FVector* Vec) { return Vec->Z * C + Vec->Y * B; }
    float FFastDot::FastDotOZZ(const FVector* Vec) { return Vec->X; }
    float FFastDot::FastDotOZO(const FVector* Vec) { return Vec->Z + Vec->X; }
    float FFastDot::FastDotOZG(const FVector* Vec) { return Vec->Z * C + Vec->X; }
    float FFastDot::FastDotOOZ(const FVector* Vec) { return Vec->Y + Vec->X; }
    float FFastDot::FastDotOOO(const FVector* Vec) { return Vec->Z + Vec->Y + Vec->X; }
    float FFastDot::FastDotOOG(const FVector* Vec) { return Vec->Z * C + Vec->Y + Vec->X; }
    float FFastDot::FastDotOGZ(const FVector* Vec) { return Vec->Y * B + Vec->X; }
    float FFastDot::FastDotOGO(const FVector* Vec) { return Vec->Y * B + Vec->Z + Vec->X; }
    float FFastDot::FastDotOGG(const FVector* Vec) { return Vec->Z * C + Vec->Y * B + Vec->X; }
    float FFastDot::FastDotGZZ(const FVector* Vec) { return Vec->X * A; }
    float FFastDot::FastDotGZO(const FVector* Vec) { return Vec->X * A + Vec->Z; }
    float FFastDot::FastDotGZG(const FVector* Vec) { return Vec->Z * C + Vec->X * A; }
    float FFastDot::FastDotGOZ(const FVector* Vec) { return Vec->X * A + Vec->Y; }
    float FFastDot::FastDotGOO(const FVector* Vec) { return Vec->X * A + Vec->Z + Vec->Y; }
    float FFastDot::FastDotGOG(const FVector* Vec) { return Vec->Z * C + Vec->X * A + Vec->Y; }
    float FFastDot::FastDotGGZ(const FVector* Vec) { return Vec->Y * B + Vec->X * A; }
    float FFastDot::FastDotGGO(const FVector* Vec) { return Vec->Y * B + Vec->X * A + Vec->Z; }
    float FFastDot::FastDotGGG(const FVector* Vec) { return Vec->Z * C + Vec->Y * B + Vec->X * A; }

    const FFastDotKernel G_FastDotKernels[27] = {
        &FFastDot::FastDotZZZ, &FFastDot::FastDotZZO, &FFastDot::FastDotZZG, &FFastDot::FastDotZOZ,
        &FFastDot::FastDotZOO, &FFastDot::FastDotZOG, &FFastDot::FastDotZGZ, &FFastDot::FastDotZGO,
        &FFastDot::FastDotZGG, &FFastDot::FastDotOZZ, &FFastDot::FastDotOZO, &FFastDot::FastDotOZG,
        &FFastDot::FastDotOOZ, &FFastDot::FastDotOOO, &FFastDot::FastDotOOG, &FFastDot::FastDotOGZ,
        &FFastDot::FastDotOGO, &FFastDot::FastDotOGG, &FFastDot::FastDotGZZ, &FFastDot::FastDotGZO,
        &FFastDot::FastDotGZG, &FFastDot::FastDotGOZ, &FFastDot::FastDotGOO, &FFastDot::FastDotGOG,
        &FFastDot::FastDotGGZ, &FFastDot::FastDotGGO, &FFastDot::FastDotGGG};

    const int G_FastDotSavedOps[27] = {5, 5, 4, 5, 4, 3, 4, 3, 2, 5, 4, 3, 4, 3, 2, 3, 2, 1, 4, 3, 2, 3, 2, 1, 2, 1, 0};

    static_assert(offsetof(FFastDot, A) == 0, "FastDot A");
    static_assert(offsetof(FFastDot, B) == 4, "FastDot B");
    static_assert(offsetof(FFastDot, C) == 8, "FastDot C");

    // Ordinary C++ member dispatch; the native result/store boundary is
    // checked against 71ab4..71ad2 and 72110..7213c.
    void StoreKernelPlain(FFastDot& Dot, const FVector* Src, float* Dst)
    {
        *Dst = (Dot.*Dot.Kernel)(Src);
    }

    void StoreKernelAdd(FFastDot& Dot, const FVector* Src, float* Dst, const float* Addend)
    {
        *Dst = (Dot.*Dot.Kernel)(Src) + *Addend;
    }

    void BindFastDot(FFastDot& Dot, float A, float B, float C)
    {
        Dot.A = A;
        Dot.B = B;
        Dot.C = C;
        const int KernelId = ClassifyLane(A) * 9 + ClassifyLane(B) * 3 + ClassifyLane(C);
        Dot.SavedOps = G_FastDotSavedOps[KernelId];
        Dot.Kernel = G_FastDotKernels[KernelId];
    }

    void TransformListFast(FVector* Dst, const FMatrix& Matrix, const FVector* Source, int Count,
                           const FVector* Translation)
    {
        FFastDot Row0;
        FFastDot Row1;
        FFastDot Row2;
        BindFastDot(Row0, Matrix.D[0][0], Matrix.D[0][1], Matrix.D[0][2]);
        BindFastDot(Row1, Matrix.D[1][0], Matrix.D[1][1], Matrix.D[1][2]);
        BindFastDot(Row2, Matrix.D[2][0], Matrix.D[2][1], Matrix.D[2][2]);

        const FVector* End = Source + Count;
        const FVector* Src = Source;
        FVector* Out = Dst;

        if (Row0.SavedOps + Row1.SavedOps + Row2.SavedOps < 4)
        {
            while (Src < End)
            {
                const float X = Src->X;
                const float Y = Src->Y;
                const float Z = Src->Z;
                if (Translation != nullptr)
                {
                    // 7209b..720e8: the FIRST row adds X/Z/Y; rows 1/2 add Z/Y/X.
                    // Each destination is written before reading the next row.
                    Out->X = ((X * Matrix.D[0][0] + Z * Matrix.D[0][2]) +
                              Y * Matrix.D[0][1]) + Translation->X;
                    Out->Y = ((Z * Matrix.D[1][2] + Y * Matrix.D[1][1]) +
                              X * Matrix.D[1][0]) + Translation->Y;
                    Out->Z = ((Z * Matrix.D[2][2] + Y * Matrix.D[2][1]) +
                              X * Matrix.D[2][0]) + Translation->Z;
                }
                else
                {
                    // 71a49..71a8d: Z/Y/X addition order, one final float store.
                    Out->X = (Z * Matrix.D[0][2] + Y * Matrix.D[0][1]) + X * Matrix.D[0][0];
                    Out->Y = (Z * Matrix.D[1][2] + Y * Matrix.D[1][1]) + X * Matrix.D[1][0];
                    Out->Z = (Z * Matrix.D[2][2] + Y * Matrix.D[2][1]) + X * Matrix.D[2][0];
                }
                ++Src;
                ++Out;
            }
            return;
        }

        if (Translation != nullptr)
        {
            while (Src < End)
            {
                StoreKernelAdd(Row0, Src, &Out->X, &Translation->X);
                StoreKernelAdd(Row1, Src, &Out->Y, &Translation->Y);
                StoreKernelAdd(Row2, Src, &Out->Z, &Translation->Z);
                ++Src;
                ++Out;
            }
            return;
        }

        while (Src < End)
        {
            StoreKernelPlain(Row0, Src, &Out->X);
            StoreKernelPlain(Row1, Src, &Out->Y);
            StoreKernelPlain(Row2, Src, &Out->Z);
            ++Src;
            ++Out;
        }
    }
}

struct FMathEngine final : I3DMathEngine, IComponentFactory
{
    GENRESULT DACOM_API QueryInterface(const char* /*Iid*/, void** Out) override
    {
        if (Out != nullptr)
            *Out = nullptr;
        return GR_GENERIC;
    }

    unsigned long DACOM_API AddRef() override { return 1; }
    unsigned long DACOM_API Release() override { return 1; }

    GENRESULT DACOM_API CreateInstance(AGGDESC* Desc, void** Instance) override
    {
        if (Instance == nullptr)
            return GR_INVALID_PARMS;
        *Instance = nullptr;

        FMathDesc* Info = reinterpret_cast<FMathDesc*>(Desc);
        if (Info == nullptr || Info->InterfaceName == nullptr)
            return GR_INVALID_PARMS;

        if (Info->Size != sizeof(FMathDesc) ||
            std::memcmp(Info->InterfaceName, G_ComponentName, G_ComponentNameBytes) != 0)
            return GR_INTERFACE_UNSUPPORTED;

        if (Info->Implementation != nullptr && CallDacomStricmp(Info->Implementation, G_ImplementationId) != 0)
            return GR_INTERFACE_UNSUPPORTED;

        AddRef();
        *Instance = static_cast<I3DMathEngine*>(this);
        return GR_OK;
    }

    GENRESULT DACOM_API Inverse(FMatrix& Dst, const FMatrix& Source) override
    {
        const float Determinant = Det(Source);
        if (std::fabs(Determinant) > G_MinDet)
        {
            WriteAdjugate(Dst, Source, 1.0f / Determinant);
            return GR_OK;
        }
        WriteAdjugate(Dst, Source, 1.0f);
        return GR_INVALID_PARMS;
    }

    GENRESULT DACOM_API Scale(FMatrix& Dst, const FMatrix& Source, float Scale) override
    {
        for (int Row = 0; Row < 3; ++Row)
        {
            for (int Col = 0; Col < 3; ++Col)
                Dst.D[Row][Col] = Source.D[Row][Col] * Scale;
        }
        return GR_OK;
    }

    float DACOM_API Det(const FMatrix& Source) override
    {
        return Source.D[0][0] * Source.D[1][1] * Source.D[2][2] +
               Source.D[0][1] * Source.D[1][2] * Source.D[2][0] +
               Source.D[0][2] * Source.D[1][0] * Source.D[2][1] -
               Source.D[0][0] * Source.D[1][2] * Source.D[2][1] -
               Source.D[0][1] * Source.D[1][0] * Source.D[2][2] -
               Source.D[0][2] * Source.D[1][1] * Source.D[2][0];
    }

    GENRESULT DACOM_API MulQuat(FQuaternion& Dst, const FQuaternion& A, const FQuaternion& B) override
    {
        Dst.W = A.W * B.W - (A.X * B.X + A.Y * B.Y + A.Z * B.Z);
        Dst.X = A.W * B.X + B.W * A.X + (A.Y * B.Z - A.Z * B.Y);
        Dst.Y = A.W * B.Y + B.W * A.Y + (A.Z * B.X - A.X * B.Z);
        Dst.Z = A.W * B.Z + B.W * A.Z + (A.X * B.Y - A.Y * B.X);
        return GR_OK;
    }

    GENRESULT DACOM_API MulTransform(FTransform& Dst, const FTransform& A, const FTransform& B) override
    {
        // LAB_06f716f0: literal row/translation interleave and x87 sum order.
        // Input words are read after each output store, including aliased calls.
        float* ResultTransform = &Dst.Rotation.D[0][0];
        const float* LeftTransform = &A.Rotation.D[0][0];
        const float* RightTransform = &B.Rotation.D[0][0];
        {
            // Words 0..8 are the rotation, 9..11 the translation. Each result word is stored
            // before the next one reads its inputs, so an aliased call behaves as it always did.
            const float* L = LeftTransform;
            const float* R = RightTransform;
            float* D = ResultTransform;
            const auto Mul = [](float X, float Y) { return X * Y; };
            D[0] = static_cast<float>((Mul(L[0], R[0]) + Mul(L[1], R[3])) + Mul(R[6], L[2]));
            D[1] = static_cast<float>((Mul(L[1], R[4]) + Mul(R[7], L[2])) + Mul(R[1], L[0]));
            D[2] = static_cast<float>((Mul(L[1], R[5]) + Mul(R[8], L[2])) + Mul(R[2], L[0]));
            D[9] = static_cast<float>(((Mul(L[1], R[10]) + Mul(R[11], L[2])) + Mul(R[9], L[0])) + L[9]);
            D[3] = static_cast<float>((Mul(L[4], R[3]) + Mul(L[3], R[0])) + Mul(L[5], R[6]));
            D[4] = static_cast<float>((Mul(L[5], R[7]) + Mul(L[4], R[4])) + Mul(L[3], R[1]));
            D[5] = static_cast<float>((Mul(L[5], R[8]) + Mul(L[4], R[5])) + Mul(L[3], R[2]));
            D[10] = static_cast<float>(((Mul(R[11], L[5]) + Mul(R[10], L[4])) + Mul(R[9], L[3])) + L[10]);
            D[6] = static_cast<float>((Mul(L[7], R[3]) + Mul(L[8], R[6])) + Mul(R[0], L[6]));
            D[7] = static_cast<float>((Mul(L[8], R[7]) + Mul(L[7], R[4])) + Mul(R[1], L[6]));
            D[8] = static_cast<float>((Mul(L[8], R[8]) + Mul(L[7], R[5])) + Mul(R[2], L[6]));
            D[11] = static_cast<float>(((Mul(L[8], R[11]) + Mul(L[7], R[10])) + Mul(R[9], L[6])) + L[11]);
        }
        return GR_OK;
    }

    GENRESULT DACOM_API MulMatrix(FMatrix& Dst, const FMatrix& A, const FMatrix& B) override
    {
        // 71670..716e1: literal x87 loop, preserving product/add/store order
        // and immediate alias visibility between individual result writes.
        float* ResultMatrix = &Dst.D[0][0];
        const float* LeftMatrix = &A.D[0][0];
        const float* RightMatrix = &B.D[0][0];
        for (int Row = 0; Row < 3; ++Row)
        {
            const float* L = LeftMatrix + Row * 3;
            float* D = ResultMatrix + Row * 3;
            const float* R = RightMatrix;
            const auto Mul = [](float X, float Y) { return X * Y; };
            D[0] = static_cast<float>((Mul(L[2], R[6]) + Mul(R[3], L[1])) + Mul(L[0], R[0]));
            D[1] = static_cast<float>((Mul(R[1], L[0]) + Mul(L[2], R[7])) + Mul(R[4], L[1]));
            D[2] = static_cast<float>((Mul(R[2], L[0]) + Mul(L[2], R[8])) + Mul(R[5], L[1]));
        }
        return GR_OK;
    }

    GENRESULT DACOM_API TransformQuat(FVector& Dst, const FQuaternion& Quat, const FVector& Source) override
    {
        const float DotVv = Quat.X * Quat.X + Quat.Y * Quat.Y + Quat.Z * Quat.Z;
        const float Scale = Quat.W * Quat.W - DotVv;
        const float DotQv = Quat.X * Source.X + Quat.Y * Source.Y + Quat.Z * Source.Z;
        const float CrossX = Quat.Y * Source.Z - Quat.Z * Source.Y;
        const float CrossY = Quat.Z * Source.X - Quat.X * Source.Z;
        const float CrossZ = Quat.X * Source.Y - Quat.Y * Source.X;
        Dst.X = Source.X * Scale + Quat.X * (2.0f * DotQv) + CrossX * (Quat.W * 2.0f);
        Dst.Y = Source.Y * Scale + Quat.Y * (2.0f * DotQv) + CrossY * (Quat.W * 2.0f);
        Dst.Z = Source.Z * Scale + Quat.Z * (2.0f * DotQv) + CrossZ * (Quat.W * 2.0f);
        return GR_OK;
    }

    GENRESULT DACOM_API TransformXform(FVector& Dst, const FTransform& Xform, const FVector& Source) override
    {
        // 71890..718ed: translation is added while each dot remains extended,
        // then that component is stored before the next source read.
        float* ResultVector = &Dst.X;
        const float* TransformValues = &Xform.Rotation.D[0][0];
        const float* SourceVector = &Source.X;
        {
            const float* M = TransformValues;
            const float* S = SourceVector;
            const auto Mul = [](float X, float Y) { return X * Y; };
            ResultVector[0] = static_cast<float>(((Mul(M[2], S[2]) + Mul(M[1], S[1])) + Mul(M[0], S[0])) + M[9]);
            ResultVector[1] = static_cast<float>(((Mul(M[5], S[2]) + Mul(M[3], S[0])) + Mul(M[4], S[1])) + M[10]);
            ResultVector[2] = static_cast<float>(((Mul(M[8], S[2]) + Mul(M[6], S[0])) + Mul(M[7], S[1])) + M[11]);
        }
        return GR_OK;
    }

    GENRESULT DACOM_API TransformMatrix(FVector& Dst, const FMatrix& Matrix, const FVector& Source) override
    {
        MulVecByMatrix(Dst, Matrix, Source);
        return GR_OK;
    }

    GENRESULT DACOM_API Rotate(FVector& Dst, const FTransform& Xform, const FVector& Source) override
    {
        MulVecByMatrix(Dst, Xform.Rotation, Source);
        return GR_OK;
    }

    GENRESULT DACOM_API InverseRotate(FVector& Dst, const FTransform& Xform, const FVector& Source) override
    {
        MulVecByTranspose(Dst, Xform.Rotation, Source);
        return GR_OK;
    }

    GENRESULT DACOM_API TransposeTransform(FVector& Dst, const FMatrix& Matrix, const FVector& Source) override
    {
        MulVecByTranspose(Dst, Matrix, Source);
        return GR_OK;
    }

    GENRESULT DACOM_API InverseTransform(FVector& Dst, const FTransform& Xform, const FVector& Source) override
    {
        const FVector Delta = {Source.X - Xform.Translation.X, Source.Y - Xform.Translation.Y,
                               Source.Z - Xform.Translation.Z};
        MulVecByTranspose(Dst, Xform.Rotation, Delta);
        return GR_OK;
    }

    GENRESULT DACOM_API TransformListXform(FVector* Dst, const FTransform& Xform, const FVector* Source,
                                           int Count) override
    {
        if (Xform.Translation.X == 0.0f && Xform.Translation.Y == 0.0f && Xform.Translation.Z == 0.0f)
            return TransformListMatrix(Dst, Xform.Rotation, Source, Count);

        TransformListFast(Dst, Xform.Rotation, Source, Count, &Xform.Translation);
        return GR_OK;
    }

    GENRESULT DACOM_API TransformListMatrix(FVector* Dst, const FMatrix& Matrix, const FVector* Source,
                                            int Count) override
    {
        TransformListFast(Dst, Matrix, Source, Count, nullptr);
        return GR_OK;
    }

    GENRESULT DACOM_API TransposeTransformList(FVector* Dst, const FMatrix& Matrix, const FVector* Source,
                                               int Count) override
    {
        FMatrix Transposed;
        TransposeMatrix(Transposed, Matrix);
        return TransformListMatrix(Dst, Transposed, Source, Count);
    }

    GENRESULT DACOM_API InverseTransformList(FVector* Dst, const FTransform& Xform, const FVector* Source,
                                             int Count) override
    {
        FVector NegTranslation = {-Xform.Translation.X, -Xform.Translation.Y, -Xform.Translation.Z};
        FVector InvTranslation;
        MulVecByTranspose(InvTranslation, Xform.Rotation, NegTranslation);

        FTransform Inverse = {};
        TransposeMatrix(Inverse.Rotation, Xform.Rotation);
        Inverse.Translation = InvTranslation;
        return TransformListXform(Dst, Inverse, Source, Count);
    }

    GENRESULT DACOM_API MatrixToQuaternion(FQuaternion& Dst, const FMatrix& Source) override
    {
        const FMatrix* SourceMatrix = &Source;
        FQuaternion* DestinationQuat = &Dst;
        const float Zero = 0.0f;
        const float One = 1.0f;
        const float Half = 0.5f;
        static const int NextAxis[3] = {1, 2, 0};
        // LAB_06f72290..723b1 keeps the trace, root and reciprocal on x87;
        // only the four destination writes round to float. AND EAX,4100/JNZ
        // takes the not-greater (including unordered) branch in all three tests.
        // Keep the branch-specific store/read order for aliased source/output.
        {
            const float* M = &SourceMatrix->D[0][0];
            float* Q = &DestinationQuat->W; // W, X, Y, Z
            const float Trace = (M[4] + M[0]) + M[8];
            if (Trace > Zero)
            {
                const float Root = std::sqrt(Trace + One);
                const float Scale = Half / Root;
                Q[0] = static_cast<float>(Half * Root);
                Q[1] = static_cast<float>((M[7] - M[5]) * Scale);
                Q[2] = static_cast<float>((M[2] - M[6]) * Scale);
                Q[3] = static_cast<float>((M[3] - M[1]) * Scale);
            }
            else
            {
                // Largest diagonal element picks the axis that is solved first.
                int I = 0;
                if (M[4] > M[0])
                    I = 1;
                if (M[8] > M[I * 4])
                    I = 2;
                const int J = NextAxis[I];
                const int K = NextAxis[J];
                const float Root = std::sqrt((M[I * 4] - (M[K * 4] + M[J * 4])) + One);
                const float Scale = Half / Root;
                Q[1 + I] = static_cast<float>(Half * Root);
                Q[0] = static_cast<float>((M[K * 3 + J] - M[J * 3 + K]) * Scale);
                Q[1 + J] = static_cast<float>((M[I * 3 + J] + M[J * 3 + I]) * Scale);
                Q[1 + K] = static_cast<float>((M[I * 3 + K] + M[K * 3 + I]) * Scale);
            }
        }
        return GR_OK;
    }

    GENRESULT DACOM_API QuaternionToMatrix(FMatrix& Dst, const FQuaternion& Quat) override
    {
        // 723c0..724c4: retain S/Xs and selected products on x87; the
        // asymmetric float scratch stores are part of the arithmetic contract.
        float Zs;
        const float One = 1.0f;
        const float Two = 2.0f;
        {
            const float W = Quat.W;
            const float X = Quat.X;
            const float Y = Quat.Y;
            const float Z = Quat.Z;
            const float S = Two / (((W * W + X * X) + Y * Y) + Z * Z);
            const float Xs = S * X;
            const float Ys = static_cast<float>(S * Y);
            Zs = static_cast<float>(S * Z);
            const float Wx = static_cast<float>(Xs * W);
            const float Wy = static_cast<float>(Ys * W);
            const float Wz = static_cast<float>(Zs * W);
            const float Xx = Xs * X;
            const float Xy = Ys * X;
            const float Xz = Zs * X;
            const float Yy = static_cast<float>(Ys * Y);
            const float Yz = static_cast<float>(Zs * Y);
            const float Zz = Zs * Z;
            float* D = &Dst.D[0][0];
            D[0] = static_cast<float>(One - (Yy + Zz));
            D[1] = static_cast<float>(Xy - Wz);
            D[2] = static_cast<float>(Xz + Wy);
            D[3] = static_cast<float>(Xy + Wz);
            D[4] = static_cast<float>(One - (Zz + Xx));
            D[5] = static_cast<float>(Yz - Wx);
            D[6] = static_cast<float>(Xz - Wy);
            D[7] = static_cast<float>(Yz + Wx);
            D[8] = static_cast<float>(One - (Yy + Xx));
        }
        return GR_OK;
    }

    GENRESULT DACOM_API QuatSlerp(FQuaternion& Dst, const FQuaternion& A, const FQuaternion& B, float T) override
    {
        return QuatSlerpValue(Dst, A, B, &T);
    }

    GENRESULT DACOM_API QuatSlerpValue(FQuaternion& Dst, const FQuaternion& A, const FQuaternion& B, const float* T) override
    {
        // 724d0..725cb: normalized linear interpolation, literal x87 terms,
        // component store order and NaN hemisphere selection. Inputs may alias Dst.
        static const float Zero = 0.0f;
        static const float One = 1.0f;
        {
            // Normalised linear interpolation along the shorter arc.
            const float* P = &A.W; // W, X, Y, Z
            const float* Q = &B.W;
            float* D = &Dst.W;
            const float Fraction = *T;
            const auto Mul = [](float X, float Y) { return X * Y; };
            const float Dot = ((Mul(P[2], Q[2]) + Mul(P[1], Q[1])) + Mul(Q[3], P[3])) + Mul(P[0], Q[0]);
            const bool bNegate = Dot < Zero;
            for (int Index = 0; Index < 4; ++Index)
            {
                const float From = P[Index];
                const float To = Q[Index];
                D[Index] = static_cast<float>(bNegate ? From - (From + To) * Fraction : (To - From) * Fraction + From);
            }
            const float Inverse =
                One / std::sqrt(((Mul(D[0], D[0]) + Mul(D[1], D[1])) + Mul(D[2], D[2])) + Mul(D[3], D[3]));
            for (int Index = 0; Index < 4; ++Index)
                D[Index] = static_cast<float>(Inverse * D[Index]);
        }
        return GR_OK;
    }

    GENRESULT DACOM_API GeneralInverse(FTransform& Dst, float& W, const FTransform& Source) override
    {
        const float Determinant = Source.Rotation.D[0][0] * (Source.Rotation.D[1][1] * Source.Rotation.D[2][2] -
                                                             Source.Rotation.D[2][1] * Source.Rotation.D[1][2]) -
                                  Source.Rotation.D[0][1] * (Source.Rotation.D[1][0] * Source.Rotation.D[2][2] -
                                                             Source.Rotation.D[2][0] * Source.Rotation.D[1][2]) +
                                  Source.Rotation.D[0][2] * (Source.Rotation.D[1][0] * Source.Rotation.D[2][1] -
                                                             Source.Rotation.D[2][0] * Source.Rotation.D[1][1]);

        GENRESULT Result = GR_OK;
        float InvDet = 1.0f;
        if (std::fabs(Determinant) > G_MinDet)
            InvDet = 1.0f / Determinant;
        else
            Result = GR_INVALID_PARMS;

        WriteAdjugate(Dst.Rotation, Source.Rotation, InvDet);

        const FMatrix& M = Source.Rotation;
        const FVector& T = Source.Translation;
        Dst.Translation.X = -(M.D[0][1] * M.D[1][2] * T.Z + M.D[1][1] * M.D[2][2] * T.X + M.D[2][1] * M.D[0][2] * T.Y -
                              M.D[0][1] * M.D[2][2] * T.Y - M.D[1][1] * M.D[0][2] * T.Z - M.D[2][1] * M.D[1][2] * T.X) *
                            InvDet;
        Dst.Translation.Y = (M.D[0][0] * M.D[1][2] * T.Z + M.D[1][0] * M.D[2][2] * T.X + M.D[2][0] * M.D[0][2] * T.Y -
                             M.D[0][0] * M.D[2][2] * T.Y - M.D[1][0] * M.D[0][2] * T.Z - M.D[2][0] * M.D[1][2] * T.X) *
                            InvDet;
        Dst.Translation.Z = -(M.D[0][0] * M.D[1][1] * T.Z + M.D[1][0] * M.D[2][1] * T.X + M.D[2][0] * M.D[0][1] * T.Y -
                              M.D[0][0] * M.D[2][1] * T.Y - M.D[1][0] * M.D[0][1] * T.Z - M.D[2][0] * M.D[1][1] * T.X) *
                            InvDet;

        W = (M.D[0][0] * M.D[1][1] * M.D[2][2] + M.D[1][0] * M.D[2][1] * M.D[0][2] + M.D[2][0] * M.D[0][1] * M.D[1][2] -
             M.D[2][0] * M.D[1][1] * M.D[0][2] - M.D[0][0] * M.D[2][1] * M.D[1][2] - M.D[1][0] * M.D[0][1] * M.D[2][2]) *
            InvDet;
        return Result;
    }

    GENRESULT DACOM_API InvSqrt(float& Dst, float X) override
    {
        Dst = TableInvSqrt(X);
        return GR_OK;
    }

    GENRESULT DACOM_API Sqrt(float& Dst, float X) override
    {
        Dst = TableInvSqrt(X) * X;
        return GR_OK;
    }
};

RETAIL_LAYOUT_ASSERT(sizeof(FMathEngine) == 8, "retail DllMain allocates operator_new(8) — two vfptrs");

FMathEngine* G_Engine = nullptr;

BOOL WINAPI DllMain(HINSTANCE Module, DWORD Reason, LPVOID /*Reserved*/)
{
    if (Reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(Module);
        // FUN_06f71090 allocated two retail vfptrs. Use the native object size;
        // preserve the null-allocation path (TRUE, no table or registration).
        G_Engine = new (std::nothrow) FMathEngine();
        if (G_Engine == nullptr)
        {
            G_Engine = nullptr;
            return TRUE;
        }
        BuildInvSqrtTable();
        // 06f71107: DACOM_Acquire; JZ 06f71145 skips registration silently (no log in retail).
        ICOManager* Dacom = DACOM_Acquire();
        if (Dacom != nullptr)
        {
            Dacom->RegisterComponent(static_cast<IComponentFactory*>(G_Engine), G_ComponentName,
                                     G_RegisterPriority);
        }
    }
    return TRUE;
}
