#pragma once
#include <windows.h>
#include <filesystem>
struct IRenderPipeline;
void DevOverlayInitialize(HWND window, IRenderPipeline *pipeline);
void DevOverlayShutdown();
bool DevOverlayHandleMessage(const MSG &message);
bool DevOverlayCapturesMouse();
void DevOverlayTick();
void DevOverlayPollCapture();
bool DevOverlayBeginComparisonCapture();
void DevOverlayCopyComparisonView(bool modern);
void DevOverlayRequestComparisonCapture();
void DevOverlayShowPlaytestNotice(const char* text);
double DevOverlayTimeScale();

void DevOverlaySetTimeScale(double value);
void DevOverlaySetAnalyzerKey(int key);
