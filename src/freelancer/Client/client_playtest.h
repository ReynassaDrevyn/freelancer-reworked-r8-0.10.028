#pragma once

#include <windows.h>

void StartClientPlaytestRecording();
void RecordClientPlaytestFrame(bool presentAllowed);
bool TakeClientPlaytestDrawStateRequest();
struct ICamera;
namespace analyzer { struct PlaytestNote; }
bool SendClientPlaytestCamera(const analyzer::PlaytestNote& note, ICamera& camera);
void RecordClientPlaytestCamera(ICamera* camera);
bool HandleClientPlaytestKey(const MSG& message);
void NoteClientPlaytestShot();
void NoteClientPlaytestDamage();
void SetClientPlaytestHeapInventory(bool enable);
void BeginClientCapturePacing();
