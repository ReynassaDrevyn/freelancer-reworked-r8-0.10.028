// Freelancer Reworked: float-switch checks -- file-local helpers of Thorn/ThornScene.cpp.
// The source file is included so its unnamed-namespace functions can be called directly;
// tools/verify_float_switch.py leaves ThornScene.cpp out of the link for that reason.

#include "../Thorn/ThornScene.cpp"

#include "ft_emit.h"

namespace
{
    void FtEmit(const float* Values, int Count)
    {
        for (int Index = 0; Index < Count; ++Index)
            FtF(Values[Index]);
    }

    void FtRandom(float* Values, int Count, int Range, int Shift)
    {
        for (int Index = 0; Index < Count; ++Index)
            Values[Index] = FtDyadic(Range, Shift);
    }
}

void FtRunScene()
{
    FtGroup("scene.vectors");
    for (int Index = 0; Index < 800; ++Index)
    {
        float A[3], B[3], R[3], M[9], T[9];
        FtRandom(A, 3, 1 << 18, 10);
        FtRandom(B, 3, 1 << 18, 10);
        FtRandom(M, 9, 1 << 18, 16);
        if (A[0] == 0.0f && A[1] == 0.0f && A[2] == 0.0f)
            A[0] = 1.0f;
        Cross3(R, A, B);
        FtEmit(R, 3);
        std::memcpy(R, A, sizeof(R));
        Normalize3(R);
        FtEmit(R, 3);
        std::memcpy(R, A, sizeof(R));
        NormalizeAxis3(R);
        FtEmit(R, 3);
        NegateVector3(R, A);
        FtEmit(R, 3);
        ReadColumn(M, Index % 3, R);
        FtEmit(R, 3);
        Transpose9(T, M);
        FtEmit(T, 9);
        Transpose9(M, M); // in place
        FtEmit(M, 9);
        CrossAxisSide3(R, A, B, false);
        FtEmit(R, 3);
        CrossAxisSide3(R, A, B, true);
        FtEmit(R, 3);
        CrossAxisUp3(R, A, B);
        FtEmit(R, 3);
        float UnitA[3], UnitB[3];
        FtRandom(UnitA, 3, 65536, 16);
        FtRandom(UnitB, 3, 65536, 16);
        FtI(AxisDotNotGreater(UnitA, UnitB));
        float Direction[3];
        FtI(BuildAttachLookDirection(Direction, A, B));
        FtEmit(Direction, 3);
        FtI(BuildAttachLookDirection(Direction, A, A));
    }

    FtGroup("scene.axis_frame");
    for (int Index = 0; Index < 600; ++Index)
    {
        float Direction[3], Frame[9];
        do
        {
            FtRandom(Direction, 3, 1 << 16, 8);
        } while (Direction[0] == 0.0f && Direction[1] == 0.0f && Direction[2] == 0.0f);
        const unsigned int Front = FtNext() % 6u;
        const unsigned int Up = FtNext() % 6u;
        const unsigned int SceneFront = FtNext() % 6u;
        const unsigned int SceneUp = FtNext() % 6u;
        std::memset(Frame, 0, sizeof(Frame));
        BuildAxisFrame(Frame, Direction, Front, Up, &SceneFront, &SceneUp);
        FtEmit(Frame, 9);
    }

    FtGroup("scene.interpolation");
    for (int Index = 0; Index < 800; ++Index)
    {
        float From[3], To[3], R[3];
        FtRandom(From, 3, 1 << 20, 8);
        FtRandom(To, 3, 1 << 20, 8);
        const float U = FtFraction();
        float Value = 0.0f;
        FogLerpFloat(&From[0], &To[0], &U, &Value);
        FtF(Value);
        const int FromInt = static_cast<int>(FtNext() % 512u) - 128;
        const int ToInt = static_cast<int>(FtNext() % 512u) - 128;
        FtI(FogLerpInteger(FromInt, ToInt, &U));
        FtD(ComputeLightColor(FromInt, ToInt, &U));
        FtI(IsLightInterpolationComplete(&U));
        InterpolateLightDirection(R, From, To, &U);
        FtEmit(R, 3);
        LerpSpatialPosition(R, From, To, &U);
        FtEmit(R, 3);
        InterpolateFloorHeight(&From[0], &To[0], &U, &Value);
        FtF(Value);
        float Applied = FtDyadic(1 << 16, 8);
        float Delta = 0.0f;
        const float Angle = FtDyadic(1 << 16, 8);
        AccumulateAxisDelta(&U, &Angle, &Applied, &Delta);
        FtF(Applied);
        FtF(Delta);
        FtI(ShouldSaveNonzeroFloat(&From[0]));
    }

    FtGroup("scene.compact_light");
    for (int Index = 0; Index < 400; ++Index)
    {
        unsigned char Source[0x28];
        unsigned char Target[0x68];
        std::memset(Source, 0, sizeof(Source));
        std::memset(Target, 0, sizeof(Target));
        WriteRetailInt(Source, 0x00, static_cast<int>(FtNext() % 256u));
        WriteRetailInt(Source, 0x04, static_cast<int>(FtNext() % 256u));
        WriteRetailInt(Source, 0x08, static_cast<int>(FtNext() % 256u));
        WriteRetailFloat(Source, 0x18, (Index % 7) == 0 ? 0.0f : FtDyadic(1 << 20, 8) + 4096.0f);
        WriteRetailFloat(Source, 0x1c, FtDyadic(1 << 16, 8)); // cutoff in degrees, both signs
        WriteRetailInt(Source, 0x24, (Index % 5) == 0 ? 1 : 0);
        ConvertCompactLightRetail(Source, Target);
        FtI(ReadRetailInt(Target, 0));
        for (unsigned int Offset = 4; Offset < sizeof(Target); Offset += 4)
            FtF(ReadRetailFloat(Target, Offset));
    }

    FtGroup("scene.axis_rotation");
    for (int Index = 0; Index < 600; ++Index)
    {
        FQuaternion Base;
        FtRandom(&Base.W, 4, 65536, 16);
        if (Base.W == 0.0f && Base.X == 0.0f && Base.Y == 0.0f && Base.Z == 0.0f)
            Base.W = 1.0f;
        const float Degrees = FtDyadic(1 << 18, 8); // [-1024, 1024] degrees
        float Orientation[9];
        std::memset(Orientation, 0, sizeof(Orientation));
        ApplyAxisRotFpu(Orientation, Base, Index % 7, &Degrees);
        FtEmit(Orientation, 9);
    }

    FtGroup("scene.progress");
    {
        IParamCurve* Curve = static_cast<IParamCurve*>(ThornCreateParamCurve("CatmullRomPCurve", false));
        Curve->Slot4Replace(0, 0.0f, 0.0f, 0.0f, 0.0f);
        Curve->Slot4Replace(1, 1.0f, 1.0f, 0.0f, 0.0f);
        Curve->AddKey(0.25f, 0.75f, 0.0f, 0.0f);
        Curve->AddKey(0.625f, 0.125f, 0.0f, 0.0f);
        float Last = 0.0f;
        for (int Index = 0; Index < 800; ++Index)
        {
            const float T = FtFraction();
            FThornExtendedProgress Progress;
            Curve->EvaluateToExtended(&T, &Progress);
            float Stored = 0.0f;
            StoreAnimTValue(&Progress, &Stored);
            FtF(Stored);
            if ((Index % 16) == 0)
                Last = FtFraction();
            float Rounded = 0.0f;
            float Scale = 0.0f;
            SpatialWrapScale(&Last, &Progress, &Rounded, &Scale);
            FtF(Rounded);
            FtF(Scale);
            FtF(Last);
            float Target[4], Captured[4], Result[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            FtRandom(Target, 4, 1 << 20, 8);
            FtRandom(Captured, 4, 1 << 20, 8);
            InterpolateCameraProps(Result, Target, Captured, &Progress, static_cast<int>(FtNext() % 16u));
            FtEmit(Result, 4);
        }
        Curve->Release();
    }

    FtGroup("scene.event_progress");
    {
        IParamCurve* Curve = static_cast<IParamCurve*>(ThornCreateParamCurve("CatmullRomPCurve", false));
        Curve->Slot4Replace(0, 0.0f, 0.0f, 0.0f, 0.0f);
        Curve->Slot4Replace(1, 1.0f, 1.0f, 0.0f, 0.0f);
        Curve->AddKey(0.375f, 0.875f, 0.0f, 0.0f);
        // No curve, a curve on a plain event, a curve on a path event (which has StartPercent).
        for (int Variant = 0; Variant < 3; ++Variant)
        {
            FThornEvent Event(Variant == 2 ? kThornTypePathAnim : kThornTypeFogPropAnim);
            for (int Index = 0; Index < 400; ++Index)
            {
                Event.Desc.StartMs = static_cast<int>(FtNext() % 5000u);
                Event.Desc.DurationMs = (Index % 25) == 0 ? 0 : 1 + static_cast<int>(FtNext() % 20000u);
                Event.ParamCurve = Variant == 0 ? nullptr : Curve;
                Event.PcurvePeriod = (Index & 1) != 0 ? 0 : 1 + static_cast<int>(FtNext() % 3000u);
                const int Time = Event.Desc.StartMs + 1 + static_cast<int>(FtNext() % 20000u);
                FtF(Event.EvaluateProgress(Time));
                FtF(Event.EvaluateProgressNoPeriodWrap(Time));
                FThornExtendedProgress Progress;
                float Stored = 0.0f;
                Event.EvaluateProgressExtended(Time, &Progress, true);
                StoreAnimTValue(&Progress, &Stored);
                FtF(Stored);
                Event.EvaluateProgressExtended(Time, &Progress, false);
                StoreAnimTValue(&Progress, &Stored);
                FtF(Stored);
                float Scale = 0.0f;
                Event.FloorWrapLast = FtFraction();
                FloorWrapScale(&Event, &Progress, &Scale);
                FtF(Scale);
                FtF(Event.FloorWrapLast);
                if (Variant == 2)
                {
                    Event.StartPercent = FtFraction();
                    FtF(Event.EvaluateControlBackedCurve((Index % 10) == 0 ? 0.0f : FtFraction(), Time));
                }
            }
            Event.ParamCurve = nullptr;
        }
        Curve->Release();
    }
}
