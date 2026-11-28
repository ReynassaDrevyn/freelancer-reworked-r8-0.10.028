#pragma once

#include <windows.h>

struct IRenderPipelineNative;
namespace player_ui {
void Initialize(HWND window, IRenderPipelineNative& pipeline);
void Shutdown();
void Render();
bool HandleMessage(const MSG& message);
bool CapturesInput();
bool ShowFront(bool newGame);
bool ShowPause(bool canSave);
bool ShowOptions(bool inFlight);
int TakeFrontAction();
void CloseFront();
void Reload();
void SetUiScale(float value);
void SetPointerScale(float value);
}
