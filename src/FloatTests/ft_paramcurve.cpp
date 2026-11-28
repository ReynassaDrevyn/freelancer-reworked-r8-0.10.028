// Freelancer Reworked: float-switch checks -- Thorn parameter curves through the public interface.

#include "ft_emit.h"

#include "../Thorn/Thorn.h"

#include <cstdio>

void FtRunParamCurve()
{
    struct FCase
    {
        const char* Factory;
        bool bSecondLinear;
    };
    static const FCase Cases[] = {
        {"CatmullRomPCurve", false}, {"ThornParamCurve", false}, {"LinearPCurve", false},
        {"ThornLPCurve", false},     {"SmoothPCurve", false},    {"StepPCurve", false},
        {"LinearPCurve", true},      {"RampUpPCurve", false},    {"RampDownPCurve", false},
        {"BumpOutPCurve", false},    {"BumpInPCurve", false},    {"FreeFormPCurve", false},
    };
    for (const FCase& Case : Cases)
    {
        char Name[64];
        std::snprintf(Name, sizeof(Name), "paramcurve.%s%s", Case.Factory, Case.bSecondLinear ? ".hermite" : "");
        FtGroup(Name);
        for (int Trial = 0; Trial < 12; ++Trial)
        {
            IParamCurve* Curve = static_cast<IParamCurve*>(ThornCreateParamCurve(Case.Factory, Case.bSecondLinear));
            if (Curve == nullptr)
            {
                FtI(-1000);
                continue;
            }
            // Trial 0 keeps the two default endpoint keys only.
            FtI(Curve->Slot4Replace(0, 0.0f, FtDyadic(1 << 12, 8), FtDyadic(1 << 10, 8), FtDyadic(1 << 10, 8)));
            FtI(Curve->Slot4Replace(1, 1.0f, FtDyadic(1 << 12, 8), FtDyadic(1 << 10, 8), FtDyadic(1 << 10, 8)));
            const int KeyCount = Trial == 0 ? 0 : 1 + static_cast<int>(FtNext() % 9u);
            for (int Key = 0; Key < KeyCount; ++Key)
            {
                const float Time = static_cast<float>(1 + static_cast<int>(FtNext() % 255u)) / 256.0f;
                FtI(Curve->AddKey(Time, FtDyadic(1 << 12, 8), FtDyadic(1 << 10, 8), FtDyadic(1 << 10, 8)));
            }
            // Out-of-range and endpoint times exercise the reject / replace paths.
            FtI(Curve->AddKey(-0.25f, 1.0f, 0.0f, 0.0f));
            FtI(Curve->AddKey(1.5f, 1.0f, 0.0f, 0.0f));
            FtI(static_cast<long long>(Curve->GetKeyCount()));
            for (int Step = -8; Step <= 264; ++Step)
                FtF(Curve->Evaluate(static_cast<float>(Step) / 256.0f));
            for (int Step = 0; Step < 24; ++Step)
            {
                const int Elapsed = static_cast<int>(FtNext() % 100000u);
                const int Period = 1 + static_cast<int>(FtNext() % 5000u);
                FtF(Curve->Slot12WrapEvaluate(Elapsed, Period));
            }
            Curve->Release();
        }
    }
}
