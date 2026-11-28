// Offline fixture for the production client scene and effects. It has no gameplay entry point.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// The platform font interface shares a name with Freelancer's renderer font.
#define IFont WindowsOleFont
#include <d3d11.h>
#include <wrl/client.h>
#undef IFont

#include "DALib.h"
#include "common_universe.h"
#include "../src/freelancer/Client/cli_nebula.h"
#include "alchemy.h"
#include "common_async.h"
#include "common_casteroid.h"
#include "common_dataconfig.h"
#include "common_misc.h"
#include "common_timing.h"
#include "x86math.h"
#include "render/IRenderPipelineNative.h"

#include "../src/freelancer/Client/client_cliobj.h"
#include "../src/freelancer/Client/client_gameobj.h"
#include "../src/freelancer/Client/cli_projectile_fx.h"
#include "../src/freelancer/Client/effect_base.h"
#include "../src/freelancer/Client/menu_sound_arch.h"
#include "../src/freelancer/Client/nebula_volume.h"
#include "../src/freelancer/Client/nn_navmap.h"
#include "../src/freelancer/Client/particle_effect.h"
#include "../src/freelancer/Client/tradelane_fx.h"
#include "../src/freelancer/Client/vis_effect_arch.h"
#include "../src/freelancer/Client/client_frame_tick.h"
#include "../src/freelancer/Client/client_playtest.h"
#include "analyzer_playtest.h"
#include "../src/freelancer/Client/client_objdb.h"
#include "../src/freelancer/Client/dataconfig_progress.h"
#include "../src/freelancer/Client/engine_light.h"
#include "../src/freelancer/Client/globals.h"
#include "../src/freelancer/Client/hud_waypoint.h"
#include "../src/freelancer/Client/jump_effect.h"
#include "common_ini.h"
#include "../src/freelancer/Client/space_camera_game.h"
#include "../src/freelancer/Client/space_scene_load.h"
#include "../src/freelancer/Client/space_scene_obj_draw.h"
#include "../src/freelancer/Client/star_sys.h"
#include "../src/freelancer/Client/star_sphere.h"
#include "../src/freelancer/Client/texture_shapes.h"
#include "../src/freelancer/Client/win3d.h"
#include "../src/freelancer/Client/win_factory.h"

#include <DirectXMath.h>

#include <algorithm>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

void SetFixturePlayerShip(IObjRW* ship);
void SetClientFixtureFrameTime(double seconds);
namespace NebulaVolume {
void SetFixtureSeconds(double seconds);
void SetFixturePrewarm(bool enabled);
bool WriteFixtureNoise(const char* path);
}

namespace {
unsigned Width = 2560;
unsigned Height = 1440;
constexpr float Step = 1.f / 60.f;

void Log(int level, const char* format, ...)
{
    if ((level & 0xffffu) > 2)
        return;
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
}

void Check(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

float Number(const char* arg)
{
    char* end = nullptr;
    const float result = std::strtof(arg, &end);
    if (end == arg || *end || !std::isfinite(result))
        throw std::runtime_error(std::string("Invalid coordinate: ") + arg);
    return result;
}

FVector Scale(FVector value, float scale)
{
    return {value.X*scale,value.Y*scale,value.Z*scale};
}

FVector Cross(FVector a, FVector b)
{
    return {a.Y*b.Z-a.Z*b.Y,a.Z*b.X-a.X*b.Z,a.X*b.Y-a.Y*b.X};
}

FVector Normalize(FVector value)
{
    const float magnitude = std::sqrt(value.X*value.X + value.Y*value.Y + value.Z*value.Z);
    Check(magnitude > 0.f, "degenerate camera direction");
    return Scale(value, 1.f / magnitude);
}

void PlaceCamera(FGameCamera& camera, FVector position, FVector target)
{
    // This camera looks along its negative local Z axis.
    const FVector backward = Normalize({position.X-target.X, position.Y-target.Y, position.Z-target.Z});
    const FVector worldUp = std::abs(backward.Y) < 0.99f ? FVector{0,1,0} : FVector{0,0,1};
    const FVector right = Normalize(Cross(worldUp, backward));
    const FVector up = Cross(backward, right);
    const float transform[] = {
        right.X, up.X, backward.X,
        right.Y, up.Y, backward.Y,
        right.Z, up.Z, backward.Z
    };
    std::copy(std::begin(transform), std::end(transform), camera.World);
    camera.WorldPos[0] = position.X;
    camera.WorldPos[1] = position.Y;
    camera.WorldPos[2] = position.Z;
    camera.bViewDirty = 1;
}

struct ReplayCamera
{
    float orientation[9]{};
    float halfFovX = 0, halfFovY = 0;
    int viewport[4]{};
    unsigned width = 0, height = 0;

    explicit ReplayCamera(const char* record)
    {
        std::istringstream input(record);
        for (float& value : orientation)
            Check(bool(input >> value) && std::isfinite(value), "invalid replay camera orientation");
        Check(bool(input >> halfFovX >> halfFovY) && halfFovX > 0.f && halfFovX < 89.f &&
              halfFovY > 0.f && halfFovY < 89.f, "invalid replay field of view");
        for (int& edge : viewport)
            Check(bool(input >> edge), "invalid replay viewport");
        std::string trailing;
        Check(bool(input >> width >> height) && !(input >> trailing) &&
              width > 0 && width <= 8192 && height > 0 && height <= 8192 &&
              viewport[0] >= 0 && viewport[1] >= 0 &&
              viewport[0] <= viewport[2] && viewport[1] <= viewport[3] &&
              viewport[2] < int(width) && viewport[3] < int(height),
              "invalid replay surface or viewport");
    }

    void Apply(FGameCamera& camera, const FVector& position) const
    {
        GameCameraApplyViewport(&camera, viewport);
        SpaceCameraRestoreFovs(&camera, halfFovX, halfFovY);
        std::copy_n(orientation, 9, camera.World);
        camera.WorldPos[0] = position.X;
        camera.WorldPos[1] = position.Y;
        camera.WorldPos[2] = position.Z;
        camera.bViewDirty = 1;
    }
};

struct FlightPath
{
    struct Key {
        DirectX::XMFLOAT4 rotation;
        float halfFovX, halfFovY;
    };
    struct Pose {
        FVector position;
        unsigned left, right;
        float fraction;
    };

    std::vector<Key> keys;
    std::vector<Pose> poses;
    unsigned captureEvery = 0;

    explicit FlightPath(const char* path)
    {
        using namespace DirectX;
        std::ifstream input(fs::u8path(path));
        unsigned keyCount = 0, frameCount = 0;
        Check(bool(input >> keyCount >> frameCount >> captureEvery) &&
              keyCount >= 2 && keyCount <= 36000 && frameCount >= 2 && frameCount <= 36000 &&
              captureEvery > 0, "invalid flight path counts");
        keys.resize(keyCount);
        for (auto& key : keys) {
            XMFLOAT3X3 matrix;
            for (auto& row : matrix.m)
                for (float& value : row)
                    Check(bool(input >> value) && std::isfinite(value), "invalid flight rotation");
            Check(bool(input >> key.halfFovX >> key.halfFovY) &&
                  key.halfFovX > 0.f && key.halfFovX < 89.f &&
                  key.halfFovY > 0.f && key.halfFovY < 89.f, "invalid flight field of view");
            XMStoreFloat4(&key.rotation, XMQuaternionNormalize(XMQuaternionRotationMatrix(XMLoadFloat3x3(&matrix))));
        }
        poses.resize(frameCount);
        for (auto& pose : poses) {
            auto& position = pose.position;
            Check(bool(input >> position.X >> position.Y >> position.Z >> pose.left >> pose.right >> pose.fraction) &&
                  std::isfinite(position.X) && std::isfinite(position.Y) && std::isfinite(position.Z) &&
                  pose.left < keyCount && pose.right < keyCount &&
                  pose.fraction >= 0.f && pose.fraction <= 1.f, "invalid flight pose");
        }
        std::string trailing;
        Check(!(input >> trailing) && input.eof(), "trailing flight path data");
    }

    void Apply(FGameCamera& camera, const ReplayCamera& projection, unsigned frame,
               std::ostream* output = nullptr) const
    {
        using namespace DirectX;
        const Pose& pose = poses[frame];
        const Key& a = keys[pose.left];
        const Key& b = keys[pose.right];
        const float t = pose.fraction;
        const XMVECTOR rotation = XMQuaternionNormalize(
            XMQuaternionSlerp(XMLoadFloat4(&a.rotation), XMLoadFloat4(&b.rotation), t));
        XMFLOAT3X3 matrix;
        XMStoreFloat3x3(&matrix, XMMatrixRotationQuaternion(rotation));
        ReplayCamera cameraPose = projection;
        std::memcpy(cameraPose.orientation, matrix.m, sizeof(cameraPose.orientation));
        cameraPose.halfFovX = a.halfFovX + t * (b.halfFovX - a.halfFovX);
        cameraPose.halfFovY = a.halfFovY + t * (b.halfFovY - a.halfFovY);
        cameraPose.Apply(camera, pose.position);
        if (output) {
            *output << frame << ',' << pose.position.X << ',' << pose.position.Y << ',' << pose.position.Z;
            for (float value : cameraPose.orientation)
                *output << ',' << value;
            *output << ',' << cameraPose.halfFovX << ',' << cameraPose.halfFovY << '\n';
        }
    }
};

struct Runtime
{
    HWND window = nullptr;
    bool started = false;
    bool async = false;
    bool effects = false;
    bool config = false;
    bool system = false;
    IRenderPipelineNative* native = nullptr;

    ~Runtime()
    {
        SetClientSoundListenerObject(nullptr);
        if (native)
            native->Release();
        if (system) {
            const auto id = StarSysGetActiveSystemId();
            StarSysLeaveWithoutPlayer();
            // A real solo session has a server owner that releases this registry.
            CmnAsteroid::Unload(id);
            SpaceDrawQueueRelease();
        }
        if (async)
            Async::Shutdown();
        if (config) {
            Win3DShutdownManager();
            DataConfig::shutdown();
        }
        if (effects) {
            EffectSystemShutdown();
            ClearSolarStarArchShapes();
            JumpEffectDescsClear();
            GameLightReleaseAll();
            LightAnimationFreeAll();
            ClearEffectShapesFiles();
            EffectArchShutdown();
            ShutdownClientSoundArch();
            Archetype::FlushMaterialCache();
            AleLibShutdown();
        }
        if (started) {
            DALib::CloseData();
            DALib::Shutdown(window);
        }
        if (window)
            DestroyWindow(window);
    }

    void Start(const char* ini, const char* data, const char* configPath)
    {
        window = CreateWindowW(L"STATIC", L"Offline graphics scene", WS_POPUP,
                               0, 0, Width, Height, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        Check(window != nullptr, "create hidden render surface");
        Check(DALib::Startup(window, ini), "start DACOM components");
        started = true;
        DALib::OpenData(data);
        Check(DALib::Data && DALib::Pipeline && DALib::Alchemy, "required scene components");
        Check(DALib::Pipeline->QueryInterface(RpNativeInterface, reinterpret_cast<void**>(&native)) == GR_OK,
              "query RP11");
        Timing::init();
        Async::Startup();
        async = true;
        DisplaySettings mode{};
        mode.width = Width;
        mode.height = Height;
        mode.color_bpp = 32;
        mode.buffer_count = 2;
        mode.interval = static_cast<int>(0x80000000u);
        Check(DALib::Pipeline->CreateBuffers(window, reinterpret_cast<int*>(&mode), nullptr) >= 0,
              "create offscreen render targets");
        DALib::Alchemy->CreateVertexBuffer();
        G_RenderSurfaceWidth = Width;
        G_RenderSurfaceHeight = Height;
        g_display.width = Width;
        g_display.height = Height;
        g_display.data_path.Length = CopyBoundedString(g_display.data_path.Text,
                                                       sizeof(g_display.data_path.Text), data);
        Check(g_display.data_path.Length == std::strlen(data), "data path exceeds client limit");
        Win3DStartupManager(Width, Height);
        Check(DataConfig::startup(configPath, &Archetype::GCliObjFactory, nullptr) == 0, "load archetypes");
        config = true;
        effects = true;
        LoadClientIniData(configPath);
        NebulaVolume::LoadSettings("..\\DATA_EXTRA\\VOLUMETRIC\\volumetric.ini");
        WarmUpEffectShapes();
        LoadSpaceSceneSlice();
        char lightPath[MAX_PATH];
        GetFileSysPath(lightPath, "fx\\lightanim.ini", nullptr);
        LightAnimationLoad(lightPath);
    }

    void Enter(const char* nickname)
    {
        const unsigned id = CreateID(nickname);
        Check(Universe::get_system(id) != nullptr, "system is absent from the loaded universe");
        const auto start = std::chrono::steady_clock::now();
        StarSysEnter(id);
        const auto elapsed = std::chrono::steady_clock::now() - start;
        std::printf("system_entry_ms=%.3f\n", std::chrono::duration<double, std::milli>(elapsed).count());
        system = true;
        std::printf("system=%s solars=%u nebulae=%zu\n", nickname, ClientObjDb_GetSolarCount(),
                    StarSysNebulaList().size());
    }
};

void DrawDepthWitness(IRenderPipeline& pipeline)
{
    // The narrow strip misses the centres of the quarter-resolution march texels.
    // The wider strip gives a nearby fully covered color and depth reference.
    struct Vertex { float x, y, z, rhw; unsigned color; };
    pipeline.ResetRenderStatesToDefaults();
    pipeline.SetViewportRect(0, 0, Width, Height);
    pipeline.SetDepthRange(0.f, 1.f);
    pipeline.SetRenderState(D3DRS_ZENABLE, 1);
    pipeline.SetRenderState(D3DRS_ZWRITEENABLE, 1);
    pipeline.SetRenderState(D3DRS_LIGHTING, 0);
    pipeline.SetRenderState(D3DRS_FOGENABLE, 0);
    pipeline.SetTextureStageTexture(0, nullptr);
    pipeline.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_DISABLE);
    pipeline.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    for (const auto& span : {std::pair{1287.25f, 1288.75f}, std::pair{1295.f, 1311.f}}) {
        constexpr unsigned color = 0xffff00ffu;
        const Vertex vertices[] = {{span.first, 500, .05f, 1, color},
                                   {span.second, 500, .05f, 1, color},
                                   {span.second, 950, .05f, 1, color},
                                   {span.first, 950, .05f, 1, color}};
        Check(pipeline.DrawPrimitive(6, 0x44, vertices, 4, nullptr) >= 0,
              "draw foreground depth witness");
    }
}

void DrawWorld(FGameCamera& camera, bool modern, bool depthWitness, bool annotateCamera,
               bool advanceLetterbox)
{
    auto& pipeline = *DALib::Pipeline;
    SetClientWorldPass(true, int(modern));
    // The flight HUD clears depth between live frames. This fixture has no HUD.
    camera.Flags |= 2;
    GameCameraBeginFrame(&camera, advanceLetterbox);
    if (annotateCamera) {
        analyzer::PlaytestNote marker{analyzer::PlaytestNoteKind::Marker};
        marker.data[0] = StarSysGetActiveSystemId();
        marker.data[2] = unsigned(analyzer::PlaytestPhase::Flight);
        Check(SendClientPlaytestCamera(marker, camera), "record replay camera marker");
    }
    SpaceObjDrawPass(&camera, 0xffff, 0);
    if (depthWitness)
        DrawDepthWitness(pipeline);
    SetClientWorldPass(false);
}

void Render(FGameCamera& camera, bool modern, bool depthWitness, bool annotateCamera = false,
            bool advanceLetterbox = true)
{
    auto& pipeline = *DALib::Pipeline;
    Check(pipeline.BeginScene() >= 0, "begin RP11 scene");
    DrawWorld(camera, modern, depthWitness, annotateCamera, advanceLetterbox);
    Check(pipeline.EndScene() >= 0, "end RP11 scene");
}

void SubmitCaptureComparison(FGameCamera& camera, bool liveModern, IRenderPipelineNative& native,
                       const fs::path& output)
{
    auto prefix=output;
    prefix.replace_extension();
    prefix+=L"-paired";
    auto& pipeline=*DALib::Pipeline;
    Check(pipeline.BeginScene() >= 0 && native.BeginPairedCapture(prefix.c_str()) >= 0, "begin paired capture");
    {
        FSpaceComparisonBackground comparisonBackground;
        for (const bool modern : {!liveModern,liveModern}) {
            pipeline.ClearBuffers(7, nullptr);
            DrawWorld(camera, modern, false, false, false);
            Check(native.CopyPairedCaptureView(modern) >= 0, "copy paired view");
            comparisonBackground.advanceEffects = false;
        }
    }
    Check(pipeline.EndScene() >= 0 && pipeline.SwapBuffers() >= 0, "present paired capture");
}

void FinishCaptureComparison(IRenderPipelineNative& native)
{
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    FRpPairedCaptureResult result{};
    while (!native.PollPairedCapture(&result, true)) {
        Check(std::chrono::steady_clock::now() < deadline, "paired capture timed out");
        Sleep(1);
    }
    Check(SUCCEEDED(result.result[0]) && SUCCEEDED(result.result[1]), "write pair");
}

struct FrameTimings
{
    struct Sample
    {
        ComPtr<ID3D11Query> begin;
        ComPtr<ID3D11Query> end;
        double cpuMs = 0;
    };

    using Clock = std::chrono::steady_clock;
    ID3D11DeviceContext* context;
    ComPtr<ID3D11Query> frequency;
    std::vector<Sample> samples;
    Clock::time_point cpuStart{};
    std::size_t active = 0;

    FrameTimings(IRenderPipelineNative& native, std::size_t frames)
        : context(native.GetNativeContext()), samples(frames)
    {
        auto* device = native.GetNativeDevice();
        const D3D11_QUERY_DESC timestamp{D3D11_QUERY_TIMESTAMP, 0};
        for (auto& sample : samples) {
            Check(SUCCEEDED(device->CreateQuery(&timestamp, sample.begin.GetAddressOf())), "timestamp start");
            Check(SUCCEEDED(device->CreateQuery(&timestamp, sample.end.GetAddressOf())), "timestamp end");
        }
        const D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
        Check(SUCCEEDED(device->CreateQuery(&disjoint, frequency.GetAddressOf())), "timestamp frequency");
        context->Begin(frequency.Get());
    }

    void Begin()
    {
        cpuStart = Clock::now();
        context->End(samples[active].begin.Get());
    }

    void End()
    {
        auto& sample = samples[active++];
        context->End(sample.end.Get());
        sample.cpuMs = std::chrono::duration<double, std::milli>(Clock::now() - cpuStart).count();
    }

    void Save(const fs::path& path)
    {
        context->End(frequency.Get());
        context->Flush();
        const auto expires = Clock::now() + std::chrono::seconds(8);
        auto result = S_FALSE;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT timebase{};
        while (result == S_FALSE && Clock::now() < expires) {
            result = context->GetData(frequency.Get(), &timebase, sizeof(timebase), D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if (result == S_FALSE)
                Sleep(1);
        }
        Check(result == S_OK && !timebase.Disjoint && timebase.Frequency, "stable GPU timer");
        std::ofstream output(path);
        output << "frame,cpu_submission_ms,gpu_elapsed_ms\n";
        for (std::size_t index = 0; index < active; ++index) {
            const auto& sample = samples[index];
            UINT64 begin = 0, end = 0;
            Check(context->GetData(sample.begin.Get(), &begin, sizeof(begin), 0) == S_OK &&
                  context->GetData(sample.end.Get(), &end, sizeof(end), 0) == S_OK && end >= begin,
                  "read frame GPU timestamps");
            output << index << ',' << sample.cpuMs << ',' << 1000.0 * (end - begin) / timebase.Frequency << '\n';
        }
        Check(bool(output), "write timing CSV");
    }
};
enum class Workload { Scene, Gate, Lane, PlayerLane, Combat, CombatTarget, FogEffects };

struct Scenario
{
    Workload kind = Workload::Scene;
    FClientSolarGameobj* solar = nullptr;
    FClientGameobj* laneExit = nullptr;
    std::unique_ptr<FClientShipGameobj> ship;
    bool shipRegistered = false, replayHull = false;
    Vector replayHullOrigin{};
    FEffectArch* impact = nullptr;
    FEffectArch* explosion = nullptr;
    Archetype::Equipment* projectile = nullptr;
    FVector focus{};
    unsigned events = 0;

    ~Scenario()
    {
        if (shipRegistered) {
            TradeLaneShipStop(ship.get());
            if (kind == Workload::PlayerLane || replayHull)
                SetFixturePlayerShip(nullptr);
            ClientObjDb_Unregister(ship.get());
        }
    }

    void SpawnShip(unsigned id, const Vector& position, const Matrix* orientation = nullptr)
    {
        auto* arch = Archetype::GetShip(id);
        Check(arch != nullptr, "fixture ship archetype");
        arch->load();
        ship = std::make_unique<FClientShipGameobj>();
        ship->create(arch);
        arch->Release();
        auto* const object = static_cast<CShip*>(ship->Object);
        CShip::CreateParms params{};
        params.Id = CreateID(kind == Workload::Lane ?
            "offline_graphics_transit_ship" : "offline_graphics_fixture_ship");
        params.ObjDb = GetClientObjDb();
        if (orientation) {
            params.Orient = *orientation;
            params.HitPts = arch->HitPts;
        } else
            MatrixSetIdentity(params.Orient);
        params.Pos = position;
        object->init(params);
        if (orientation) {
            Check(ship->get_index() != -1, "replay hull has no render instance");
            object->get_archetype()->Companion->Load(1);
            Archetype::HookUpInstanceTreeMaterials(ship->get_index());
            ship->Slot170();
        }
        ClientObjDb_RegisterGameobj(ship.get());
        shipRegistered = true;
    }

    void Emit(FEffectArch* effect, FVector position, const float* velocity)
    {
        FTransform transform{};
        for (unsigned axis = 0; axis < 3; ++axis)
            transform.Rotation.D[axis][axis] = 1.f;
        transform.Translation = position;
        if (CliCreateEffectWorldOneShot(effect, &transform, velocity, nullptr))
            ++events;
    }

    void FireBeam(Vector position)
    {
        auto beam = std::make_unique<FClientBeamGameobj>();
        projectile->load();
        beam->create(projectile);
        projectile->Release();
        auto* object = static_cast<CProjectile*>(beam->Object);
        CProjectile::CreateParms params{};
        params.ObjDb = GetClientObjDb();
        params.Pos = position;
        MatrixSetIdentity(params.Orient);
        // Head away from the camera while sweeping across the line of sight.
        params.Velocity = {90.f, 0.f, 260.f};
        params.OwnerId = ship->get_id();
        object->init(params);
        CliBeamActivateEffects(beam.get(), &params.Velocity, 1);
        projectile->Companion->Load(1);
        ClientObjDb_RegisterGameobj(beam.release());
        ++events;
    }

    void Start(const char* workload, const char* target, const char* other, FVector point)
    {
        focus = point;
        const std::string name(workload);
        if (name == "hull") {
            SpawnShip(CreateID(target), {point.X, point.Y, point.Z});
            return;
        }
        if (name == "combat-target") {
            kind = Workload::CombatTarget;
            impact = FindEffectArchByNickname(target);
            Check(impact && impact->VisEffect, "target witness requires an authored impact");
            SpawnShip(CreateID(other), {point.X, point.Y, point.Z});
            return;
        }
        if (name == "combat") {
            kind = Workload::Combat;
            impact = FindEffectArchByNickname(target);
            explosion = FindEffectArchByNickname(other);
            Check(impact && explosion && impact->VisEffect && explosion->VisEffect,
                  "combat requires a real impact and explosion effect");
            SpawnShip(CreateID("ge_fighter6"), {point.X + 160.f, point.Y - 85.f, point.Z - 20.f});
            return;
        }

        Check(name == "gate" || name == "lane" || name == "fog-effects", "unknown workload");
        solar = dynamic_cast<FClientSolarGameobj*>(ClientObjDb_FindObject(CreateID(target), 2));
        Check(solar != nullptr, "solar fixture target is absent");
        if (name == "gate") {
            kind = Workload::Gate;
            return;
        }

        if (name == "fog-effects") {
            kind = Workload::FogEffects;
            auto* ring = solar->Object;
            const Matrix orientation = ring->get_orientation();
            ring->beam_object({focus.X, focus.Y, focus.Z}, orientation, false);
            ClientObjDb_RebuildSpatial();
            SpawnShip(CreateID(other), {focus.X + 125.f, focus.Y, focus.Z});
            projectile = Archetype::GetEquipment(CreateID("li_gun01_mark01_ammo"));
            explosion = FindEffectArchByNickname("explosion_cv_fighter");
            Check(projectile && explosion && explosion->VisEffect,
                  "fog scenes require an authored projectile and explosion");
            return;
        }
        kind = Workload::Lane;
        unsigned next = 0;
        if (solar->traverse_rings(next, true) == 0)
            laneExit = ClientObjDb_FindObject(next, 2);
        if (!laneExit && solar->traverse_rings(next, false) == 0)
            laneExit = ClientObjDb_FindObject(next, 2);
        Check(laneExit != nullptr, "lane fixture needs a connected next ring");
        auto position = solar->get_position();
        position.x += 125.f;
        SpawnShip(CreateID(other), position);
    }

    void StartReplayHull(const char* record)
    {
        std::istringstream input(record);
        unsigned id;
        Vector center, forward;
        Check(bool(input >> id >> center.x >> center.y >> center.z >>
                   forward.x >> forward.y >> forward.z), "invalid replay hull pose");
        const Matrix orientation = LookMatrixYup(forward);
        SpawnShip(id, center, &orientation);
        replayHull = true;
        replayHullOrigin = center;
        SetFixturePlayerShip(ship.get());
    }

    void TranslateReplayHull(const FVector& origin, const FVector& eye)
    {
        if (!replayHull && kind != Workload::PlayerLane)
            return;
        CObject& object = *ship->Object;
        const Vector position{replayHullOrigin.x + (eye.X - origin.X),
                              replayHullOrigin.y + (eye.Y - origin.Y),
                              replayHullOrigin.z + (eye.Z - origin.Z)};
        const Matrix orientation = object.get_orientation();
        object.beam_object(position, orientation, false);
    }

    void StartPlayerLane(const char* target, const FVector& eye)
    {
        Start("lane", target, "ge_fighter", eye);
        kind = Workload::PlayerLane;
        replayHullOrigin = {eye.X, eye.Y, eye.Z};
        ship->Object->set_position({eye.X, eye.Y, eye.Z});
        SetFixturePlayerShip(ship.get());
        static_cast<CShip*>(ship->Object)->use_tradelane(true);
        Check(TradeLaneStartCommand(solar, laneExit, ship.get(), 0), "start player lane transit");
        Check(CreateEffectCompanionAlive(ship->TradeLane.TunnelEffect) != 0,
              "authored player lane tunnel was not created");
        ++events;
    }

    void Advance(unsigned frame)
    {
        if (kind == Workload::Gate) {
            int command = frame == 12 ? 0 : frame == 100 ? 2 : frame == 165 ? 3 : -1;
            if (command >= 0) {
                solar->notify(static_cast<INotify::Event>(1), &command);
                Check(command == 3 ? solar->Field_0x204 == nullptr : solar->Field_0x204 != nullptr,
                      "gate animation state did not change");
                ++events;
            }
        } else if (kind == Workload::Lane) {
            if (frame == 12) {
                TradeLaneRingSideCommand(solar, ship->get_id(), true);
                Check(ship->TradeLane.Ring != nullptr, "activate lane with its ship and equipment");
                ++events;
            }
            if (frame == 60) {
                Check(TradeLaneStartCommand(solar, laneExit, ship.get(), 0), "start lane transit");
                ++events;
            }
            if (frame > 60 && frame < 138) {
                const auto& a = solar->get_position();
                const auto& b = laneExit->get_position();
                const float t = (frame - 60.f) / 78.f;
                ship->Object->set_position({a.x+(b.x-a.x)*t, a.y+(b.y-a.y)*t, a.z+(b.z-a.z)*t});
            }
            if (frame == 138) {
                TradeLaneShipStop(ship.get());
                Check(ship->TradeLane.Ring == nullptr, "end lane transit");
                ++events;
            }
        } else if (kind == Workload::FogEffects) {
            if (frame == 12) {
                TradeLaneRingSideCommand(solar, ship->get_id(), true);
                Check(ship->TradeLane.Ring != nullptr, "activate lane near fog");
                ++events;
            }
            if (frame >= 26 && frame % 26 == 0) {
                // Use real authored effect data at the ring's depth without moving the camera.
                const float stationary[3]{};
                FireBeam({focus.X - 90.f, focus.Y + 22.f, focus.Z});
                Emit(explosion, {focus.X + 95.f, focus.Y + 45.f, focus.Z}, stationary);
            }
        } else if (kind == Workload::CombatTarget && frame >= 27 && (frame - 27) % 26 == 0) {
            const float stationary[3]{};
            Emit(impact, {focus.X + 15.f, focus.Y + 5.f, focus.Z + 9.f}, stationary);
        } else if (kind == Workload::Combat && frame >= 12 && frame < 168 && frame % 3 == 0) {
            const float zeroVelocity[3]{};
            for (unsigned index = 0; index < 24; ++index) {
                const unsigned slot = (index + frame) % 24;
                Emit(index % 4 == 0 ? explosion : impact,
                     {focus.X + (int(slot % 6) - 3) * 64.f,
                      focus.Y + (int(slot / 6) - 2) * 48.f,
                      focus.Z + std::sin(float(index + frame)) * 125.f}, zeroVelocity);
            }
        }
    }
};

void SaveImage(const std::filesystem::path& path)
{
    IRPTexture* texture = nullptr;
    Check(DALib::Pipeline->QueryInterface(Iids::RPTexture, reinterpret_cast<void**>(&texture)) == GR_OK,
          "query screenshot interface");
    const auto printed = texture->PrintScreen(nullptr, path.string().c_str());
    texture->Release();
    Check(printed >= 0, "save PNG");
}
}
int main(int argc, char** argv)
{
    if (argc == 3 && std::string_view(argv[1]) == "--write-nebula-noise")
        return NebulaVolume::WriteFixtureNoise(argv[2]) ? 0 : 1;
    if (argc != 13 && argc != 16) {
        std::fprintf(stderr, "Usage: graphics_scenes fixture.ini DATA Freelancer.ini system "
                             "classic|modern view.png eyeX eyeY eyeZ focusX focusY focusZ [gate|lane|combat|combat-target|hull|fog-effects target other]\n");
        return 2;
    }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    FDUMP = Log;
    FatalErrorFn = [](unsigned, const char* message) {
        std::fprintf(stderr, "Fatal: %s\n", message);
        std::_Exit(3);
    };
    CriticalWarningFn = [](unsigned, const char* message) {
        std::fprintf(stderr, "Warning: %s\n", message);
        return false;
    };
    std::srand(1);
    try {
        const std::string preset(argv[5]);
        Check(preset == "classic" || preset == "modern", "unknown preset");
        Check(std::filesystem::is_regular_file(argv[3]), "missing game configuration");
        FClientCommandLine commandLine{};
        LoadStartupConfig(&g_display, &commandLine);

        struct AnalyzerSession {
            bool started = false;
            ~AnalyzerSession() { if (started) FlAnalyzerShutdown(); }
        } analyzerSession;
        if (const char* directory = std::getenv("FL_SCENE_TELEMETRY")) {
            const auto path = fs::absolute(directory);
            fs::create_directories(path);
            {
                std::ofstream marker(path / "managed.txt");
                marker << "Freelancer native diagnostics v1\n";
                Check(bool(marker), "write fixture recorder marker");
            }
            Check(SetEnvironmentVariableW(L"FL_PLAYTEST_DIR", path.c_str()) != FALSE,
                  "set fixture recorder path");
            analyzerSession.started = FlAnalyzerInitialize(2);
            Check(analyzerSession.started && FlAnalyzerStartPlaytest(), "start fixture recorder");
        }

        std::unique_ptr<ReplayCamera> replay;
        if (const char* record = std::getenv("FL_SCENE_CAMERA_POSE")) {
            const bool stationaryHull = argc == 16 && std::strcmp(argv[13], "hull") == 0;
            Check((argc == 13 || stationaryHull) && !std::getenv("FL_SCENE_FLYBY") && !std::getenv("FL_SCENE_DEPTH_WITNESS"),
                  "replay camera cannot be combined with a moving workload or depth witness");
            replay = std::make_unique<ReplayCamera>(record);
            Width = replay->width;
            Height = replay->height;
        }
        std::unique_ptr<FlightPath> flight;
        if (const char* path = std::getenv("FL_SCENE_FLIGHT_PATH")) {
            Check(replay && !std::getenv("FL_SCENE_FIRST_CROSSING") &&
                  !std::getenv("FL_SCENE_FIRST_MODERN") && !std::getenv("FL_SCENE_PAIRED") &&
                  !std::getenv("FL_SCENE_FRAMES"), "invalid flight replay configuration");
            flight = std::make_unique<FlightPath>(path);
        }
        Runtime runtime;
        runtime.Start(argv[1], argv[2], argv[3]);
        if (const char* mode = std::getenv("FL_SCENE_NAVMAP_PROBE")) {
            auto* system = Universe::get_system(CreateID(argv[4]));
            Check(system != nullptr, "nav map fixture system");
            const auto stamp = [] { return std::chrono::steady_clock::now(); };
            const auto elapsed = [&](auto start) {
                return std::chrono::duration<double, std::milli>(stamp() - start).count();
            };
            auto start = stamp();
            if (std::strcmp(mode, "preloaded") == 0)
                NavMapPreloadModels(system);
            std::printf("navmap_preload_ms=%.3f\n", elapsed(start));
            start = stamp();
            auto* map = dynamic_cast<NeuroNetNavMap*>(
                WinFactoryCreate("NeuroNetNavMap", "NeuroNetNavMap", nullptr, nullptr));
            Check(map != nullptr, "create nav map controls");
            map->LoadMapResources();
            std::printf("navmap_create_ms=%.3f\n", elapsed(start));
            start = stamp();
            map->CurrentSystem = system;
            map->BuildSystemItems();
            std::printf("navmap_system_ms=%.3f items=%zu\n", elapsed(start), map->Items.size());
            Check(!map->Items.empty(), "build nav map items");
            Win3DDeleteTree(map);
        }
        if (const char* gamma = std::getenv("FL_SCENE_GAMMA")) {
            G_RenderGamma = Number(gamma);
            Check(G_RenderGamma > 0 && RenderMgrApplyGamma(), "apply recorded display gamma");
        }
        const FVector eye{Number(argv[7]), Number(argv[8]), Number(argv[9])};
        const FVector focus{Number(argv[10]), Number(argv[11]), Number(argv[12])};
        const char* crossing = std::getenv("FL_SCENE_FIRST_CROSSING");
        FVector outside{};
        if (crossing) {
            std::istringstream start(crossing);
            std::string trailing;
            Check(replay && preset == "modern" &&
                  bool(start >> outside.X >> outside.Y >> outside.Z) && !(start >> trailing) &&
                  std::isfinite(outside.X) && std::isfinite(outside.Y) && std::isfinite(outside.Z),
                  "invalid first crossing start");
        }
        INI_Reader emptyWaypointConfig;
        HUD_Waypoint waypoint(emptyWaypointConfig);
        const char* playerLane = std::getenv("FL_SCENE_PLAYER_LANE");
        const bool paired = std::getenv("FL_SCENE_PAIRED") != nullptr;
        FGameCamera localCamera{};
        FGameCamera& camera = playerLane ?
            *static_cast<FGameCamera*>(GetThirdPersonSpaceCamera()) : localCamera;
        if (!playerLane)
            GameCameraConstruct(&camera);
        SetClientSoundListenerObject(&camera);
        if (flight) {
            flight->Apply(camera, *replay, 0);
        } else if (replay) {
            replay->Apply(camera, crossing ? outside : eye);
        } else {
            const int viewport[] = {0, 0, int(Width), int(Height)};
            GameCameraApplyViewport(&camera, viewport);
            PlaceCamera(camera, eye, focus);
        }
        SetClientModernGraphics(preset == "modern");
        if (const char* samples = std::getenv("FL_SCENE_MSAA"))
            SetClientWorldMsaa(unsigned(Number(samples)));
        if (const char* quality = std::getenv("FL_SCENE_NEBULA"))
            NebulaVolume::SetQuality(unsigned(Number(quality)));
        if (const char* features = std::getenv("FL_SCENE_FEATURES")) {
            const unsigned mask = unsigned(Number(features));
            for (unsigned feature = 0; feature < 6; ++feature)
                SetClientWorldFeature(static_cast<ClientWorldFeature>(feature), (mask & (1u << feature)) != 0);
        }
        if (const char* quality = std::getenv("FL_SCENE_SHADOWS"))
            SetClientSunShadowQuality(unsigned(Number(quality)));
        if (const char* reflection = std::getenv("FL_SCENE_REFLECTION"))
            SetClientWorldReflectionMode(unsigned(Number(reflection)));
        const bool fixedStep = std::getenv("FL_SCENE_FIXED_STEP") != nullptr;
        const char* nebulaSeconds = std::getenv("FL_SCENE_NEBULA_SECONDS");
        const double recordedNebulaSeconds = nebulaSeconds ? Number(nebulaSeconds) : 0.0;
        Check(recordedNebulaSeconds >= 0.0, "negative recorded nebula time");
        if (fixedStep || flight)
            std::srand(1);
        if (fixedStep || flight || nebulaSeconds)
            NebulaVolume::SetFixtureSeconds(recordedNebulaSeconds);
        NebulaVolume::SetFixturePrewarm(!std::getenv("FL_SCENE_DISABLE_NEBULA_PREWARM"));
        runtime.Enter(argv[4]);
        Scenario scenario;
        if (playerLane)
            scenario.StartPlayerLane(playerLane, eye);
        else if (const char* hull = std::getenv("FL_SCENE_REPLAY_HULL"))
            scenario.StartReplayHull(hull);
        else if (argc == 16)
            scenario.Start(argv[13], argv[14], argv[15], focus);

        const fs::path path(argv[6]);
        unsigned frames = scenario.kind == Workload::Scene ? 1 : 180;
        if (const char* length = std::getenv("FL_SCENE_FRAMES")) {
            const float requested = Number(length);
            Check(requested >= 1 && requested <= 600, "frames must lie between 1 and 600");
            frames = unsigned(requested);
        }
        if (flight)
            frames = unsigned(flight->poses.size());
        bool modern = preset == "modern";
        const bool firstModern = std::getenv("FL_SCENE_FIRST_MODERN") != nullptr;
        constexpr unsigned changePresetFrame = 45;
        constexpr unsigned startCrossing = 24, endCrossing = 96;
        Check(!crossing || (!paired && !playerLane && frames > endCrossing + 3),
              "invalid first crossing configuration");
        Check(!firstModern || (!modern && !paired && frames > changePresetFrame + 3),
              "invalid first Modern configuration");
        const bool flyby = std::getenv("FL_SCENE_FLYBY") != nullptr;
        const bool depthWitness = std::getenv("FL_SCENE_DEPTH_WITNESS") != nullptr;
        const FVector right{camera.World[0], camera.World[3], camera.World[6]};
        const bool fixedExposure = std::getenv("FL_SCENE_FIXED_EXPOSURE") != nullptr;
        const bool pacedCapture = std::getenv("FL_SCENE_PACED_CAPTURE") != nullptr;
        const bool timingOnly = std::getenv("FL_SCENE_TIMING_ONLY") != nullptr;
        const bool frameTimeline = std::getenv("FL_SCENE_FRAME_TIMELINE") != nullptr;
        Check(!pacedCapture || (paired && !fixedStep && frames >= 390), "invalid paced capture configuration");
        using Clock = std::chrono::steady_clock;
        using Milliseconds = std::chrono::duration<double, std::milli>;
        struct FrameSample {
            double wallMs, limiterMs, snapshotMs;
            bool snapshot;
        };
        std::vector<FrameSample> timeline;
        if (frameTimeline)
            timeline.reserve(frames);
        constexpr unsigned pacedRequest = 60;
        const bool flightPaced = flight && std::getenv("FL_SCENE_FLIGHT_PACED") != nullptr;
        Clock::time_point requestTime{};
        FRpPairedCaptureResult pacedResult{};
        bool pairSaved = false;
        std::ofstream pacing;
        if (pacedCapture) {
            pacing.open(path.parent_path() / (path.stem().string() + "-pacing.csv"));
            Check(bool(pacing), "open capture pacing log");
            pacing << "frame,start_after_request_ms,frame_ms,pair_saved,capture_poll_ms,limiter_ms,"
                      "simulation_ms,render_submission_ms,compose_present_ms\n";
        }
        if (fixedExposure && modern && !paired) {
            // Use the renderer's own F12 exposure lock for comparison at identity exposure.
            auto prefix = path;
            prefix.replace_extension();
            Check(runtime.native->BeginPairedCapture(prefix.c_str()) >= 0, "lock fixture exposure");
        }
        if (const char* setup = std::getenv("FL_SCENE_SETTLE")) {
            const unsigned settle = unsigned(Number(setup));
            for (unsigned frame = 0; frame < settle; ++frame) {
                // Let the scene set the next clear color before its first recorded frame.
                for (auto* nebula : StarSysNebulaList())
                    NebulaUpdate(nebula, &camera, Step);
                Render(camera, modern, false, false, !replay);
                Check(DALib::Pipeline->SwapBuffers() >= 0, "settle initial scene");
            }
        }
        std::ofstream flightPoses;
        if (flight) {
            flightPoses.open(path.parent_path() / (path.stem().string() + "-poses.csv"));
            Check(bool(flightPoses), "open rendered camera log");
            flightPoses << "frame,x,y,z,m00,m01,m02,m10,m11,m12,m20,m21,m22,half_fov_x,half_fov_y\n"
                        << std::setprecision(9);
        }
        FRpRendererStats before{}, after{};
        runtime.native->GetRendererStats(&before);
        FrameTimings timings(*runtime.native, frames);
        for (unsigned frame = 0; frame < frames; ++frame) {
            const auto frameStarted = Clock::now();
            analyzer::Scope frameScope(analyzer::Id::Frame);
            const auto pollStarted = Clock::now();
            if (pacedCapture && frame > pacedRequest && !pairSaved &&
                runtime.native->PollPairedCapture(&pacedResult, false)) {
                Check(SUCCEEDED(pacedResult.result[0]) && SUCCEEDED(pacedResult.result[1]), "write paced pair");
                pairSaved = true;
            }
            TickClientNebulaPrewarm();
            const auto beforeLimiter = Clock::now();
            if (flight) {
                if (flightPaced)
                    TickClientFrameTimer();
                SetClientFixtureFrameTime(Step);
                NebulaVolume::SetFixtureSeconds(recordedNebulaSeconds + double(frame) / 60.0);
                flight->Apply(camera, *replay, frame, &flightPoses);
                scenario.TranslateReplayHull(flight->poses.front().position, flight->poses[frame].position);
            } else if (fixedStep) {
                SetClientFixtureFrameTime(Step);
                if (!nebulaSeconds)
                    NebulaVolume::SetFixtureSeconds(double(frame + 1) * Step);
            } else {
                UpdateClientTiming();
            }
            const auto afterLimiter = Clock::now();
            // The client pumps the F11 input after it has paced the current frame.
            if (firstModern && frame == changePresetFrame) {
                modern = true;
                SetClientModernGraphics(true);
            }
            analyzer::Count(analyzer::Id::PlaytestFrameState,
                            unsigned(analyzer::PlaytestPhase::Flight) + (modern ? 256 : 0));
            const auto beforeSimulation = pacedCapture ? Clock::now() : Clock::time_point{};
            timings.Begin();
            Timing::UpdateGlobalTime(Step);
            if (crossing && frame >= startCrossing && frame <= endCrossing) {
                const float progress = float(frame - startCrossing) / float(endCrossing - startCrossing);
                replay->Apply(camera, {outside.X + (eye.X - outside.X) * progress,
                                       outside.Y + (eye.Y - outside.Y) * progress,
                                       outside.Z + (eye.Z - outside.Z) * progress});
            }
            if (flyby) {
                // A fast sideways pass keeps the original sightline through the field.
                // Halfway through, cut abruptly to the opposite side of the same sightline.
                const float offset = frame < frames / 2 ? 16.f * frame :
                    16.f * (float(frame) - float(frames));
                PlaceCamera(camera, {eye.X + right.X * offset, eye.Y + right.Y * offset,
                                     eye.Z + right.Z * offset}, focus);
            }
            scenario.Advance(frame);
            if (frames == 1) {
                for (auto* nebula : StarSysNebulaList())
                    NebulaUpdate(nebula, &camera, Step);
            } else {
                StarSysUpdate(Step);
                ClientObjDb_UpdateAll(Step);
                TradeLaneDetachTick(Step);
                GameLightTickAll(Step);
                TickMaterialAnimationPlayback(Step);
                LightGridRebuild();
            }
            const bool captureFrame = paired && (pacedCapture ? frame == pacedRequest : frame + 1 == frames);
            const auto afterSimulation = pacedCapture ? Clock::now() : Clock::time_point{};
            if (captureFrame) {
                requestTime = Clock::now();
                SubmitCaptureComparison(camera, modern, *runtime.native, path);
                if (pacedCapture)
                    BeginClientCapturePacing();
                else
                    FinishCaptureComparison(*runtime.native);
            } else
                Render(camera, modern, depthWitness, analyzerSession.started && frame == 0, !replay);
            timings.End();
            const auto beforePresent = Clock::now();
            if (!captureFrame)
                Check(DALib::Pipeline->SwapBuffers() >= 0, "compose offscreen frame");
            if (firstModern || crossing) {
                using Milliseconds = std::chrono::duration<double, std::milli>;
                const auto presented = Clock::now();
                std::printf("entry_probe_frame=%u wall_ms=%.3f limiter_ms=%.3f submission_ms=%.3f present_ms=%.3f\n",
                            frame, Milliseconds(presented - frameStarted).count(),
                            Milliseconds(afterLimiter - beforeLimiter).count(),
                            Milliseconds(beforePresent - afterLimiter).count(),
                            Milliseconds(presented - beforePresent).count());
            }
            if (firstModern && frame >= changePresetFrame - 1 && frame <= changePresetFrame + 3) {
                using Milliseconds = std::chrono::duration<double, std::milli>;
                std::printf("preset_transition_frame=%u modern=%d wall_ms=%.3f\n",
                            frame, modern, Milliseconds(Clock::now() - frameStarted).count());
            }
            if (pacedCapture && frame >= pacedRequest) {
                using Milliseconds = std::chrono::duration<double, std::milli>;
                const auto afterPresent = Clock::now();
                pacing << frame << ',' << Milliseconds(frameStarted - requestTime).count() << ','
                       << Milliseconds(afterPresent - frameStarted).count() << ',' << pairSaved << ','
                       << Milliseconds(beforeLimiter - pollStarted).count() << ','
                       << Milliseconds(afterLimiter - beforeLimiter).count() << ','
                       << Milliseconds(afterSimulation - beforeSimulation).count() << ','
                       << Milliseconds(beforePresent - afterSimulation).count() << ','
                       << Milliseconds(afterPresent - beforePresent).count() << '\n';
            }
            const bool snapshot = !timingOnly && (flight
                ? frame % flight->captureEvery == 0 || frame + 1 == frames
                : !pacedCapture && !firstModern && !crossing && frames > 1 &&
                    (frame == 0 || frame == 92 || frame == 121 ||
                     ((scenario.kind == Workload::FogEffects || scenario.kind == Workload::CombatTarget) && frame == 31) ||
                     (flyby && (frame == frames / 2 - 1 || frame == frames / 2))));
            const auto beforeSnapshot = frameTimeline ? Clock::now() : Clock::time_point{};
            if (snapshot)
                SaveImage(path.parent_path() / (path.stem().string() + "-" + std::to_string(frame) + ".png"));
            if (frameTimeline) {
                const auto end = Clock::now();
                timeline.push_back({Milliseconds(end - frameStarted).count(),
                                    Milliseconds(afterLimiter - beforeLimiter).count(),
                                    snapshot ? Milliseconds(end - beforeSnapshot).count() : 0.0, snapshot});
            }
        }
        Check(!flight || bool(flightPoses), "write rendered camera log");
        Check(!pacedCapture || pairSaved, "paced pair did not finish");
        if (frameTimeline) {
            std::ofstream log(path.parent_path() / (path.stem().string() + "-frame-timeline.csv"));
            log << "frame,wall_ms,limiter_ms,fixture_snapshot_ms,fixture_snapshot\n";
            for (size_t frame = 0; frame < timeline.size(); ++frame) {
                const auto& sample = timeline[frame];
                log << frame << ',' << sample.wallMs << ',' << sample.limiterMs << ','
                    << sample.snapshotMs << ',' << sample.snapshot << '\n';
            }
            Check(bool(log), "write frame timeline");
        }
        SetClientSoundListenerObject(nullptr);
        runtime.native->GetRendererStats(&after);
        timings.Save(path.parent_path() / (path.stem().string() + "-timing.csv"));
        Check(after.drawCalls > before.drawCalls, "client scene submitted no draws");
        Check(scenario.kind == Workload::Scene || frames == 1 || scenario.events > 0,
              "workload submitted no effect events");
        SaveImage(path);
        if (fixedExposure && modern && !paired)
            runtime.native->CancelPairedCapture(E_ABORT);
        std::printf("\nPASS draws=%llu effect_events=%u texture_bytes=%llu output=%s\n",
                    static_cast<unsigned long long>(after.drawCalls - before.drawCalls),
                    scenario.events, static_cast<unsigned long long>(after.textureBytes), argv[6]);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
