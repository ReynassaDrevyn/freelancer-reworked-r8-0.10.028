// Renders the production startup image through ximage and RP11 without opening a window.
#include "../src/freelancer/Client/image.h"
#include "../src/freelancer/Client/startup_splash.h"
#include "../src/freelancer/Client/dataconfig_progress.h"
#include "../src/freelancer/Client/globals.h"
#include "../src/freelancer/Client/screen_quad_state.h"
#include "../src/freelancer/Client/win3d_immediate.h"
#include "render/IRenderPipeline.h"
#include "../src/RP11/RP11.h"
#include "DALib.h"
#include "dacom.h"

#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

unsigned G_RenderSurfaceWidth = 1920;
unsigned G_RenderSurfaceHeight = 1080;
DisplaySettings g_display{};
const FIntroConfigState* GetIntroConfigState()
{
    static FIntroConfigState state{};
    return &state;
}

struct I3DMathEngine;
struct FVector;
struct FMatrix;

// The startup picture uses the orthographic path. Unrelated world math is unreachable.
I3DMathEngine* Acquire3DMathEngine() { std::abort(); }
I3DMathEngine* Win3DTransformMathEngine() { std::abort(); }
int GetGameOption(int) { std::abort(); }
void Win3DBindModelview(void*, const float*) { std::abort(); }
void ScaleVec3(float*, const float*, float) { std::abort(); }
void Win3DTransformByMatrix(FVector&, const FMatrix&, const FVector&) { std::abort(); }
double GetClientElapsedTime() { std::abort(); }

void Log(int, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
}

int main(int argc, char** argv)
{
    assert(argc == 3);
    const HWND window = CreateWindowExW(0, L"STATIC", L"Startup image fixture", WS_OVERLAPPED,
                                        0, 0, 64, 64, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    assert(window && !IsWindowVisible(window));
    FDUMP = Log;
    FatalErrorFn = [](unsigned, const char* message) { std::cerr << message << '\n'; std::abort(); };
    CriticalWarningFn = [](unsigned, const char* message) { std::cerr << message << '\n'; return false; };
    assert(DALib::Startup(window, argv[2]));
    assert(DALib::Pipeline);
    DALib::OpenData("../DATA");
    assert(DALib::Data);
    auto& pipeline = *DALib::Pipeline;

    Image splash;
    const std::pair<unsigned, unsigned> sizes[] = {
        {1920, 1080}, {2560, 1440}, {3840, 2160}, {3440, 1440},
        {1920, 1200}, {5760, 1620}, {1600, 1200}
    };
    for (const auto& [width, height] : sizes)
    {
        G_RenderSurfaceWidth = width;
        G_RenderSurfaceHeight = height;
        Rp11Mode mode{};
        mode.Width = width;
        mode.Height = height;
        mode.Format = 32;
        mode.BufferCount = 2;
        assert(SUCCEEDED(pipeline.CreateBuffers(window, reinterpret_cast<int*>(&mode), nullptr)));
        assert(SUCCEEDED(pipeline.ResetRenderStatesToDefaults()));
        Win3DSetViewport(nullptr, __FILE__, __LINE__);
        assert(splash.LoadStartupSplash());
        assert(SUCCEEDED(pipeline.BeginScene()));
        splash.DrawStartupSplash();
        assert(SUCCEEDED(pipeline.EndScene()));
        FRpTextureLock locked{};
        assert(SUCCEEDED(pipeline.LockBuffer(&locked)));
        assert(locked.Pixels && locked.Width == width && locked.Height == height);

        const auto name = std::to_string(width) + "x" + std::to_string(height) + ".bgra";
        std::ofstream output(std::filesystem::path(argv[1]) / name, std::ios::binary);
        const auto* pixels = static_cast<const char*>(locked.Pixels);
        for (unsigned y = 0; y < height; ++y)
            output.write(pixels + size_t(y) * locked.Pitch, size_t(width) * 4);
        assert(output.good());
        assert(SUCCEEDED(pipeline.UnlockBuffer()));
        splash.Release();
        ScreenQuadResetDrawBatchCache();
        std::cout << "Rendered " << width << "x" << height << '\n';
    }
    DALib::CloseData();
    DALib::Shutdown(window);
    DestroyWindow(window);
}
