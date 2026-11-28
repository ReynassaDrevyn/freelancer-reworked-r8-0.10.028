#pragma once
#include <string>
#include <windows.h>
#include "analyzer_view.h"
namespace dev {
enum class CommandKind { Invalid, Help, Quit, Screenshot, Timescale, Performance, PerformanceKey };
struct Command {
  CommandKind kind = CommandKind::Invalid;
  float value = 1;
  std::string error;
  analyzer::Request analyzerRequest{};
};
Command ParseCommand(const std::string &text);
// Overlay is modal for game input. OS window/focus messages and Alt+Tab/Alt+F4
// always remain available, including before ImGui has rendered its first frame.
bool CaptureMessage(bool open, UINT message, WPARAM key, LPARAM flags);
} // namespace dev
