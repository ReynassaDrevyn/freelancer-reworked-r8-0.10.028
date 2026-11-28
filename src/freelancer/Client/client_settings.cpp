#include "runtime_limits.h"
#include "settings_registry.h"

#include "common_goods.h"
#include "client_frame_tick.h"
#include "nebula_volume.h"
#include "client_playtest.h"
#include "game_options.h"
#include "input_manager.h"
#include "dev/DevOverlay.h"
#include "ui/PlayerMenus.h"
#include "globals.h"
#include "perf_options.h"

#include <algorithm>
#include <fstream>

namespace settings {
namespace {
std::filesystem::path profile;

enum class RetailCategory { General, Controls, Performance, Audio };
constexpr const char* retailCategories[] = {"General", "Controls", "Performance", "Audio"};

struct RetailOption {
    const char* key;
    const char* label;
    RetailCategory category;
    const char* description;
    double initial;
    double maximum = 1;
    bool toggle = false;
};

const RetailOption options[] = {
    {"run_in_background", "Run in background", RetailCategory::General, "Continue running while the window is inactive.", 0, 1, true},
    {"limit_fps_60", "Standard frame limit", RetailCategory::Performance, "Use the standard frame limit. Disable for the high frame limit.", 1, 1, true},
    {"mouse_speed", "Flight mouse sensitivity", RetailCategory::Controls, "Adjust flight pointer sensitivity in Classic mode.", 0.5},
    {"gamma_ramp", "Gamma", RetailCategory::Performance, "Adjust display gamma.", 0.3},
    {"DitherControl", "Dithering", RetailCategory::Performance, "Enable display dithering where supported.", 1, 1, true},
    {"MipFilterControlCallback", "Mip filtering", RetailCategory::Performance, "Set the texture mip filter.", 0},
    {"TurnSensitivity", "Ship turn sensitivity", RetailCategory::Controls, "Adjust the response of the ship to turn commands.", 0},
    {"generic_effect_perf", "Effects detail", RetailCategory::Performance, "Adjust detail for generic effects.", 1},
    {"Nebula", "Nebula detail", RetailCategory::Performance, "Adjust nebula detail.", 1},
    {"SunEffect", "Sun effect detail", RetailCategory::Performance, "Adjust sun effect detail.", 1},
    {"Asteroids", "Asteroid detail", RetailCategory::Performance, "Adjust visual detail in asteroid fields.", 1},
    {"space_dust_detail", "Space dust detail", RetailCategory::Performance, "Adjust the density of space dust.", 1},
    {"star_sphere", "Background detail", RetailCategory::Performance, "Adjust star sphere detail.", 1},
    {"AtmosphereMaterialConfig", "Atmosphere effects", RetailCategory::Performance, "Enable detailed atmosphere materials.", 1, 1, true},
    {"HUDAnimConfig", "HUD animation", RetailCategory::Performance, "Enable animated HUD materials.", 1, 1, true},
    {"level_of_detail", "Object detail", RetailCategory::Performance, "Adjust the distance at which objects change detail.", 1},
    {"use_environment_maps", "Environment maps", RetailCategory::Performance, "Enable environment reflections where supported.", 1, 1, true},
    {"high_detail_textures", "Texture detail", RetailCategory::Performance, "Adjust texture detail.", 1},
    {"sound_max_dist_scale", "Sound distance", RetailCategory::Audio, "Adjust 3D sound range.", 1},
    {"sound_level_of_detail", "Sound detail", RetailCategory::Audio, "Adjust the sound mix detail level.", 1},
    {"USE_3D_SOUNDS", "3D sound", RetailCategory::Audio, "Enable spatial sound.", 1, 1, true},
    {"audio_music", "Music", RetailCategory::Audio, "Adjust music volume.", 1},
    {"audio_ambient", "Ambience", RetailCategory::Audio, "Adjust ambient sound volume.", 1},
    {"audio_sfx", "Effects", RetailCategory::Audio, "Adjust sound effect volume.", 1},
    {"audio_interface", "Interface", RetailCategory::Audio, "Adjust interface sound volume.", 1},
    {"audio_voice", "Voice", RetailCategory::Audio, "Adjust voice volume.", 1},
    {"rtc_performance", "Scene detail", RetailCategory::Performance, "Adjust real-time cutscene detail.", 1},
    {"general_graphics", "Overall graphics level", RetailCategory::Performance, "Set the overall graphics quality value.", 1},
    {"advanced_graphics", "Advanced graphics", RetailCategory::Performance, "Keep graphics options individually adjustable.", 0, 1, true},
    {"default_graphics", "Default graphics level", RetailCategory::Performance, "Keep the graphics quality score selected at setup.", 1},
    {"skip_transition_scripts", "Skip transitions", RetailCategory::General, "Skip room and interface transition scripts.", 1, 1, true},
    {"enable_tooltips", "Tooltips", RetailCategory::General, "Show tooltips on interface controls.", 1, 1, true},
    {"enable_rollover", "Rollover text", RetailCategory::General, "Show hover information.", 1, 1, true},
    {"cockpit", "Cockpit view", RetailCategory::General, "Prefer the cockpit view while flying.", 1, 1, true},
    {"USE_DYNAMIC_COMM_HEAD", "Animated communications", RetailCategory::General, "Show animated portraits during communications.", 1, 1, true},
    {"DIFFICULTY_SCALE", "Difficulty", RetailCategory::General, "Scale the default single-player difficulty.", 1, 2},
    {"autohide_maneuver_bar", "Auto-hide maneuver bar", RetailCategory::General, "Hide the maneuver bar when it is unused.", 0, 1, true},
    {"max_submitted_sounds", "Sound channels", RetailCategory::Audio, "Adjust the simultaneous voice budget.", 0.32},
};

void ApplyRetail(FPerfOption& option, float value)
{
    option.Value = value;
    if (option.Applied == value)
        return;
    option.Applied = value;
    if (option.Apply)
        option.Apply(value);
}

void AddGameRule(const char* key, const char* label, const char* description,
                 Value initial, double minimum, double maximum)
{
    Client().Add({key, label, "Limits", description, Scope::GameRule, std::move(initial),
                  minimum, maximum, {}, Timing::Restart, Storage::GameData});
}
}

Registry& Client()
{
    static Registry registry;
    return registry;
}

void RegisterClientSettings()
{
    auto& registry = Client();
    if (!registry.Entries().empty())
        return;
    for (const auto& info : options)
    {
        auto* option = FindPerfOption(info.key);
        if (!option)
            continue;
        const bool toggle = info.toggle;
        Entry entry{info.key, info.label, retailCategories[static_cast<unsigned>(info.category)],
                    info.description, Scope::Player,
                    toggle ? Value(info.initial != 0) : Value(info.initial), 0, info.maximum};
        entry.apply = [option, toggle](const Value& value) {
            ApplyRetail(*option, toggle ? (std::get<bool>(value) ? 1.f : 0.f) :
                                         static_cast<float>(std::get<double>(value)));
        };
        registry.Add(std::move(entry));
    }
    Entry detailDistance{"detail_distance_multiplier", "Detail distance", "Performance",
                         "Extend high-detail mesh ranges without increasing visibility distance.",
                         Scope::Player, Choice{1}, 0, 0, {"1x (retail)", "2x", "3x", "4x"}};
    detailDistance.apply = [](const Value& value) {
        SetPerfDetailDistanceMultiplier(1.f + std::get<Choice>(value).index);
    };
    registry.Add(std::move(detailDistance));
    Entry graphics{"graphics_preset", "Graphics preset", "Performance",
                   "Modern enables linear lighting, HDR and bloom in flight.",
                   Scope::Player, Choice{0}, 0, 0, {"Classic", "Modern"}};
    graphics.apply = [](const Value& value) {
        SetClientModernGraphics(std::get<Choice>(value).index == 1);
    };
    registry.Add(std::move(graphics));
    registry.Add({"playtest_hitch_ms", "Log frames slower than (ms)", "Performance",
                  "Write a hitch report when a frame reaches this duration.",
                  Scope::Player, int64_t{25}, 10, 1000});
    Entry heap{"playtest_heap_inventory", "Detailed heap inventory", "Performance",
               "Record allocation size buckets for diagnostics. The scan can briefly pause play.",
               Scope::Player, false};
    heap.apply = [](const Value& value) { SetClientPlaytestHeapInventory(std::get<bool>(value)); };
    registry.Add(std::move(heap));
    Entry bloom{"world_bloom", "Bloom intensity", "Performance", "Scale the bloom in the Modern preset.",
                Scope::Player, 0.045, 0.0, 1.0};
    bloom.apply = [](const Value& value) {
        SetClientWorldBloom(static_cast<float>(std::get<double>(value)));
    };
    registry.Add(std::move(bloom));
    Entry worldMsaa{"world_msaa", "World anti-aliasing", "Performance",
                    "Multisample the space view. Unsupported counts use single-sample rendering.",
                    Scope::Player, Choice{0}, 0, 0, {"Preset", "Off", "2x", "4x", "8x"}};
    worldMsaa.apply = [](const Value& value) {
        const int index = std::get<Choice>(value).index;
        SetClientWorldMsaa(index ? 1u << (index - 1) : 0);
    };
    registry.Add(std::move(worldMsaa));
    Entry worldAnisotropy{"world_anisotropy", "World anisotropic filtering", "Performance",
                          "Use anisotropic filtering on eligible world textures. Off keeps the material's filter.",
                          Scope::Player, Choice{0}, 0, 0, {"Preset", "Off"}};
    for (unsigned level = 2; level <= 16; ++level)
        worldAnisotropy.choices.push_back(std::to_string(level) + "x");
    worldAnisotropy.apply = [](const Value& value) {
        SetClientWorldAnisotropy(std::get<Choice>(value).index);
    };
    registry.Add(std::move(worldAnisotropy));
    Entry shadows{"sun_shadow_quality", "Sun shadows", "Performance",
                  "Set the resolution of sun shadows in the Modern preset.",
                  Scope::Player, Choice{2}, 0, 0, {"Off", "Low", "Medium", "High"}};
    shadows.apply = [](const Value& value) { SetClientSunShadowQuality(std::get<Choice>(value).index); };
    registry.Add(std::move(shadows));
    Entry shadowDistance{"sun_shadow_distance", "Sun shadow distance (m)", "Performance",
                         "Set the maximum distance for sun shadows around your ship.",
                         Scope::Player, 10000.0, 1500.0, 12000.0};
    shadowDistance.apply = [](const Value& value) {
        SetClientSunShadowDistance(static_cast<float>(std::get<double>(value)));
    };
    registry.Add(std::move(shadowDistance));
    Entry reflections{"world_reflections", "World reflections", "Performance",
                      "Use nearby station and planet reflection probes in the Modern preset.",
                      Scope::Player, Choice{1}, 0, 0, {"Environment only", "Local probes"}};
    reflections.apply = [](const Value& value) { SetClientWorldReflectionMode(std::get<Choice>(value).index); };
    registry.Add(std::move(reflections));
    Entry volume{"nebula_quality", "Volumetric nebulae", "Performance",
                 "Choose the resolution of the Modern nebula renderer.",
                 Scope::Player, Choice{1}, 0, 0, {"Off", "Balanced"}};
    volume.apply = [](const Value& value) {
        NebulaVolume::SetQuality(std::get<Choice>(value).index);
    };
    registry.Add(std::move(volume));
    const auto addWorldSwitch = [&](const char* key, const char* label, const char* description,
                                    ClientWorldFeature feature) {
        Entry entry{key, label, "Performance", description, Scope::Player, true};
        entry.apply = [feature](const Value& value) { SetClientWorldFeature(feature, std::get<bool>(value)); };
        registry.Add(std::move(entry));
    };
    addWorldSwitch("planet_atmospheres", "Planetary atmospheres", "Scatter sunlight in planetary atmospheres.",
                   ClientWorldFeature::Atmosphere);
    addWorldSwitch("gas_giant_bands", "Gas giant bands", "Animate the bands of gas giant textures.",
                   ClientWorldFeature::GasBands);
    addWorldSwitch("transit_lighting", "Gate and lane lighting", "Light nearby surfaces during gate and lane effects.",
                   ClientWorldFeature::TransitLights);
    addWorldSwitch("combat_lighting", "Combat lighting", "Light nearby surfaces during impacts and explosions.",
                   ClientWorldFeature::CombatLights);
    addWorldSwitch("strong_sunlight", "Strong sunlight", "Increase direct sunlight contrast in Modern.",
                   ClientWorldFeature::StrongSunlight);
    addWorldSwitch("asteroid_surfaces", "Asteroid surfaces", "Use rough rock shading on asteroid meshes in Modern.",
                   ClientWorldFeature::AsteroidSurfaces);
    Entry pointer{"in_game_pointer", "In-game pointer", "Controls",
                  "Choose Windows pointer movement or the Classic Freelancer response.",
                  Scope::Player, Choice{0}, 0, 0, {"Windows", "Classic"}};
    pointer.apply = [](const Value& value) { SetClientWindowsPointer(std::get<Choice>(value).index == 0); };
    registry.Add(std::move(pointer));
    Entry cursor{"cursor_size", "Cursor size", "Controls", "Scale the on-screen cursor.",
                 Scope::Player, 0.85, 0.5, 2.0};
    cursor.apply = [](const Value& value) {
        const auto size = static_cast<float>(std::get<double>(value));
        SetClientCursorScale(size);
        player_ui::SetPointerScale(size);
    };
    registry.Add(std::move(cursor));
    Entry scale{"ui_scale", "UI scale", "General", "Scale the interface relative to the display height.",
                Scope::Player, 1.0, 0.65, 1.6};
    scale.apply = [](const Value& value) { player_ui::SetUiScale(static_cast<float>(std::get<double>(value))); };
    registry.Add(std::move(scale));
    for (int i = 0; i < GGameOptionDescCount; ++i)
    {
        const auto& option = GGameOptionDescs[i];
        if (!option.bSelectable)
            continue;
        const bool invert = option.Index == kGameOptInverseMouse;
        Entry entry{invert ? "invert_mouse" : std::string("game.") + option.Name,
                    invert ? "Invert flight mouse" : option.Name,
                    invert ? "Controls" : "Engine",
                    invert ? "Reverse the vertical flight axis." : std::string("Engine option for ") + option.Name + ".",
                    invert ? Scope::Player : Scope::Developer, int64_t{option.DefaultValue}, 0, 2};
        const int index = option.Index;
        if (invert)
            entry.initial = option.DefaultValue != 0;
        entry.apply = [index, invert](const Value& value) {
            g_display.options[index] = invert ? std::get<bool>(value) : static_cast<int>(std::get<int64_t>(value));
        };
        registry.Add(std::move(entry));
    }
    registry.Add({"display_width", "Display width", "Performance",
                  "Set the render width in pixels, or 0 for automatic.", Scope::Player, int64_t{0}, 0, 16384, {}, Timing::Restart});
    registry.Add({"display_height", "Display height", "Performance",
                  "Set the render height in pixels, or 0 for automatic.", Scope::Player, int64_t{0}, 0, 16384, {}, Timing::Restart});
    registry.Add({"display_color_bpp", "Color depth", "Performance",
                  "Set the color buffer bit depth.", Scope::Player, int64_t{32}, 16, 32, {}, Timing::Restart});
    registry.Add({"display_depth_bpp", "Depth buffer", "Performance",
                  "Set the depth buffer bit depth.", Scope::Player, int64_t{24}, 16, 32, {}, Timing::Restart});
    Entry warnings{"SkipMachineWarnings", "Skip machine warnings", "Startup",
                   "Skip the low-spec startup warning.", Scope::Developer, false};
    warnings.apply = [](const Value& value) { SetSkipMachineWarnings(std::get<bool>(value)); };
    registry.Add(std::move(warnings));
    registry.Add({"legacy_menus", "Legacy menus", "Interface",
                  "Use the NeuroNet main menu and Options.", Scope::Developer, false, 0, 1, {}, Timing::Restart});
    Entry timeScale{"time_scale", "Time scale", "Simulation", "Scale world simulation time for this session.",
                    Scope::Developer, 1.0, 0.1, 4.0, {}, Timing::Live, Storage::Session};
    timeScale.apply = [](const Value& value) { DevOverlaySetTimeScale(std::get<double>(value)); };
    registry.Add(std::move(timeScale));
    Entry shortcut{"analyzer_shortcut", "Analyzer shortcut", "Performance", "Select the function key for capture.",
                   Scope::Developer, Choice{0}, 0, 0, {"Disabled", "F6", "F7", "F8", "F9"}};
    shortcut.apply = [](const Value& value) {
        const auto index = std::get<Choice>(value).index;
        DevOverlaySetAnalyzerKey(index ? index + 5 : 0);
    };
    registry.Add(std::move(shortcut));
    registry.Add({"GUIDED_MISSILE_REACQUIRE", "Guided missile reacquisition", "Combat",
                  "Allow guided missiles to turn after passing a target.", Scope::GameRule, false,
                  0, 1, {}, Timing::Restart, Storage::GameData});
    registry.Add({"DEFAULT_SHIP_REPAIR_COST", "Default repair cost", "Economy",
                  "Fraction of ship cost for repairs at bases without an override.", Scope::GameRule, 0.33,
                  0, 1, {}, Timing::Restart, Storage::GameData});
    AddGameRule("MAX_PLAYER_CREDITS", "Maximum credits", "Maximum player balance from Constants.",
                int64_t{INT64_MAX}, 0, static_cast<double>(INT64_MAX));
    AddGameRule("MAX_MARKET_PRICE", "Maximum market price", "Maximum market price from Constants.",
                int64_t{9999999}, 1, static_cast<double>(INT64_MAX));
    AddGameRule("HUD_SUPPLY_COUNT_LIMIT", "HUD supply maximum", "Maximum HUD supply count from Constants.",
                int64_t{999}, 1, INT_MAX);
    AddGameRule("MAX_PLAYER_RANK", "Maximum rank", "Maximum player rank from Constants.",
                int64_t{40}, 1, INT_MAX);
    for (const auto& spec : kRuntimeLimitSpecs)
    {
        AddGameRule(spec.Key, spec.Label, "Set in DATA_EXTRA/limits.ini and restart.",
                    static_cast<double>(kRetailRuntimeLimits.*(spec.Member)), spec.Minimum, spec.Maximum);
    }
    RefreshGameDataSettings();
}

void RefreshGameDataSettings()
{
    auto& registry = Client();
    registry.Set("GUIDED_MISSILE_REACQUIRE", GuidedMissileReacquire, false);
    registry.Set("DEFAULT_SHIP_REPAIR_COST", static_cast<double>(DefaultShipRepairCost), false);
    registry.Set("MAX_PLAYER_CREDITS", int64_t{PlayerCreditLimit}, false);
    registry.Set("MAX_MARKET_PRICE", int64_t{MarketPriceLimit}, false);
    registry.Set("HUD_SUPPLY_COUNT_LIMIT", int64_t{HudSupplyCountLimit}, false);
    registry.Set("MAX_PLAYER_RANK", int64_t{PlayerRankLimit}, false);
    for (const auto& spec : kRuntimeLimitSpecs)
        registry.Set(spec.Key, static_cast<double>(G_RuntimeLimits.*(spec.Member)), false);
}

bool LoadClientSettings(const std::filesystem::path& legacyFile)
{
    RegisterClientSettings();
    profile = legacyFile.parent_path() / "ReworkedSettings.ini";
    std::ifstream saved(profile);
    if (Client().Read(saved))
        return true;
    std::ifstream legacy(legacyFile);
    return Client().ImportPerfOptions(legacy);
}

void SaveClientSettings()
{
    if (profile.empty())
        return;
    auto temporary = profile;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream output(temporary, std::ios::trunc);
    Client().Write(output);
    output.close();
    if (!output || !MoveFileExW(temporary.c_str(), profile.c_str(),
                               MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        FDUMP(0x100001, "Unable to save ReworkedSettings.ini");
}

void SetRetailOption(const char* key, float value)
{
    auto& registry = Client();
    const auto* entry = registry.Find(key);
    if (!entry)
    {
        if (auto* option = FindPerfOption(key))
            ApplyRetail(*option, value);
    }
    else if (std::holds_alternative<bool>(entry->initial))
        registry.Set(entry->key, value > 0.5f);
    else
        registry.Set(entry->key, static_cast<double>(value));

    if (auto* option = FindPerfOption(key); option && option->Applied < 0)
        ApplyRetail(*option, option->Value);
}
} // namespace settings
