#include "DevOverlay.h"
#include "analyzer_playtest.h"
#include "playtest_trace.h"
#include "../client_playtest.h"
#include "../../../thirdparty/imgui/backends/imgui_impl_dx11.h"
#include "../../../thirdparty/imgui/backends/imgui_impl_win32.h"
#include "../../../thirdparty/imgui/imgui.h"
#include "../input_manager.h"
#include "../client_display_version.h"
#include "../ui/PlayerMenus.h"
#include "../settings_registry.h"
#include "SettingsPage.h"
#include "../main_command_handler.h"
#include "../menu_keymap_config.h"
#include "OverlayModel.h"
#include "PerformancePage.h"
#include "ShipSpeedsPage.h"
#include "render/IRenderPipeline.h"
#include "render/IRenderPipelineNative.h"
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM,
                                                             LPARAM);
namespace {
IRenderPipelineNative *native = nullptr;
IRenderPipeline *owner = nullptr;
HWND window = nullptr;
bool opened = false;
double timeScale = 1;
bool reloadMenus = false;
bool comparisonCapture = false;
std::filesystem::path capturePrefix;
uint64_t captureRequestFrame = 0;
const char* playtestNotice = nullptr;
ULONGLONG noticeUntil = 0;
dev::SettingsPage settingsPage;
std::mutex logMutex;
std::deque<std::string> lines;
std::vector<dev::Command> pending;
dev::PerformanceModel performance;
dev::ShipSpeedsPage shipSpeeds;
FRpRendererStats displayStats{};
std::vector<std::string> displayLines;
uint64_t nextDisplayRefresh=0;
void(__cdecl *previousDump)(int, const char *, ...) = nullptr;
void AddLine(const std::string &line) {
  std::lock_guard<std::mutex> guard(logMutex);
  if (lines.size() >= 512)
    lines.pop_front();
  lines.push_back(line.substr(0, 4095));
}
void __cdecl LogHook(int flags, const char *format, ...) {
  char text[4096];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  text[sizeof(text) - 1] = 0;
  AddLine(text);
  if (previousDump)
    previousDump(flags, "%s", text);
}
void Draw(void *) {
  player_ui::Render();
  const bool showNotice = playtestNotice && GetTickCount64() < noticeUntil;
  if (!native || (!opened && !showNotice))
    return;
  ImGui_ImplDX11_NewFrame();
  ImGui_ImplWin32_NewFrame();
  ImGui::GetIO().MouseDrawCursor = opened;
  ImGui::NewFrame();
  if (showNotice) {
    const ImVec2 size = ImGui::CalcTextSize(playtestNotice);
    const ImVec2 pos((ImGui::GetIO().DisplaySize.x - size.x) * 0.5f, ImGui::GetIO().DisplaySize.y * 0.78f);
    auto* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(ImVec2(pos.x - 12, pos.y - 6), ImVec2(pos.x + size.x + 12, pos.y + size.y + 6),
                        IM_COL32(4, 12, 24, 220), 4);
    draw->AddText(pos, IM_COL32(220, 240, 255, 255), playtestNotice);
  }
  if (opened) {
  ImGui::SetNextWindowSize(ImVec2(1020, 720), ImGuiCond_FirstUseEver);
  if (ImGui::Begin("Freelancer developer tools (F10)", &opened)) {
    const auto& stats=displayStats;
    if(ImGui::BeginTabBar("DeveloperPages")){
    if(ImGui::BeginTabItem("Performance")){
      if (ImGui::Button("Capture Classic and Modern flight view"))
        DevOverlayRequestComparisonCapture();
      dev::DrawPerformance(performance);
      ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Ship speeds")){shipSpeeds.Draw();ImGui::EndTabItem();}
    if (ImGui::BeginTabItem("Settings")) {
      if (ImGui::Button("Reload RmlUi documents")) reloadMenus = true;
      settingsPage.Draw();
      ImGui::EndTabItem();
    }
    if(ImGui::BeginTabItem("Console")){
    auto &io = ImGui::GetIO();
    ImGui::Text("%.1f FPS | %.2f ms | %u x %u | time scale %.2f", io.Framerate,
                1000.0f / io.Framerate, stats.width, stats.height, timeScale);
    ImGui::Text("Draws (total): %llu | shader variants: %u | compiles: %u",
                static_cast<unsigned long long>(stats.drawCalls),
                stats.shaderVariants, stats.shaderCompiles);
    ImGui::Text("Textures: %.2f MiB | CPU copies: %.2f MiB | warm-up: %.2f ms",
                stats.textureBytes / 1048576.0,
                stats.retainedCpuBytes / 1048576.0, stats.warmupMilliseconds);
    ImGui::Separator();
    if (ImGui::BeginChild("Log", ImVec2(0, -40), ImGuiChildFlags_Borders)) {
      for (const auto &line : displayLines)
        ImGui::TextUnformatted(line.c_str());
      if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20)
        ImGui::SetScrollHereY(1);
    }
    ImGui::EndChild();
    static char command[256]{};
    if (ImGui::InputText("Command", command, sizeof(command),
                         ImGuiInputTextFlags_EnterReturnsTrue)) {
      if(pending.size()<16){ AddLine(std::string("> ") + command); pending.push_back(dev::ParseCommand(command)); }
      else AddLine("Command queue full; retry the command.");
      command[0] = 0;
      ImGui::SetKeyboardFocusHere(-1);
    }
    ImGui::EndTabItem();}
    ImGui::EndTabBar();}
  }
  ImGui::End();
  }
  ImGui::Render();
  ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
  if (!opened) {
    ImGui::GetIO().ClearInputKeys();
    ImGui::GetIO().ClearInputMouse();
  }
}
} // namespace

namespace {
const std::filesystem::path& RecorderDirectory() {
  static const std::filesystem::path session = []() -> std::filesystem::path {
    wchar_t directory[2048]{};
    const DWORD length = GetEnvironmentVariableW(L"FL_PLAYTEST_DIR", directory, ARRAYSIZE(directory));
    if (!length || length >= ARRAYSIZE(directory))
      return {};
    const auto attrs = GetFileAttributesW(directory);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
      return {};
    std::filesystem::path path(directory);
    std::ifstream marker(path / "managed.txt");
    std::string tag;
    if (!std::getline(marker, tag) || tag != "Freelancer native diagnostics v1")
      return {};
    return path;
  }();
  return session;
}

void PublishCaptureResult(const FRpPairedCaptureResult& result) {
  const bool success = SUCCEEDED(result.result[0]) && SUCCEEDED(result.result[1]);
  analyzer::PlaytestNote note{analyzer::PlaytestNoteKind::Capture};
  note.data[0] = success;
  for (unsigned i = 0; i < 2; ++i) {
    note.data[1 + i] = static_cast<uint32_t>(result.result[i]);
    note.data[4 + 2 * i] = static_cast<uint32_t>(result.finishedQpc[i]);
    note.data[5 + 2 * i] = static_cast<uint32_t>(result.finishedQpc[i] >> 32);
  }
  note.data[8] = static_cast<uint32_t>(captureRequestFrame);
  note.data[9] = static_cast<uint32_t>(captureRequestFrame >> 32);
  strncpy_s(note.text, capturePrefix.filename().string().c_str(), _TRUNCATE);
  FlAnalyzerPlaytestNote(&note, sizeof(note));
  AddLine(success ? "Classic and Modern PNGs saved in the recorder session."
                  : "Comparison PNG capture failed. Check the recorder session.");
  DevOverlayShowPlaytestNotice(success ? "Capture saved" : "Capture failed");
  capturePrefix.clear();
}
}

bool DevOverlayBeginComparisonCapture() {
  if (!comparisonCapture)
    return false;
  comparisonCapture = false;
  const auto& session = RecorderDirectory();
  if (!native || session.empty()) {
    DevOverlayShowPlaytestNotice("Recorder unavailable");
    return false;
  }
  SYSTEMTIME now{};
  GetLocalTime(&now);
  char stamp[32];
  std::snprintf(stamp, sizeof(stamp), "%04u%02u%02u-%02u%02u%02u-%03u",
                now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
                now.wSecond, now.wMilliseconds);
  capturePrefix = session / (std::string("flight-") + kClientDisplayVersionUtf8 + "-" + stamp);
  analyzer::CaptureContext frame{};
  FlAnalyzerCaptureContext(&frame, sizeof(frame));
  captureRequestFrame = frame.frame;
  const auto hr = native->BeginPairedCapture(capturePrefix.c_str());
  if (FAILED(hr)) {
    FRpPairedCaptureResult result{{hr, hr}, {}};
    PublishCaptureResult(result);
    return false;
  }
  BeginClientCapturePacing();
  return true;
}

void DevOverlayCopyComparisonView(bool modern) {
  const auto hr = native->CopyPairedCaptureView(modern);
  if (FAILED(hr))
    native->CancelPairedCapture(hr);
}

void DevOverlayRequestComparisonCapture() {
  if (comparisonCapture || !capturePrefix.empty()) {
    DevOverlayShowPlaytestNotice("Capture busy");
    return;
  }
  comparisonCapture = true;
}

void DevOverlayShowPlaytestNotice(const char* text) {
  playtestNotice = text;
  noticeUntil = GetTickCount64() + 2200;
}

void DevOverlayInitialize(HWND hwnd, IRenderPipeline *pipeline) {
  if (owner == pipeline && native)
    return;
  DevOverlayShutdown();
  if (!pipeline ||
      pipeline->QueryInterface(RpNativeInterface,
                               reinterpret_cast<void **>(&native)) < 0)
    return;
  if (!native->GetNativeDevice() || !native->GetNativeContext()) {
    native->Release();
    native = nullptr;
    return;
  }
  RecorderDirectory();
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  auto &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  if (!ImGui_ImplWin32_Init(hwnd)) {
    ImGui::DestroyContext();
    native->Release();
    native = nullptr;
    return;
  }
  if (!ImGui_ImplDX11_Init(native->GetNativeDevice(),
                           native->GetNativeContext())) {
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    native->Release();
    native = nullptr;
    return;
  }
  owner = pipeline;
  window = hwnd;
  previousDump = FDUMP;
  FDUMP = LogHook;
  player_ui::Initialize(hwnd, *native);
  native->SetOverlayCallback(Draw, nullptr);
  AddLine(
      "F10 opens/closes this overlay. Alt+Tab remains available. Type help.");
}
void DevOverlayShutdown() {
  comparisonCapture = false;
  if (native) {
    if (!capturePrefix.empty()) {
      native->CancelPairedCapture(HRESULT_FROM_WIN32(ERROR_CANCELLED));
      FRpPairedCaptureResult result{};
      if (native->PollPairedCapture(&result, true))
        PublishCaptureResult(result);
    }
    native->SetOverlayCallback(nullptr, nullptr);
    player_ui::Shutdown();
    if (FDUMP == LogHook)
      FDUMP = previousDump;
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    native->Release();
    native = nullptr;
  }
  owner = nullptr;
  window = nullptr;
  opened = false;
  pending.clear();
  shipSpeeds.Reset();
}
bool DevOverlayHandleMessage(const MSG &msg) {
  if (msg.message == WM_INPUT) return false; // window decodes once, then routes through overlay
  if (!native)
    return false;
  if ((msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) &&
      msg.wParam == VK_F10) {
    if (!(msg.lParam & (1LL << 30))) {
      if (!opened)
        ClientInputReleaseForUi();
      opened = !opened;
      ImGui::GetIO().ClearInputKeys();
      ImGui::GetIO().ClearInputMouse();
    }
    return true;
  }
  if ((msg.message == WM_KEYUP || msg.message == WM_SYSKEYUP) &&
      msg.wParam == VK_F10)
    return true;
  if(performance.shortcut && msg.wParam==WPARAM(VK_F1+performance.shortcut-1) && (msg.message==WM_KEYDOWN || msg.message==WM_KEYUP)){
    if(msg.message==WM_KEYDOWN && !(msg.lParam&(1LL<<30)))performance.Queue(analyzer::Action::Toggle);
    return true;
  }
  if (!opened && HandleClientPlaytestKey(msg)) return true;
  if (opened || msg.message == WM_KILLFOCUS || msg.message == WM_SETFOCUS)
    ImGui_ImplWin32_WndProcHandler(msg.hwnd, msg.message, msg.wParam, msg.lParam);
  return dev::CaptureMessage(opened, msg.message, msg.wParam, msg.lParam);
}
bool DevOverlayCapturesMouse() { return native && opened; }
void DevOverlayPollCapture() {
  if (native && !capturePrefix.empty()) {
    playtest::SlowScope timing("paired_readback", "pre_limiter");
    FRpPairedCaptureResult result{};
    if (native->PollPairedCapture(&result, false))
      PublishCaptureResult(result);
  }
}

void DevOverlayTick() {
  settingsPage.Tick();
  if (reloadMenus) {
    reloadMenus = false;
    player_ui::Reload();
  }
  shipSpeeds.Tick(opened);
  performance.Tick(opened);
  LARGE_INTEGER now,freq;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&freq);
  if(opened && uint64_t(now.QuadPart)>=nextDisplayRefresh){
    nextDisplayRefresh=now.QuadPart+freq.QuadPart/10;
    if(native)native->GetRendererStats(&displayStats);
    std::lock_guard<std::mutex> guard(logMutex);displayLines.assign(lines.begin(),lines.end());
  }
  auto commands = std::move(pending);
  pending.clear();
  for (auto &command : commands)
    switch (command.kind) {
    case dev::CommandKind::Performance:
      performance.Queue(static_cast<analyzer::Action>(command.analyzerRequest.action),command.analyzerRequest.seconds,command.analyzerRequest.value,command.analyzerRequest.text);
      AddLine("Analyzer command queued; see Performance control status.");break;
    case dev::CommandKind::PerformanceKey:
      settings::Client().Set("analyzer_shortcut", settings::Choice{command.value ? int(command.value)-5 : 0});
      settings::SaveClientSettings();
      AddLine("Analyzer shortcut updated.");
      break;
    case dev::CommandKind::Help:
      AddLine("help | quit (leave session) | screenshot | timescale 0.1..4");
      AddLine("pa start [overview|focused] | pa stop | pa export | pa arm [ms] | pa bookmark text | pa scene text | pa settings text | pa key 0/6..9");
      AddLine("Time scale affects client/server frame updates, including "
              "world/UI animation; overlay timing stays real time.");
      break;
    case dev::CommandKind::Quit:
      SetClientQuitRequested(true);
      break;
    case dev::CommandKind::Screenshot:
      AddLine(TakeClientScreenShot() < 0
                  ? "Screenshot failed."
                  : "Screenshot saved to the game's screenshot folder.");
      break;
    case dev::CommandKind::Timescale:
      settings::Client().Set("time_scale", double(command.value));
      AddLine("Time scale: " + std::to_string(timeScale));
      break;
    default:
      AddLine(command.error);
      break;
    }
}
double DevOverlayTimeScale() { return native ? timeScale : 1; }

void DevOverlaySetTimeScale(double value) { timeScale = value; }
void DevOverlaySetAnalyzerKey(int key) { performance.shortcut = key; }
