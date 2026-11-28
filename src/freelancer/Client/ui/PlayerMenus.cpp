#define NOMINMAX
#include "PlayerMenus.h"
#include "RmlRenderer.h"

#include "../client_display_version.h"
#include "../globals.h"
#include "../hud_command_dispatch.h"
#include "../ids_strings.h"
#include "../input_manager.h"
#include "../menu_keymap_config.h"
#include "../nn_modal.h"
#include "../nn_pause.h"
#include "../perf_options.h"
#include "../settings_registry.h"
#include "../dev/DevOverlay.h"
#include "common_ini.h"
#include "performance_analyzer.h"
#include "render/IRenderPipelineNative.h"

#include <RmlUi/Core/Factory.h>
#include <windowsx.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <sstream>
#include <vector>

#undef GetNextSibling

// The native load/save window header also declares the legacy IFont interface.
void OpenNnLoadSave(int mode);

namespace player_ui {
namespace {
constexpr char root[] = "../DATA_EXTRA/UI/";
constexpr const char* categories[] = {"General", "Controls", "Performance", "Audio", "Credits"};
enum class Screen { Hidden, Main, NewGame, Exit, Options, Pause, PauseQuit };
Screen screen = Screen::Hidden;
HWND window = nullptr;
IRenderPipelineNative* native = nullptr;
Rml::Context* context = nullptr;
Rml::ElementDocument* document = nullptr;
std::unique_ptr<Renderer> renderer;
Rml::CompiledGeometryHandle cursor = 0;
bool initialized = false, inFlight = false, layoutDirty = false;
float uiScale = 1.f, pointerScale = 0.85f;
std::optional<unsigned char> gameMenuCursor;
bool pauseCanSave = false;
bool optionsFromPause = false;
int nextAction = 0, tab = 0;
const char* fontFamily = "Agency FB";
Rml::Vector2i dimensions{};
Rml::Vector2f mouse{};
bool mouseKnown = false;
std::vector<std::pair<std::string, settings::Value>> priorOptions;
struct KeyRow {
    unsigned id;
    unsigned label;
    int group;
};
std::vector<KeyRow> keys;
unsigned captureId = 0;
int captureSlot = 0;

class System final : public Rml::SystemInterface {
    double GetElapsedTime() override { return GetTickCount64() / 1000.0; }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        if (type <= Rml::Log::LT_WARNING)
            FDUMP(0x100002, "RmlUi: %s", message.c_str());
        return true;
    }
} systemInterface;

std::string Escape(const std::string& input)
{
    std::string escaped;
    for (char c : input)
    {
        switch (c)
        {
        case '&': escaped += "&amp;"; break;
        case '<': escaped += "&lt;"; break;
        case '>': escaped += "&gt;"; break;
        case '"': escaped += "&quot;"; break;
        default: escaped += c; break;
        }
    }
    return escaped;
}

std::string Utf8(const wchar_t* text)
{
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (bytes < 2)
        return {};
    std::string result(bytes, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), bytes, nullptr, nullptr);
    result.pop_back();
    return result;
}

std::string Label(unsigned id)
{
    wchar_t text[512]{};
    GetIdsStringWWithRawFallback(id, text, _countof(text));
    return Utf8(text);
}

std::string Button(const std::string& action, const std::string& label,
                   const std::string& css = {}, bool disabled = false)
{
    const bool chrome = css.find("menu-option") != std::string::npos;
    return "<button class=\"" + css + "\" data-action=\"" + Escape(action) + "\"" +
        (disabled ? " disabled=\"disabled\"" : "") + ">" +
        (chrome ? "<span class=\"point\"></span><span class=\"corner nw\"></span>"
                  "<span class=\"corner ne\"></span><span class=\"corner sw\"></span>"
                  "<span class=\"corner se\"></span>" : "") + "<span>" + Escape(label) + "</span></button>";
}

void LoadKeyRows()
{
    keys.clear();
    INI_Reader reader;
    if (!reader.open("../DATA/interface/keylist.ini", false))
        return;
    int group = 0;
    while (reader.read_header())
    {
        if (reader.is_header("Group"))
        {
            while (reader.read_value())
                if (reader.is_value("group_num"))
                    group = reader.get_value_int(0);
        }
        else if (reader.is_header("Key"))
        {
            while (reader.read_value())
            {
                if (!reader.is_value("id"))
                    continue;
                if (const auto* command = FindKeyCmdByNickname(reader.get_value_string()))
                    keys.push_back({command->NicknameId, command->IdsName, group});
            }
        }
    }
}

std::string KeyName(unsigned id, unsigned slot)
{
    FKeyBindingLookup binding{};
    if (!KeyMapFindCommandBinding(id, &binding, slot))
        return "Unbound";
    wchar_t name[96]{};
    KeyMapFormatBindingName(&binding, name, _countof(name));
    return Utf8(name);
}

std::string BindingRows()
{
    std::string rml = "<h2 class=\"section\">Key bindings</h2>"
                      "<div class=\"row\"><span class=\"row-label\">Switch graphics preset in flight</span><span class=\"value\">F11</span></div>"
                      "<div class=\"row\"><span class=\"row-label\">Mark playtest moment</span><span class=\"value\">F12</span></div>";
    const char* groups[] = {"Flight", "Combat", "Interface"};
    int group = -1;
    for (const auto& row : keys)
    {
        if (group != row.group && row.group >= 0 && row.group < 3)
        {
            group = row.group;
            rml += "<h3>" + std::string(groups[group]) + "</h3>";
        }
        rml += "<div class=\"row\"><span class=\"row-label\">" + Escape(Label(row.label)) +
               "</span><div class=\"value binding-values\">";
        for (int slot = 0; slot < 2; ++slot)
        {
            const std::string data = "bind:" + std::to_string(row.id) + ":" + std::to_string(slot);
            const std::string text = captureId == row.id && slot == captureSlot ? "Press a key" : KeyName(row.id, slot);
            rml += Button(data, text, "binding");
        }
        rml += "</div></div>";
    }
    return rml;
}

std::string ToggleContents(bool enabled)
{
    return std::string(enabled ? "<span>ENABLED</span>" : "<span>DISABLED</span>") +
        "<span class=\"box\"><span class=\"check\"></span></span>";
}

std::string SettingRow(const settings::Entry& entry)
{
    std::string controls;
    if (const auto* enabled = std::get_if<bool>(&entry.value))
    {
        controls = "<button class=\"toggle" + std::string(*enabled ? " enabled" : "") +
            "\" data-action=\"toggle:" + Escape(entry.key) + "\">" +
            ToggleContents(*enabled) + "</button>";
    }
    else if (std::holds_alternative<double>(entry.value))
    {
        auto percentage = std::lround(std::get<double>(entry.value) * 100);
        controls = "<input type=\"range\" min=\"" + std::to_string(entry.minimum) +
            "\" max=\"" + std::to_string(entry.maximum) + "\" step=\"0.01\" data-value=\"" +
            Escape(entry.key) + "\" value=\"" + settings::ToText(entry.value) + "\" />" +
            "<span class=\"number\">" + std::to_string(percentage) + "%</span>";
    }
    else if (const auto* choice = std::get_if<settings::Choice>(&entry.value))
    {
        controls = "<select data-value=\"" + Escape(entry.key) + "\">";
        for (size_t i = 0; i < entry.choices.size(); ++i)
        {
            controls += "<option value=\"" + std::to_string(i) + "\"" +
                (int(i) == choice->index ? " selected=\"selected\"" : "") + ">" +
                Escape(entry.choices[i]) + "</option>";
        }
        controls += "</select>";
    }
    return "<div class=\"row\" title=\"" + Escape(entry.description) + "\"><span class=\"row-label\">" +
        Escape(entry.label) + "</span><div class=\"value\">" + controls + "</div></div>";
}

std::string Resolution()
{
    auto& registry = settings::Client();
    const int width = static_cast<int>(std::get<int64_t>(registry.Find("display_width")->value));
    const int height = static_cast<int>(std::get<int64_t>(registry.Find("display_height")->value));
    std::vector<std::pair<DWORD, DWORD>> modes;
    modes.emplace_back(g_display.width, g_display.height);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i)
        if (mode.dmPelsWidth >= 800 && mode.dmPelsHeight >= 600 && mode.dmBitsPerPel == 32)
            modes.emplace_back(mode.dmPelsWidth, mode.dmPelsHeight);
    std::sort(modes.begin(), modes.end());
    modes.erase(std::unique(modes.begin(), modes.end()), modes.end());

    std::string rml = "<h2>Display</h2><div class=\"row\"><span class=\"row-label\">Resolution (restart)</span>"
                      "<div class=\"value\"><select data-value=\"resolution\">";
    for (const auto& size : modes)
    {
        if (!size.first || !size.second)
            continue;
        const auto w = std::to_string(size.first), h = std::to_string(size.second);
        const bool selected = int(size.first) == width && int(size.second) == height;
        rml += "<option value=\"" + w + "x" + h + "\"" + (selected ? " selected=\"selected\"" : "") +
               ">" + w + " x " + h + " x 32</option>";
    }
    return rml + "</select></div></div><h2 class=\"section\">Interface</h2>";
}

void FillOptions()
{
    auto* sidebar = document->GetElementById("tabs");
    auto* panel = document->GetElementById("panel");
    if (!sidebar || !panel)
        return;
    std::string tabs;
    for (int i = 0; i < int(std::size(categories)); ++i)
        if (i != 4 || !inFlight)
            tabs += Button("tab:" + std::to_string(i), categories[i], i == tab ? "menu-option selected" : "menu-option");
    sidebar->SetInnerRML(tabs);
    std::string content = tab == 0 ? Resolution() : "<h2>" + std::string(categories[tab]) + "</h2>";
    if (tab == 4)
    {
        for (unsigned id = 0x6003f; id <= 0x60048; ++id)
            content += "<p>" + Escape(Label(id)) + "</p>";
    }
    else
    {
        for (const auto& entry : settings::Client().Entries())
            if (entry.scope == settings::Scope::Player && entry.category == categories[tab] &&
                entry.timing == settings::Timing::Live)
                content += SettingRow(entry);
        if (tab == 1)
            content += BindingRows();
    }
    panel->SetInnerRML(content);
    layoutDirty = true;
}

void Close()
{
    const bool hadDocument = document != nullptr;
    if (hadDocument)
        document->Close();
    document = nullptr;
    if (hadDocument)
        ClientInputResumeFromUi();
    screen = Screen::Hidden;
    captureId = 0;
    mouseKnown = false;
}

void HoldGameMenu()
{
    if (!gameMenuCursor)
        gameMenuCursor = NnModalPauseGame();
}

void CloseGameMenu()
{
    Close();
    if (gameMenuCursor)
    {
        NnModalResumeGame(*gameMenuCursor);
        gameMenuCursor.reset();
    }
}

bool Open(Screen wanted);
bool LegacyRequested();

void FinishOptions(bool save)
{
    if (save)
    {
        settings::SaveClientSettings();
        SaveUserKeyMapIni(EnsureUserKeyMapPath());
    }
    else
    {
        for (const auto& stored : priorOptions)
            settings::Client().Set(stored.first, stored.second);
        if (LoadUserKeyMapIni(EnsureUserKeyMapPath()) < 1)
            LoadUserKeyMapIni(GetKeyMapIniRelPath());
    }
    priorOptions.clear();
    if (inFlight)
    {
        const bool returnToPause = optionsFromPause;
        inFlight = false;
        optionsFromPause = false;
        if (returnToPause && !LegacyRequested() && Open(Screen::Pause))
            return;
        CloseGameMenu();
        NnPauseOpen();
    }
    else
    {
        Close();
        nextAction = 1;
    }
}

void CaptureKey(int key, unsigned modifiers)
{
    if (key == VK_ESCAPE)
    {
        captureId = 0;
        FillOptions();
        return;
    }
    if (modifiers && modifiers != kKeyModShift && modifiers != kKeyModControl && modifiers != kKeyModAlt)
    {
        if (auto* status = document->GetElementById("status"))
            status->SetInnerRML("The key map supports one modifier per binding.");
        return;
    }
    if (auto* status = document->GetElementById("status"))
        status->SetInnerRML("");
    for (const auto& row : keys)
    {
        const auto* other = FindKeyCmdById(row.id);
        if (!other)
            continue;
        for (const auto& binding : other->Bindings)
        {
            if (binding.VirtualKey == key && binding.Modifiers == modifiers && row.id != captureId)
            {
                if (auto* status = document->GetElementById("status"))
                    status->SetInnerRML("Binding already used by " + Escape(Label(row.label)) + ".");
                return;
            }
        }
    }
    FKeyBindingLookup old{};
    KeyMapFindCommandBinding(captureId, &old, captureSlot);
    UpdateKeyCmdBinding(captureId, key, modifiers, old.VirtualKey, old.Modifiers);
    captureId = 0;
    FillOptions();
}

void OpenPauseSaveLoad(int mode)
{
    SetClientServerTickPause(true);
    CloseGameMenu();
    OpenNnLoadSave(mode);
    SetClientServerTickPause(false);
}

void Back()
{
    if (screen == Screen::Options)
        FinishOptions(false);
    else if (screen == Screen::Pause)
        CloseGameMenu();
    else if (screen == Screen::PauseQuit)
        Open(Screen::Pause);
    else if (screen == Screen::Main)
        Open(Screen::Exit);
    else
        Open(Screen::Main);
}

void Act(const std::string& action, Rml::Element& control)
{
    if (action == "new_game") Open(Screen::NewGame);
    else if (action == "back") Back();
    else if (action == "options") { Close(); nextAction = 10; }
    else if (action == "load") { Close(); nextAction = 3; }
    else if (action == "story") { Close(); nextAction = 21; }
    else if (action == "open_world") { Close(); nextAction = 22; }
    else if (action == "exit") Open(Screen::Exit);
    else if (action == "confirm_exit") PostMessageW(window, WM_CLOSE, 0, 0);
    else if (action == "apply") FinishOptions(true);
    else if (action == "pause_save" && pauseCanSave) OpenPauseSaveLoad(2);
    else if (action == "pause_load") OpenPauseSaveLoad(1);
    else if (action == "pause_options") ShowOptions(true);
    else if (action == "pause_quit") Open(Screen::PauseQuit);
    else if (action == "pause_confirm_quit")
    {
        HudPostCommand(0xc5, 0);
        CloseGameMenu();
    }
    else if (action == "defaults")
    {
        auto& registry = settings::Client();
        for (const auto& entry : registry.Entries())
            if (entry.scope == settings::Scope::Player && entry.category == categories[tab])
                registry.Set(entry.key, entry.initial);
        if (tab == 1)
            LoadUserKeyMapIni(GetKeyMapIniRelPath());
        FillOptions();
    }
    else if (action.compare(0, 4, "tab:") == 0)
    {
        const int value = action.size() == 5 ? action[4] - '0' : -1;
        if (value >= 0 && value < int(std::size(categories)) && (!inFlight || value != 4))
        {
            tab = value;
            captureId = 0;
            FillOptions();
        }
    }
    else if (action.compare(0, 7, "toggle:") == 0)
    {
        auto& registry = settings::Client();
        const auto* entry = registry.Find(action.substr(7));
        if (entry && std::holds_alternative<bool>(entry->value))
        {
            bool value = !std::get<bool>(entry->value);
            registry.Set(entry->key, value);
            control.SetInnerRML(ToggleContents(value));
            control.SetClass("enabled", value);
        }
    }
    else if (action.compare(0, 5, "bind:") == 0)
    {
        unsigned id = 0;
        int slot = -1;
        if (sscanf_s(action.c_str(), "bind:%u:%d", &id, &slot) == 2 && slot >= 0 && slot < 2)
        {
            captureId = id;
            captureSlot = slot;
            control.SetInnerRML("<span>Press a key</span>");
        }
    }
}

class Listener final : public Rml::EventListener {
    void ProcessEvent(Rml::Event& event) override
    {
        auto* element = event.GetTargetElement();
        if (event.GetId() == Rml::EventId::Click)
        {
            while (element && !element->HasAttribute("data-action"))
                element = element->GetParentNode();
            if (element)
                Act(element->GetAttribute<std::string>("data-action", ""), *element);
        }
        else if (element && event.GetId() == Rml::EventId::Change)
        {
            const auto key = element->GetAttribute<std::string>("data-value", "");
            const auto value = event.GetParameter<std::string>("value", "");
            if (key == "resolution")
            {
                int width = 0, height = 0;
                if (sscanf_s(value.c_str(), "%dx%d", &width, &height) == 2)
                {
                    settings::Client().Set("display_width", int64_t{width});
                    settings::Client().Set("display_height", int64_t{height});
                    settings::Client().Set("display_color_bpp", int64_t{32});
                }
            }
            else if (!key.empty() && settings::Client().SetText(key, value))
            {
                if (auto* number = element->GetNextSibling(); number && number->IsClassSet("number"))
                {
                    const auto* entry = settings::Client().Find(key);
                    number->SetInnerRML(std::to_string(std::lround(std::get<double>(entry->value) * 100)) + "%");
                }
            }
        }
    }
} listener;

bool IsPauseScreen(Screen candidate)
{
    return candidate == Screen::Pause || candidate == Screen::PauseQuit;
}

void FillPause()
{
    auto* title = document->GetElementById("pause-title");
    auto* actions = document->GetElementById("pause-actions");
    if (screen == Screen::PauseQuit)
    {
        title->SetInnerRML(Escape(Label(0x75b)));
        actions->SetClass("pause-confirm", true);
        actions->SetInnerRML(Button("back", "Cancel", "menu-option") +
                             Button("pause_confirm_quit", Label(0x721), "menu-option"));
        return;
    }

    title->SetInnerRML(Escape(Label(0x71c)));
    std::string buttons = Button("back", Label(0x71d), "menu-option");
    if (pauseCanSave)
        buttons += Button("pause_save", Label(0x71e), "menu-option");
    buttons += Button("pause_load", Label(0x71f), "menu-option");
    buttons += Button("pause_options", Label(0x720), "menu-option");
    buttons += Button("pause_quit", Label(0x721), "menu-option");
    actions->SetInnerRML(buttons);
}

bool Open(Screen wanted)
{
    if (!context)
        return false;
    const char* asset = "main.rml";
    if (wanted == Screen::Options)
        asset = "options.rml";
    else if (IsPauseScreen(wanted))
        asset = "pause.rml";
    auto* fresh = context->LoadDocument(std::string(root) + asset);
    if (!fresh)
        return false;
    if (IsPauseScreen(wanted) &&
        (!fresh->GetElementById("pause-title") || !fresh->GetElementById("pause-actions")))
    {
        fresh->Close();
        return false;
    }
    Close();
    screen = wanted;
    document = fresh;
    document->SetProperty("font-family", fontFamily);
    document->AddEventListener(Rml::EventId::Click, &listener);
    document->AddEventListener(Rml::EventId::Change, &listener);
    if (screen == Screen::Options)
        FillOptions();
    else if (IsPauseScreen(screen))
        FillPause();
    else if (auto* list = document->GetElementById("menu"))
    {
        std::string buttons;
        if (screen == Screen::NewGame)
            buttons = Button("story", "Story", "menu-option") + Button("open_world", "Open World", "menu-option") + Button("back", "Back", "menu-option");
        else if (screen == Screen::Exit)
            buttons = "<h2>Exit Freelancer?</h2>" + Button("confirm_exit", "Exit", "menu-option") + Button("back", "Back", "menu-option");
        else
            buttons = Button("new_game", "New Game", "menu-option") + Button("load", "Load Game", "menu-option") +
                      Button("options", "Options", "menu-option") + Button("exit", "Exit", "menu-option");
        list->SetInnerRML(buttons);
        if (auto* version = document->GetElementById("version"))
            version->SetInnerRML(kClientDisplayVersionUtf8);
    }
    context->ProcessMouseLeave();
    document->Show();
    if (auto* first = document->QuerySelector("button"))
        first->Focus(false);
    layoutDirty = true;
    return true;
}

bool LegacyRequested()
{
    const auto* setting = settings::Client().Find("legacy_menus");
    return setting && std::get<bool>(setting->value);
}

int MouseButton(UINT message, WPARAM value)
{
    switch (message)
    {
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: return 0;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK: return 1;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK: return 2;
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK: return GET_XBUTTON_WPARAM(value) == XBUTTON1 ? 3 : 4;
    default: return -1;
    }
}

Rml::Input::KeyIdentifier Key(WPARAM key)
{
    using namespace Rml::Input;
    if (key >= '0' && key <= '9') return KeyIdentifier(KI_0 + key - '0');
    if (key >= 'A' && key <= 'Z') return KeyIdentifier(KI_A + key - 'A');
    switch (key)
    {
    case VK_TAB: return KI_TAB;
    case VK_LEFT: return KI_LEFT;
    case VK_RIGHT: return KI_RIGHT;
    case VK_UP: return KI_UP;
    case VK_DOWN: return KI_DOWN;
    case VK_RETURN: return KI_RETURN;
    case VK_SPACE: return KI_SPACE;
    case VK_HOME: return KI_HOME;
    case VK_END: return KI_END;
    default: return KI_UNKNOWN;
    }
}

void UpdateMouse(int x, int y, int modifiers)
{
    if (!mouseKnown)
    {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
        TrackMouseEvent(&track);
    }
    mouseKnown = true;
    mouse = {static_cast<float>(std::clamp(x, 0, std::max(0, dimensions.x - 1))),
             static_cast<float>(std::clamp(y, 0, std::max(0, dimensions.y - 1)))};
    context->ProcessMouseMove(static_cast<int>(mouse.x), static_cast<int>(mouse.y), modifiers);
}
}

void Initialize(HWND hwnd, IRenderPipelineNative& pipeline)
{
    if (context)
        return;
    window = hwnd;
    native = &pipeline;
    renderer = std::make_unique<Renderer>();
    if (!renderer->Initialize(pipeline.GetNativeDevice(), pipeline.GetNativeContext()))
    {
        FDUMP(0x100001, "RmlUi renderer initialization failed. Using legacy menus.");
        Shutdown();
        return;
    }
    Rml::SetSystemInterface(&systemInterface);
    Rml::SetRenderInterface(renderer.get());
    initialized = Rml::Initialise();
    if (!initialized)
    {
        Shutdown();
        return;
    }
    wchar_t windows[MAX_PATH]{};
    const UINT windowsPathLength = GetWindowsDirectoryW(windows, _countof(windows));
    if (windowsPathLength == 0 || windowsPathLength >= _countof(windows))
    {
        FDUMP(0x100001, "Windows font directory unavailable. Using legacy menus.");
        Shutdown();
        return;
    }
    const std::string fonts = Utf8(windows) + "/Fonts/";
    bool loadedFont = Rml::LoadFontFace(fonts + "AGENCYR.TTF");
    if (!loadedFont)
    {
        fontFamily = "Bahnschrift";
        loadedFont = Rml::LoadFontFace(fonts + "bahnschrift.ttf");
    }
    else
        fontFamily = "Agency FB";
    Rml::LoadFontFace(fonts + "segoeui.ttf", true);
    context = loadedFont ? Rml::CreateContext("Freelancer", {1920, 1080}) : nullptr;
    if (!context)
    {
        FDUMP(0x100001, "RmlUi fonts/context unavailable. Using legacy menus.");
        Shutdown();
        return;
    }
    SetPointerScale(pointerScale);
}

void SetUiScale(float value) { uiScale = value; }
void SetPointerScale(float value)
{
    pointerScale = value;
    if (!context)
        return;
    if (cursor)
        renderer->ReleaseGeometry(cursor);
    const Rml::Vertex points[] = {{{0, 0}, {168, 245, 255, 255}, {}},
                                   {{3 * value, 22 * value}, {168, 245, 255, 255}, {}},
                                   {{8 * value, 12 * value}, {168, 245, 255, 255}, {}},
                                   {{17 * value, 12 * value}, {168, 245, 255, 255}, {}}};
    const int indices[] = {0, 1, 2, 0, 2, 3};
    cursor = renderer->CompileGeometry({points, 4}, {indices, 6});
}

void Shutdown()
{
    CloseGameMenu();
    inFlight = false;
    optionsFromPause = false;
    context = nullptr;
    if (initialized)
        Rml::Shutdown();
    initialized = false;
    if (cursor)
        renderer->ReleaseGeometry(cursor);
    cursor = 0;
    renderer.reset();
    native = nullptr;
    window = nullptr;
    dimensions = {};
}

void Render()
{
    if (!CapturesInput())
        return;
    FRpRendererStats stats{};
    native->GetRendererStats(&stats);
    if (!stats.width || !stats.height)
        return;
    const Rml::Vector2i size{static_cast<int>(stats.width), static_cast<int>(stats.height)};
    if (size != dimensions)
    {
        dimensions = size;
        context->SetDimensions(size);
        layoutDirty = true;
    }
    const auto ratio = size.y / 1080.f * uiScale;
    if (ratio != context->GetDensityIndependentPixelRatio())
    {
        context->SetDensityIndependentPixelRatio(ratio);
        layoutDirty = true;
    }
    if (layoutDirty)
    {
        analyzer::Scope layout(analyzer::Id::RmlLayout);
        document->UpdateDocument();
        layoutDirty = false;
    }
    {
        analyzer::Scope update(analyzer::Id::RmlUpdate);
        context->Update();
    }
    analyzer::Scope render(analyzer::Id::RmlRender);
    renderer->Begin(size.x, size.y);
    context->Render();
    if (mouseKnown && cursor && !DevOverlayCapturesMouse())
    {
        renderer->EnableScissorRegion(false);
        renderer->SetTransform(nullptr);
        renderer->RenderGeometry(cursor, mouse, 0);
    }
    analyzer::Count(analyzer::Id::RmlDraws, renderer->DrawCount());
}

bool CapturesInput()
{
    return document != nullptr;
}

bool ShowFront(bool newGame)
{
    if (LegacyRequested())
        return false;
    ClientInputReleaseForUi();
    return Open(newGame ? Screen::NewGame : Screen::Main);
}

bool ShowPause(bool canSave)
{
    if (LegacyRequested())
        return false;
    const bool priorCanSave = pauseCanSave;
    pauseCanSave = canSave;
    if (!Open(Screen::Pause))
    {
        pauseCanSave = priorCanSave;
        return false;
    }
    ClientInputReleaseForUi();
    HoldGameMenu();
    return true;
}

bool ShowOptions(bool fromFlight)
{
    if (LegacyRequested())
        return false;
    const bool wasInFlight = inFlight;
    const bool fromPause = fromFlight && screen == Screen::Pause;
    inFlight = fromFlight;
    tab = 0;
    LoadKeyRows();
    if (!Open(Screen::Options))
    {
        inFlight = wasInFlight;
        return false;
    }
    optionsFromPause = fromPause;
    ClientInputReleaseForUi();
    priorOptions.clear();
    for (const auto& entry : settings::Client().Entries())
        if (entry.scope == settings::Scope::Player)
            priorOptions.emplace_back(entry.key, entry.value);
    if (inFlight)
        HoldGameMenu();
    return true;
}

int TakeFrontAction()
{
    int action = nextAction;
    nextAction = 0;
    return action;
}

void CloseFront()
{
    if (!gameMenuCursor)
        Close();
}

void Reload()
{
    if (screen == Screen::Hidden)
        return;
    const Screen prior = screen;
    Rml::Factory::ClearStyleSheetCache();
    if (!Open(prior))
        FDUMP(0x100002, "RmlUi reload: previous document kept.");
}

bool HandleMessage(const MSG& message)
{
    if (!CapturesInput() || DevOverlayCapturesMouse() || message.hwnd != window)
        return false;
    const UINT type = message.message;
    const auto key = message.wParam;
    if (type == WM_KILLFOCUS)
    {
        mouseKnown = false;
        context->ProcessMouseLeave();
        for (int button = 0; button < 5; ++button)
            context->ProcessMouseButtonUp(button, 0);
        return false;
    }
    const unsigned modifiers = KeyMapGetModifierState();
    const int rmlModifiers = (modifiers & 1 ? Rml::Input::KM_SHIFT : 0) |
        (modifiers & 4 ? Rml::Input::KM_CTRL : 0) | (modifiers & 16 ? Rml::Input::KM_ALT : 0);

    if (type == WM_KEYDOWN || type == WM_SYSKEYDOWN || type == WM_KEYUP || type == WM_SYSKEYUP)
    {
        if (key == VK_F10 || (key == VK_TAB && modifiers & 16) || (key == VK_F4 && modifiers & 16))
            return false;
        if (type == WM_KEYUP || type == WM_SYSKEYUP)
            context->ProcessKeyUp(Key(key), rmlModifiers);
        else if (captureId)
        {
            const bool modifierOnly = key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU ||
                                      (key >= VK_LSHIFT && key <= VK_RMENU);
            if (!modifierOnly && !(message.lParam & (1LL << 30)))
                CaptureKey(static_cast<int>(key), modifiers);
        }
        else if (key == VK_ESCAPE || (key == VK_F1 && IsPauseScreen(screen)))
        {
            if (!(message.lParam & (1LL << 30)))
                Back();
        }
        else if ((key == VK_RETURN || key == VK_SPACE) && !(message.lParam & (1LL << 30)) &&
                 context->GetFocusElement() && context->GetFocusElement()->GetTagName() == "button")
        {
            context->GetFocusElement()->Click();
        }
        else
            context->ProcessKeyDown(Key(key), rmlModifiers);
        return true;
    }
    if (type == WM_CHAR || type == WM_SYSCHAR)
        return true;
    if (type == WM_MOUSELEAVE)
    {
        mouseKnown = false;
        context->ProcessMouseLeave();
        return true;
    }
    if (type == WM_MOUSEMOVE)
    {
        UpdateMouse(GET_X_LPARAM(message.lParam), GET_Y_LPARAM(message.lParam), rmlModifiers);
        return true;
    }
    if (type == WM_MOUSEWHEEL || type == WM_MOUSEHWHEEL)
    {
        context->ProcessMouseWheel(float(-GET_WHEEL_DELTA_WPARAM(message.wParam)) / WHEEL_DELTA, rmlModifiers);
        return true;
    }
    const int button = MouseButton(type, message.wParam);
    if (button < 0)
        return false;
    UpdateMouse(GET_X_LPARAM(message.lParam), GET_Y_LPARAM(message.lParam), rmlModifiers);
    if (type == WM_LBUTTONUP || type == WM_RBUTTONUP || type == WM_MBUTTONUP || type == WM_XBUTTONUP)
        context->ProcessMouseButtonUp(button, rmlModifiers);
    else if (captureId)
        CaptureKey(-1 - button, modifiers);
    else
        context->ProcessMouseButtonDown(button, rmlModifiers);
    return true;
}
}
