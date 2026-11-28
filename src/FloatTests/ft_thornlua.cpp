// Freelancer Reworked: float-switch checks -- number conversions of Thorn/ThornLua.cpp.
// The source file is included so its unnamed-namespace functions can be called directly;
// tools/verify_float_switch.py leaves ThornLua.cpp out of the link for that reason.
// FtRunLuaVm must have opened the Lua state before this runs.

#include "../Thorn/ThornLua.cpp"

#include "ft_emit.h"

namespace
{
    lua_Object FtNumberObject(double Value)
    {
        lua_pushnumber(Value);
        return lua_pop();
    }
}

void FtRunThornLua()
{
    FtGroup("thornlua.conversions");
    for (int Index = 0; Index < 1500; ++Index)
    {
        lua_beginblock();
        // Quarter steps cover exact integers, halves and both signs.
        const double Number = static_cast<double>(FtDyadic(1 << 22, 2));
        const lua_Object Object = FtNumberObject(Number);
        FtI(LuaNumberToRetailInt(Object));
        FtI(LuaMillisecondsToRetailInt(FtNumberObject(static_cast<double>(FtDyadic(1 << 20, 10)))));
        FtI(ReadSceneStartMilliseconds(FtNumberObject(static_cast<double>(FtDyadic(1 << 20, 10)))));
        FtI(ReadFogByte(FtNumberObject((Index % 3) == 0 ? 0.0 : Number)));
        FtI(IsIkLuaNumberNonzero(FtNumberObject((Index % 4) == 0 ? 0.0 : Number)));
        float Source[3];
        for (float& Word : Source)
            Word = FtDyadic(1 << 20, 4);
        int Integers[3] = {0, 0, 0};
        StoreLightColorIntegers(Source, Integers);
        FtI(Integers[0]);
        FtI(Integers[1]);
        FtI(Integers[2]);
        int Ambient[3] = {0, 0, 0};
        StoreSceneAmbientIntegers(Source, Ambient);
        FtI(Ambient[0]);
        FtI(Ambient[1]);
        FtI(Ambient[2]);
        lua_endblock();
    }
}
