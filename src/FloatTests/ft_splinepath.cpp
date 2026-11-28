// Freelancer Reworked: float-switch checks -- file-local helpers of Thorn/SplinePath.cpp.
// The source file is included so its unnamed-namespace functions can be called directly;
// tools/verify_float_switch.py leaves SplinePath.cpp out of the link for that reason.

#include "../Thorn/SplinePath.cpp"

#include "ft_emit.h"

namespace
{
    void FtEmit(const float* Values, int Count)
    {
        for (int Index = 0; Index < Count; ++Index)
            FtF(Values[Index]);
    }

    void FtRandomQuat(FQuat& Q, bool bUnitW)
    {
        Q.W = bUnitW ? FtDyadic(65000, 16) : FtDyadic(1 << 17, 16);
        Q.X = FtDyadic(65536, 16);
        Q.Y = FtDyadic(65536, 16);
        Q.Z = FtDyadic(65536, 16);
        if (Q.X == 0.0f && Q.Y == 0.0f && Q.Z == 0.0f)
            Q.X = 0.5f;
    }

    void FtRandomVec(FVec3& V, int Range, int Shift)
    {
        V.X = FtDyadic(Range, Shift);
        V.Y = FtDyadic(Range, Shift);
        V.Z = FtDyadic(Range, Shift);
    }
}

void FtRunSplinePath()
{
    FtGroup("splinepath.quaternion");
    for (int Index = 0; Index < 800; ++Index)
    {
        FQuat A, B, D;
        FtRandomQuat(A, false);
        FtRandomQuat(B, false);
        float Scale = 0.0f;
        QuatInverseScaleRetail(A, Scale);
        FtF(Scale);
        const float T = FtFraction();
        FtF(SquadBlendRetail(&T));
        QuatAdd(D, A, B);
        FtEmit(&D.W, 4);
        QuatScale(D, A, FtDyadic(1 << 12, 8));
        FtEmit(&D.W, 4);
        QuatConjugate(D, A);
        FtEmit(&D.W, 4);
    }

    FtGroup("splinepath.quat_log_exp");
    for (int Index = 0; Index < 800; ++Index)
    {
        FQuat Q, D;
        FtRandomQuat(Q, true);
        QuatLogRetail(D, Q, false);
        FtEmit(&D.W, 4);
        QuatLogRetail(D, Q, true);
        FtEmit(&D.W, 4);
        QuatFirstControlExp(D, Q);
        FtEmit(&D.W, 4);
        QuatExpRetail(D, Q, false);
        FtEmit(&D.W, 4);
        QuatExpRetail(D, Q, true);
        FtEmit(&D.W, 4);
    }

    FtGroup("splinepath.frames");
    for (int Index = 0; Index < 800; ++Index)
    {
        FVec3 Tangent;
        do
        {
            FtRandomVec(Tangent, 1 << 16, 8);
        } while (Tangent.X == 0.0f && Tangent.Z == 0.0f);
        float Matrix[9];
        BuildSlot5MatrixRetail(Tangent, Matrix);
        FtEmit(Matrix, 9);

        // The look-at builder reads the existing X and Y columns of its output frame.
        float Frame[9] = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
        if ((Index & 1) != 0)
        {
            for (float& Word : Frame)
                Word = FtDyadic(65536, 16);
        }
        BuildLookAtFromTangent(Tangent, Frame);
        FtEmit(Frame, 9);

        FVec3 P[4], Out;
        for (FVec3& Point : P)
            FtRandomVec(Point, 1 << 20, 10);
        CatmullRomVec3(P[0], P[1], P[2], P[3], FtFraction(), Out);
        FtEmit(&Out.X, 3);
    }

    FtGroup("splinepath.arc_length");
    for (int Index = 0; Index < 300; ++Index)
    {
        FVec3 Previous;
        FtRandomVec(Previous, 1 << 20, 10);
        float Table[G_SamplesPerSegment];
        float Length = 0.0f;
        const float Offset = FtDyadic(1 << 16, 8);
        for (int Sample = 0; Sample < G_SamplesPerSegment; ++Sample)
        {
            FVec3 Current;
            FtRandomVec(Current, 1 << 20, 10);
            AccumulateSegmentSampleRetail(Previous, Current, Offset, Length, Table[Sample]);
        }
        FtF(Length);
        FtEmit(Table, G_SamplesPerSegment);
        NormalizeSegmentSamplesRetail(Table, Table[G_SamplesPerSegment - 1]);
        FtEmit(Table, G_SamplesPerSegment);
    }
}
