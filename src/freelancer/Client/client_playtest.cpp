#include "client_playtest.h"

#include "analyzer_playtest.h"
#include "character_select_equip.h"
#include "client_environment.h"
#include "client_frame_tick.h"
#include "client_gameobj.h"
#include "client_objdb.h"
#include "common_universe.h"
#include "space_camera.h"
#include "dev/DevOverlay.h"
#include "engine_light.h"
#include "globals.h"
#include "menu_keymap_config.h"
#include "player_behavior.h"
#include "playtest_memory.h"
#include "playtest_combat.h"
#include "settings_registry.h"
#include "star_sys.h"
#include "ui/PlayerMenus.h"

#include <algorithm>
#include <array>

namespace {
using analyzer::PlaytestNote;
using analyzer::PlaytestNoteKind;
using analyzer::PlaytestPhase;
bool recording = false;
bool markerRequested = false;
bool cameraMarkerPending = false;
PlaytestNote flightMarker{};
bool drawStateRequested = false;
bool heapInventory = false;
uint64_t lastShot = 0, lastDamage = 0;
unsigned consumedKeys = 0;

int EnvironmentType() {
    return g_client.current_state ? g_client.current_state->GetEnvironmentType() : -1;
}

bool Send(PlaytestNote& note) {
    return FlAnalyzerPlaytestNote(&note, sizeof(note));
}

PlaytestNote SampleContext(PlaytestPhase phase, uint64_t now) {
    PlaytestNote note{PlaytestNoteKind::Context};
    auto& fields = note.data;
    fields[0] = GetPlayerStarSystemIdRetail();
    fields[1] = GetPlayerBaseIdRetail();
    fields[2] = unsigned(phase);
    if (phase != PlaytestPhase::Flight) return note;
    fields[3] = GetPlayerEngineCruiseActive();
    auto* player = static_cast<IObjRW*>(GetPlayerObjRW());
    if (!player) return note;
    const auto& position = player->get_position();
    // The local Object DB owns these lists. Scan only the active ship/projectile
    // buckets, and count the effects attached to those objects.
    constexpr float NearbyRange = 5000.f;
    for (int kind : {1, 3, 4, 5, 6}) {
        for (auto* object = ClientObjDb_GetKindHead(&kind); object; object = object->ListNext) {
            fields[8] += static_cast<unsigned>((std::max)(0, object->EffectList.Count));
            if (kind != 1) { ++fields[7]; continue; }
            auto* ship = object->cobject();
            if (!ship || ship->ObjectClass != CObject::ClassShip) continue;
            if (static_cast<IObjRW*>(object) == player) {
                fields[4] = static_cast<const FClientShipGameobj*>(object)->IsJumping();
                continue;
            }
            const auto& shipPosition = ship->WorldPosition;
            const float dx = shipPosition.x - position.x;
            const float dy = shipPosition.y - position.y;
            const float dz = shipPosition.z - position.z;
            const float distanceSquared = dx * dx + dy * dy + dz * dz;
            if (distanceSquared > NearbyRange * NearbyRange) continue;
            ++fields[5];
            if (GetAttitudeClass(player, object) == -1) ++fields[6];
        }
    }
    fields[10] = playtest::RecentCombatEvent(now, lastShot);
    fields[11] = playtest::RecentCombatEvent(now, lastDamage);
    fields[2] = unsigned(playtest::InCombat(fields[6], now, lastShot, lastDamage) ?
                         PlaytestPhase::Combat : PlaytestPhase::Flight);
    fields[9] = EngineLightRegisteredCount();
    return note;
}

unsigned RecordSettings() {
    static const char* keys[] = {"world_msaa", "world_anisotropy", "world_bloom",
                                 "detail_distance_multiplier", "level_of_detail", "playtest_hitch_ms"};
    static std::array<const settings::Entry*, std::size(keys)> entries{};
    if (!entries.front()) {
        auto& registry = settings::Client();
        if (registry.Entries().empty()) return 25;
        for (unsigned i = 0; i < entries.size(); ++i) entries[i] = registry.Find(keys[i]);
        if (std::find(entries.begin(), entries.end(), nullptr) != entries.end()) {
            entries.front() = nullptr;
            return 25;
        }
    }
    auto choice = [&](unsigned i) { return std::get<settings::Choice>(entries[i]->value).index; };
    auto number = [&](unsigned i) { return std::get<double>(entries[i]->value); };
    PlaytestNote note{PlaytestNoteKind::Settings};
    const bool modern = ClientUsesModernGraphics();
    const unsigned msaa = choice(0), aniso = choice(1);
    note.data[0] = modern;
    note.data[1] = msaa ? 1u << (msaa - 1) : (modern ? 4u : 1u);
    note.data[2] = aniso ? aniso : (modern ? 16u : 1u);
    note.data[3] = unsigned(1000000 * number(2) + 0.5);
    note.data[4] = 1 + choice(3);
    note.data[5] = unsigned(100 * number(4) + 0.5);
    note.data[6] = unsigned(1000 * GetClientFpsCap() + 0.5);
    note.data[7] = g_display.fullscreen ? 1u : g_display.border ? 0u : 2u;
    note.data[8] = unsigned(std::get<int64_t>(entries[5]->value));
    note.data[9] = (std::max)(g_display.width, 0);
    note.data[10] = (std::max)(g_display.height, 0);
    note.data[11] = GetClientGraphicsBatch3Settings();
    static std::array<uint32_t, 12> previous{};
    if (!std::equal(previous.begin(), previous.end(), note.data) && Send(note))
        std::copy(std::begin(note.data), std::end(note.data), previous.begin());
    return note.data[8];
}
}

void StartClientPlaytestRecording() {
    recording = FlAnalyzerStartPlaytest();
}

void NoteClientPlaytestShot() {
    if (recording) lastShot = GetTickCount64();
}

void NoteClientPlaytestDamage() {
    if (recording) lastDamage = GetTickCount64();
}

void SetClientPlaytestHeapInventory(bool enable) {
    heapInventory = enable;
}

bool TakeClientPlaytestDrawStateRequest() {
    const bool requested = drawStateRequested;
    drawStateRequested = false;
    return requested;
}

bool SendClientPlaytestCamera(const PlaytestNote& note, ICamera& camera) {
    const auto* system = StarSysGetSystem();
    if (!system || !system->GetNickname()) return false;
    analyzer::PlaytestCameraMarker marker{note};
    auto& pose = marker.camera;
    std::copy_n(camera.GetPosition(), 3, pose.position);
    std::copy_n(camera.GetOrientation(), 9, pose.orientation);
    pose.halfFovXDegrees = camera.GetHalfFovXDeg();
    pose.halfFovYDegrees = camera.GetFovYDeg();
    std::copy_n(camera.GetViewport(), 4, pose.viewport);
    pose.surface[0] = G_RenderSurfaceWidth;
    pose.surface[1] = G_RenderSurfaceHeight;
    strncpy_s(pose.systemNickname, system->GetNickname(), _TRUNCATE);
    return FlAnalyzerPlaytestNote(&marker.note, sizeof(marker));
}

void RecordClientPlaytestCamera(ICamera* camera) {
    if (!cameraMarkerPending) return;
    cameraMarkerPending = false;
    const bool saved = camera ? SendClientPlaytestCamera(flightMarker, *camera) : Send(flightMarker);
    DevOverlayShowPlaytestNotice(saved ? "Playtest marker saved" : "Recorder unavailable");
}

void RecordClientPlaytestFrame(bool presentAllowed) {
    drawStateRequested = false;
    if (!recording) return;
    RecordClientPlaytestCamera(nullptr); // keep the marker if the previous frame could not draw
    // Process totals and tracked allocator bytes still come from the recorder
    // and analyzer worker. HeapWalk locks each heap and is opt-in.
    if (heapInventory) playtest::MemorySample();
    const unsigned hitchThresholdMs = RecordSettings();
    static unsigned lastEnvironment = ~0u;
    static bool lastPresentAllowed = false;
    static unsigned lastSystem = 0, lastBase = 0;
    static ULONGLONG nextSample = 0;
    static PlaytestNote context{};
    const int environment = EnvironmentType();
    const auto now = GetTickCount64();
    const unsigned system = GetPlayerStarSystemIdRetail();
    const unsigned base = GetPlayerBaseIdRetail();
    const auto phase = !presentAllowed ? PlaytestPhase::Inactive :
        environment == 0 ? PlaytestPhase::Flight :
        environment == 1 ? PlaytestPhase::Docked : PlaytestPhase::Loading;
    if (now >= nextSample || unsigned(environment) != lastEnvironment ||
        system != lastSystem || base != lastBase || lastPresentAllowed != presentAllowed || markerRequested) {
        if (environment != 0 || (lastSystem && system != lastSystem))
            lastShot = lastDamage = 0;
        context = SampleContext(phase, now);
        nextSample = now + 1000;
        lastEnvironment = environment;
        lastSystem = system;
        lastBase = base;
        lastPresentAllowed = presentAllowed;
        Send(context);
    }
    const auto activePhase = phase == PlaytestPhase::Flight &&
        playtest::InCombat(context.data[6], now, lastShot, lastDamage) ? PlaytestPhase::Combat : phase;
    analyzer::Count(analyzer::Id::PlaytestFrameState,
        (uint64_t(hitchThresholdMs) << 16) | (uint64_t(ClientUsesModernGraphics()) << 8) | unsigned(activePhase));
    if (markerRequested) {
        markerRequested = false;
        flightMarker = context;
        flightMarker.kind = PlaytestNoteKind::Marker;
        cameraMarkerPending = true;
        if (phase == PlaytestPhase::Flight) {
            drawStateRequested = true;
            DevOverlayRequestComparisonCapture();
        } else {
            RecordClientPlaytestCamera(nullptr);
        }
    }
}

bool HandleClientPlaytestKey(const MSG& message) {
    if (message.wParam != VK_F11 && message.wParam != VK_F12) return false;
    const unsigned keyBit = message.wParam == VK_F11 ? 1u : 2u;
    if (message.message == WM_KEYUP && (consumedKeys & keyBit)) {
        consumedKeys &= ~keyBit;
        return true;
    }
    if (message.message != WM_KEYDOWN || player_ui::CapturesInput() || KeyMapGetModifierState()) return false;
    const int environment = EnvironmentType();
    if (environment != 0 && (environment != 1 || message.wParam == VK_F11)) return false;
    if (message.lParam & (1LL << 30)) return (consumedKeys & keyBit) != 0;
    if (KeyMapHasUnmodifiedBinding(static_cast<int>(message.wParam))) return false;
    consumedKeys |= keyBit;
    if (message.wParam == VK_F12) {
        markerRequested = recording;
        if (!recording) DevOverlayShowPlaytestNotice("Recorder unavailable");
        return true;
    }
    auto& registry = settings::Client();
    const bool modern = !ClientUsesModernGraphics();
    if (registry.Set("graphics_preset", settings::Choice{modern ? 1 : 0})) {
        settings::SaveClientSettings();
        DevOverlayShowPlaytestNotice(modern ? "Modern graphics" : "Classic graphics");
    }
    return true;
}
