#pragma once

#include "performance_analyzer.h"
#include "render/draw_state.h"

namespace analyzer {
enum class PlaytestPhase : uint32_t { Loading, Flight, Combat, Docked, Inactive };
enum class PlaytestNoteKind : uint32_t { Settings, Context, Marker, Capture };
struct PlaytestNote {
    PlaytestNoteKind kind{};
    uint32_t data[12]{};
    char text[128]{};
};
struct PlaytestCameraPose {
    float position[3]{}, orientation[9]{};
    float halfFovXDegrees = 0, halfFovYDegrees = 0;
    int viewport[4]{};
    unsigned surface[2]{};
    char systemNickname[64]{};
};
// The existing note entry point also accepts this marker-only extension.
struct PlaytestCameraMarker {
    PlaytestNote note;
    PlaytestCameraPose camera;
};
}

extern "C" {
FL_ANALYZER_API bool __cdecl FlAnalyzerStartPlaytest();
FL_ANALYZER_API bool __cdecl FlAnalyzerPlaytestNote(const analyzer::PlaytestNote*, uint32_t bytes);
FL_ANALYZER_API bool __cdecl FlAnalyzerPlaytestDrawState(const FPlaytestDrawState*, uint32_t bytes);
}
