// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "retail_layout.h"

#pragma once

// Retail Client/Space/JumpEffect.cpp — Nebula renderable (operator_new 0x2d0).
// See docs/re/freelancer.md (Space section).
//
// Layout notes (trees):
//   +0x04  VC6 tree nodes 0x5c (FUN_00509c30) — root@+0x08, head@+0x0c, count@+0x14
//   +0x38  zone_shell map (FUN_004e7f60, VC6 nodes 0x18) — a real std::map in the port
//   +0x270 GameLight* ambient (FUN_00537a90), driven by FUN_005097c0

#include "common_net.h"
#include "common_universe.h"
#include "texture_shapes.h"

#include <cstddef>
#include <map>

// FUN_00550180 — Clouds subobject (SpaceTerrainRenderComp), sizeof 0x12c.
// Also allocated by TexturePanels::Load for nested [Clouds] / Exterior panels.
struct FGameLight;

struct FNebulaPuff
{
    Vector Position; // retail +0x0
    float Color[3]; // retail +0xc
    float Radius; // retail +0x18
    int ShapeIndex; // retail +0x1c
    Vector LightningAnchor; // retail +0x20
    float LightningDirection[3]; // retail +0x2c
    float LightningTimer; // retail +0x38
    float LightningBrightness; // retail +0x3c
    float LightningScale; // retail +0x40
    float Velocity[3]; // retail +0x44
    unsigned char Active; // retail +0x50
    unsigned char Excluded; // retail +0x51
    unsigned char Reserved52[0x2];
    float Depth; // retail +0x54
};
static_assert(sizeof(FNebulaPuff) == 0x58, "FNebulaPuff retail extent");
static_assert(offsetof(FNebulaPuff, Position) == 0x0, "FNebulaPuff::Position");
static_assert(offsetof(FNebulaPuff, Color) == 0xc, "FNebulaPuff::Color");
static_assert(offsetof(FNebulaPuff, Radius) == 0x18, "FNebulaPuff::Radius");
static_assert(offsetof(FNebulaPuff, ShapeIndex) == 0x1c, "FNebulaPuff::ShapeIndex");
static_assert(offsetof(FNebulaPuff, LightningAnchor) == 0x20, "FNebulaPuff::LightningAnchor");
static_assert(offsetof(FNebulaPuff, LightningDirection) == 0x2c, "FNebulaPuff::LightningDirection");
static_assert(offsetof(FNebulaPuff, LightningTimer) == 0x38, "FNebulaPuff::LightningTimer");
static_assert(offsetof(FNebulaPuff, LightningBrightness) == 0x3c, "FNebulaPuff::LightningBrightness");
static_assert(offsetof(FNebulaPuff, LightningScale) == 0x40, "FNebulaPuff::LightningScale");
static_assert(offsetof(FNebulaPuff, Velocity) == 0x44, "FNebulaPuff::Velocity");
static_assert(offsetof(FNebulaPuff, Active) == 0x50, "FNebulaPuff::Active");
static_assert(offsetof(FNebulaPuff, Excluded) == 0x51, "FNebulaPuff::Excluded");
static_assert(offsetof(FNebulaPuff, Depth) == 0x54, "FNebulaPuff::Depth");
struct FNebulaClouds
{
    FNebulaPuff** Puffs; // retail +0x0
    int RequestedCount; // retail +0x4
    float DetailDensity; // retail +0x8
    int PuffCount; // retail +0xc
    int ActiveBudget; // retail +0x10
    int ActiveCount; // retail +0x14
    FTexShape* LightningShapes[4]; // retail +0x18
    FTexShape* PuffShapes[8]; // retail +0x28
    float Weights[8]; // retail +0x48
    int ShapeCount; // retail +0x68
    float Normal[3]; // retail +0x6c
    Vector PuffColors[2]; // retail +0x78
    float LightningColor[3]; // retail +0x90
    float LightningGap; // retail +0x9c
    float LightningDuration; // retail +0xa0
    float LightningSize; // retail +0xa4
    float PuffRadius; // retail +0xa8
    float DetailRadius; // retail +0xac
    float DriftSpeed; // retail +0xb0
    float MaxAlpha; // retail +0xb4
    float CentreAhead; // retail +0xb8
    float NearFadeReach; // retail +0xbc
    float MaxDistance; // retail +0xc0
    Universe::IZoneImmersion const* ImmersionZone; // retail +0xc4
    float LightRange; // retail +0xc8
    float LightColor[3]; // retail +0xcc
    unsigned char ReservedD8[0x4];
    float LightningIntensity; // retail +0xdc
    float Visibility; // retail +0xe0
    float NearFade[2]; // retail +0xe4
    unsigned char Loaded; // retail +0xec
    unsigned char ReservedED[0x3];
    unsigned FieldF0; // retail +0xf0
    float Centre[3]; // retail +0xf4
    float SpawnRadius; // retail +0x100
    float FullVisibility; // retail +0x104
    float DensityVisibility; // retail +0x108
    float ExclusionVisibility; // retail +0x10c
    int NoCloudBlend; // retail +0x110
    int ZWriteClouds; // retail +0x114
    int DisableClouds; // retail +0x118
    int DisableWisps; // retail +0x11c
    int DisableLightningBolts; // retail +0x120
    int DisableLightningFlash; // retail +0x124
    int DisableBatcher; // retail +0x128
};
RETAIL_LAYOUT_ASSERT(sizeof(FNebulaClouds) == 0x12c, "FNebulaClouds retail extent");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, Puffs) == 0x0, "FNebulaClouds::Puffs");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, RequestedCount) == 0x4, "FNebulaClouds::RequestedCount");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DetailDensity) == 0x8, "FNebulaClouds::DetailDensity");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, PuffCount) == 0xc, "FNebulaClouds::PuffCount");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, ActiveBudget) == 0x10, "FNebulaClouds::ActiveBudget");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, ActiveCount) == 0x14, "FNebulaClouds::ActiveCount");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, LightningShapes) == 0x18, "FNebulaClouds::LightningShapes");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, PuffShapes) == 0x28, "FNebulaClouds::PuffShapes");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, Weights) == 0x48, "FNebulaClouds::Weights");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, ShapeCount) == 0x68, "FNebulaClouds::ShapeCount");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, Normal) == 0x6c, "FNebulaClouds::Normal");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, PuffColors) == 0x78, "FNebulaClouds::PuffColors");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, LightningColor) == 0x90, "FNebulaClouds::LightningColor");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, LightningGap) == 0x9c, "FNebulaClouds::LightningGap");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, LightningDuration) == 0xa0, "FNebulaClouds::LightningDuration");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, LightningSize) == 0xa4, "FNebulaClouds::LightningSize");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, PuffRadius) == 0xa8, "FNebulaClouds::PuffRadius");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DetailRadius) == 0xac, "FNebulaClouds::DetailRadius");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DriftSpeed) == 0xb0, "FNebulaClouds::DriftSpeed");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, MaxAlpha) == 0xb4, "FNebulaClouds::MaxAlpha");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, CentreAhead) == 0xb8, "FNebulaClouds::CentreAhead");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, NearFadeReach) == 0xbc, "FNebulaClouds::NearFadeReach");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, MaxDistance) == 0xc0, "FNebulaClouds::MaxDistance");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, ImmersionZone) == 0xc4, "FNebulaClouds::ImmersionZone");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, LightRange) == 0xc8, "FNebulaClouds::LightRange");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, LightColor) == 0xcc, "FNebulaClouds::LightColor");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, LightningIntensity) == 0xdc, "FNebulaClouds::LightningIntensity");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, Visibility) == 0xe0, "FNebulaClouds::Visibility");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, NearFade) == 0xe4, "FNebulaClouds::NearFade");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, Loaded) == 0xec, "FNebulaClouds::Loaded");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, FieldF0) == 0xf0, "FNebulaClouds::FieldF0");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, Centre) == 0xf4, "FNebulaClouds::Centre");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, SpawnRadius) == 0x100, "FNebulaClouds::SpawnRadius");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, FullVisibility) == 0x104, "FNebulaClouds::FullVisibility");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DensityVisibility) == 0x108, "FNebulaClouds::DensityVisibility");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, ExclusionVisibility) == 0x10c, "FNebulaClouds::ExclusionVisibility");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, NoCloudBlend) == 0x110, "FNebulaClouds::NoCloudBlend");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, ZWriteClouds) == 0x114, "FNebulaClouds::ZWriteClouds");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DisableClouds) == 0x118, "FNebulaClouds::DisableClouds");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DisableWisps) == 0x11c, "FNebulaClouds::DisableWisps");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DisableLightningBolts) == 0x120, "FNebulaClouds::DisableLightningBolts");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DisableLightningFlash) == 0x124, "FNebulaClouds::DisableLightningFlash");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaClouds, DisableBatcher) == 0x128, "FNebulaClouds::DisableBatcher");
struct FNebulaExteriorBit
{
    float Position[3]; // retail +0x0
    float Radius; // retail +0xc
    FTexShape* Shape; // retail +0x10
    float Orientation[3]; // retail +0x14
};
RETAIL_LAYOUT_ASSERT(sizeof(FNebulaExteriorBit) == 0x20, "FNebulaExteriorBit retail extent");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaExteriorBit, Position) == 0x0, "FNebulaExteriorBit::Position");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaExteriorBit, Radius) == 0xc, "FNebulaExteriorBit::Radius");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaExteriorBit, Shape) == 0x10, "FNebulaExteriorBit::Shape");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaExteriorBit, Orientation) == 0x14, "FNebulaExteriorBit::Orientation");
struct FNebulaLightningSegment
{
    float Start[3]; // retail +0x0
    float End[3]; // retail +0xc
    float const* UV; // retail +0x18
};
RETAIL_LAYOUT_ASSERT(sizeof(FNebulaLightningSegment) == 0x1c, "FNebulaLightningSegment retail extent");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightningSegment, Start) == 0x0, "FNebulaLightningSegment::Start");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightningSegment, End) == 0xc, "FNebulaLightningSegment::End");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightningSegment, UV) == 0x18, "FNebulaLightningSegment::UV");
struct FNebulaLightning
{
    float Countdown; // retail +0x0
    unsigned char Reserved4[0x10];
    float Intensity; // retail +0x14
    float Field18; // retail +0x18
    float Color[3]; // retail +0x1c
    float Gap; // retail +0x28
    float Size; // retail +0x2c
    float Duration; // retail +0x30
    unsigned char Reserved34[0x4];
    FTextureRef const* Texture; // retail +0x38
    float Field3C[3]; // retail +0x3c
    FNebulaLightningSegment Segments[8]; // retail +0x48
    int Counters[8]; // retail +0x128
    Universe::IZone* Zone; // retail +0x148
    unsigned char Active; // retail +0x14c
    unsigned char Reserved14D[0x3];
};
RETAIL_LAYOUT_ASSERT(sizeof(FNebulaLightning) == 0x150, "FNebulaLightning retail extent");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Countdown) == 0x0, "FNebulaLightning::Countdown");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Intensity) == 0x14, "FNebulaLightning::Intensity");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Field18) == 0x18, "FNebulaLightning::Field18");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Color) == 0x1c, "FNebulaLightning::Color");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Gap) == 0x28, "FNebulaLightning::Gap");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Size) == 0x2c, "FNebulaLightning::Size");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Duration) == 0x30, "FNebulaLightning::Duration");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Texture) == 0x38, "FNebulaLightning::Texture");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Field3C) == 0x3c, "FNebulaLightning::Field3C");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Counters) == 0x128, "FNebulaLightning::Counters");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Zone) == 0x148, "FNebulaLightning::Zone");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Active) == 0x14c, "FNebulaLightning::Active");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaLightning, Segments) == 0x48, "FNebulaLightning::Segments");


// DAT_00679860 -- SpaceTerrainRenderComp.cpp's lazily filled I3DMathEngine (FUN_005b73e0 on
// first use). Readers: FUN_0054c8b0 (0x0054cb06, the band rings in cli_asteroid.cpp),
// FUN_00550d40 (0x00550e2f, 0x0055123e) and FUN_00551500 (0x0055156e, 0x005519f3, 0x00551b94).
struct I3DMathEngine;
extern I3DMathEngine* G_CloudsMath;

void NebulaCloudsConstruct(FNebulaClouds* Clouds);                 // FUN_00550180
void NebulaCloudsParseIni(FNebulaClouds* Clouds, class INI_Reader& Reader,
                          FShapeDB* Shapes); // FUN_00550240
void NebulaCloudsReleaseBits(FNebulaClouds* Clouds);               // FUN_005501e0 / 00550cf0
void NebulaCloudsRebuildBits(FNebulaClouds* Clouds);               // FUN_00550b60 (+ FUN_00550040)
void NebulaCloudsApplyDetail(FNebulaClouds* Clouds, float Detail); // FUN_005524a0
void NebulaCloudsRegenExcluded(FNebulaClouds* Clouds, void* ExclusionCtx); // FUN_005513b0
// FUN_00550d40 (__thiscall, RET 0x10) — per-frame puff update: fade, cull, sort, respawn,
// drift, move; active count at +0x14. Camera is an ICamera (vt+0x0c / vt+0x10).
void NebulaCloudsUpdate(FNebulaClouds* Clouds, void* Camera, float Dt, float Visibility,
                        Exclusion::NebulaExclusionZoneMgr* ExclusionMgr);
void NebulaCloudsDestroy(FNebulaClouds* Clouds, unsigned char Flags);

struct FNebulaCloudsListNode
{
    FNebulaCloudsListNode* Next;
    FNebulaCloudsListNode* Prev;
    FNebulaClouds* Clouds;
};

struct FNebulaZoneShell;
typedef std::map<unsigned, FNebulaZoneShell*> FNebulaZoneShellMap;

struct FNebulaEffectCompanion
{
    FNebulaEffectCompanion();
    ~FNebulaEffectCompanion();
    void* Values[4];
};

struct FNebulaCloudsListStorage
{
    FNebulaCloudsListStorage();
    ~FNebulaCloudsListStorage();
    unsigned Allocator; // Intentionally unwritten, as in the existing list constructor.
    FNebulaCloudsListNode* Sentinel;
    unsigned Count;
};
RETAIL_LAYOUT_ASSERT(sizeof(FNebulaEffectCompanion) == 0x10, "Nebula companion size");
RETAIL_LAYOUT_ASSERT(sizeof(FNebulaCloudsListStorage) == 0xc, "Nebula clouds list size");
RETAIL_LAYOUT_ASSERT(sizeof(FShapeDB) < 0x18, "ShapeDB fits reserved storage");
RETAIL_LAYOUT_ASSERT(sizeof(FNebulaZoneShellMap) < 0x14, "zone shell map fits reserved storage");

struct INebula
{
    virtual void Load(char const* FilePath, char const* ZoneName) = 0;
    virtual void Shutdown() = 0;
    virtual void Update(void* Camera, float Dt) = 0;
    virtual void DrawFogOverlay(void* Camera) = 0;
    virtual void DrawFogShell(void* Camera) = 0;
    virtual void DrawBoltsPass(void* Camera) = 0;
    virtual void DrawExclusionShell(void* Camera) = 0;
    virtual void DrawCloudsPanels(void* Camera) = 0;
    virtual float ZoneExteriorFactor(float const* CamPos3) = 0;
    virtual float GetFloat294() = 0;
    virtual float GetFloat2C4() = 0;
    virtual float GetFloat2C8() = 0;
    virtual float* CopyFogRgb(float* OutRgb3) = 0;
    virtual float* FillFogRgb(float* OutRgb3) = 0;
    virtual float GetFloat2AC() = 0;
    virtual float FogFactor(float const* CamPos3) = 0;
    virtual float GetFloat2B0() = 0;
    virtual float FogFarClamp(float Unused) = 0;
    virtual unsigned char const* GetAmbientBytes() = 0;
    virtual Universe::IZone* GetZone() = 0;
    virtual float GetZoneCenterRadius(float* OutPos3) = 0;
    virtual void Detail(float DetailLevel) = 0;
    virtual ~INebula() {}
};

#if defined(_M_IX86)
#pragma pack(push, 1)
#endif
struct FNebulaEffect : INebula
{
    FNebulaEffect();
    void Load(char const* FilePath, char const* ZoneName) override;
    void Shutdown() override;
    void Update(void* Camera, float Dt) override;
    void DrawFogOverlay(void* Camera) override;
    void DrawFogShell(void* Camera) override;
    void DrawBoltsPass(void* Camera) override;
    void DrawExclusionShell(void* Camera) override;
    void DrawCloudsPanels(void* Camera) override;
    float ZoneExteriorFactor(float const* CamPos3) override;
    float GetFloat294() override;
    float GetFloat2C4() override;
    float GetFloat2C8() override;
    float* CopyFogRgb(float* OutRgb3) override;
    float* FillFogRgb(float* OutRgb3) override;
    float GetFloat2AC() override;
    float FogFactor(float const* CamPos3) override;
    float GetFloat2B0() override;
    float FogFarClamp(float Unused) override;
    unsigned char const* GetAmbientBytes() override;
    Universe::IZone* GetZone() override;
    float GetZoneCenterRadius(float* OutPos3) override;
    void Detail(float DetailLevel) override;
    ~FNebulaEffect() override;

    FShapeDB Shapes;                                 // +0x04
#if defined(_M_IX86)
    unsigned char ShapePadding[0x18 - sizeof(FShapeDB)];
#endif
    float FrameDelta;                                // +0x1c
    Universe::IZone* Zone;                            // +0x20
    Exclusion::NebulaExclusionZone* CurrentExclusion;                                // +0x24 TODO: exclusion state
    float ExclusionImmersion;                                // +0x28 TODO: exclusion state
    unsigned char Flag2C;                            // +0x2c
    unsigned char Pad2D[3];
    FNebulaZoneShell* CurrentShell;                                // +0x30 TODO: exclusion state
    Exclusion::NebulaExclusionZoneMgr* ExclusionMgr;  // +0x34
    FNebulaZoneShellMap ZoneShells;                  // +0x38
#if defined(_M_IX86)
    unsigned char MapPadding[0x14 - sizeof(FNebulaZoneShellMap)];
#endif
    unsigned char NeedsRebuild;
    unsigned char Reserved4D[3];
    float SortTimer; // retail +0x50
    float FieldTimer54; // retail +0x54
    float RebuildTimer; // retail +0x58
    FTexShape* FillShape; // retail +0x5c
    FTexShape* ExteriorShapes[8]; // retail +0x60
    float ExteriorWeights[8]; // retail +0x80
    int ExteriorShapeCount; // retail +0xa0
    float BitRadius; // retail +0xa4
    float ExteriorColor[3]; // retail +0xa8
    float Opacity; // retail +0xb4
    float DetailOpacity; // retail +0xb8
    int PlaneSlices; // retail +0xbc
    int MinBits; // retail +0xc0
    int MaxBits; // retail +0xc4
    float RadiusLow; // retail +0xc8
    float RadiusHigh; // retail +0xcc
    float EquatorScale; // retail +0xd0
    float MoveBitPercent; // retail +0xd4
    unsigned FieldD8; // retail +0xd8
    int BitCount; // retail +0xdc
    FNebulaExteriorBit* Bits; // retail +0xe0
    FNebulaEffectCompanion Companion;                // +0xe4
    FNebulaCloudsListStorage Clouds;                  // +0xf4
    FNebulaLightning Lightning; // retail +0x100
    float BackgroundGap; // retail +0x250
    float BackgroundDuration; // retail +0x254
    float BackgroundTimer; // retail +0x258
    float BackgroundColor[3]; // retail +0x25c
    float BackgroundIntensity; // retail +0x268
    unsigned char BackgroundActive; // retail +0x26c
    unsigned char Reserved26D[0x3];
    FGameLight* AmbientLight; // retail +0x270
    float DynamicGap; // retail +0x274
    float DynamicDuration; // retail +0x278
    float DynamicTimer; // retail +0x27c
    float DynamicColor[3]; // retail +0x280
    float AmbientIntensity; // retail +0x28c
    float IntensityIncrease; // retail +0x290
    float Immersion; // retail +0x294
    float FogDistance;                                // +0x298
    float FogNear;                                    // +0x29c
    float FogColor[3]; // retail +0x2a0
    float CurrentFogNear; // retail +0x2ac
    float CurrentFogFar; // retail +0x2b0
    float ExclusionReach; // retail +0x2b4
    unsigned char OverlayOpaque;
    unsigned char Reserved2B9[3];
    float FogFarFloor; // retail +0x2bc
    unsigned char FlagLoaded;                         // +0x2c0
    unsigned char Reserved2C1[0x3];
    float SunBurnthroughIntensity; // retail +0x2c4
    float SunBurnthroughScale; // retail +0x2c8
    unsigned char HasAmbient; // retail +0x2cc
    unsigned char AmbientColor[3]; // retail +0x2cd
};
#if defined(_M_IX86)
#pragma pack(pop)
#endif

RETAIL_LAYOUT_ASSERT(sizeof(FNebulaEffect) == 0x2d0, "Nebula 0x2d0");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, Shapes) == 0x04, "Shapes +0x04");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FrameDelta) == 0x1c, "FrameDelta +0x1c");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, Companion) == 0xe4, "Companion +0xe4");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, Clouds) == 0xf4, "Clouds list +0xf4");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, Zone) == 0x20, "Zone +0x20");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, ExclusionMgr) == 0x34, "ExclusionMgr +0x34");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, ZoneShells) == 0x38, "zone_shell map +0x38");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, Clouds) + offsetof(FNebulaCloudsListStorage, Sentinel) == 0xf8, "CloudsList +0xf8");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FogDistance) == 0x298, "FogDistance +0x298");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FlagLoaded) == 0x2c0, "FlagLoaded +0x2c0");

FNebulaEffect* NebulaConstruct(FNebulaEffect* This);
FNebulaEffect* NebulaCreate();
void NebulaDestroy(FNebulaEffect* Nebula);

// LAB_00509ac0
void NebulaSetDetail(FNebulaEffect* Nebula, float Detail);

// FUN_00506600
void NebulaRebuild(FNebulaEffect* Nebula);

// FUN_00506cc0
void NebulaShutdown(FNebulaEffect* Nebula);

// LAB_00506f20 — vtable +0x08 (RET 8). Arg1 = camera ([ESP+0x3c] after the prologue, its
// vt+0xc gives the position); arg2 = frame dt, stored to +0x1c (506f20 MOV EAX,[ESP+8]).
// Caller: StarSysUpdate FUN_00554eb0 (PUSH dt; PUSH cam; CALL [EDX+8]).
void NebulaUpdate(FNebulaEffect* Nebula, void* Camera, float Dt);

// FUN_00507340 — bolt segment basis re-orient
void NebulaOrientBolts(FNebulaEffect* Nebula, float Tx, float Ty, float Tz);

// FUN_005074e0 — exclusion-shell fog frustum draw (+0x5c FTexShape*)
void NebulaUpdateBoltCamera(FNebulaEffect* Nebula, float CamX, float CamY, float CamZ);

// FUN_00507ed0 — bolt draw (Win3D quads + Pipeline RS 0x18)
void NebulaDrawBolts(FNebulaEffect* Nebula, void* Camera);

// FUN_00504cf0 — full object destructor body
void NebulaDestruct(FNebulaEffect* Nebula);

// FUN_00509b80 — PerfOptions "Nebula" apply: set global detail, walk StarSys list.
void NebulaApplyGlobalDetail(float Detail);

// FUN_00422440 (cdecl) — fog colour from float RGB (x255, clamped) and the raw float bits of
// FogStart / FogEnd into D3DRS 0x22 / 0x24 / 0x25, fog modes by pipeline state 0xd, FOGENABLE.
void FogApplyColorAndRange(float const* Rgb3, float FogStart, float FogEnd);

RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FrameDelta) == 0x1c, "FNebulaEffect::FrameDelta");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, CurrentExclusion) == 0x24, "FNebulaEffect::CurrentExclusion");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, ExclusionImmersion) == 0x28, "FNebulaEffect::ExclusionImmersion");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, CurrentShell) == 0x30, "FNebulaEffect::CurrentShell");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, SortTimer) == 0x50, "FNebulaEffect::SortTimer");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FieldTimer54) == 0x54, "FNebulaEffect::FieldTimer54");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, RebuildTimer) == 0x58, "FNebulaEffect::RebuildTimer");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FillShape) == 0x5c, "FNebulaEffect::FillShape");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, ExteriorShapes) == 0x60, "FNebulaEffect::ExteriorShapes");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, ExteriorWeights) == 0x80, "FNebulaEffect::ExteriorWeights");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, ExteriorShapeCount) == 0xa0, "FNebulaEffect::ExteriorShapeCount");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, BitRadius) == 0xa4, "FNebulaEffect::BitRadius");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, ExteriorColor) == 0xa8, "FNebulaEffect::ExteriorColor");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, Opacity) == 0xb4, "FNebulaEffect::Opacity");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, DetailOpacity) == 0xb8, "FNebulaEffect::DetailOpacity");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, PlaneSlices) == 0xbc, "FNebulaEffect::PlaneSlices");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, MinBits) == 0xc0, "FNebulaEffect::MinBits");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, MaxBits) == 0xc4, "FNebulaEffect::MaxBits");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, RadiusLow) == 0xc8, "FNebulaEffect::RadiusLow");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, RadiusHigh) == 0xcc, "FNebulaEffect::RadiusHigh");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, EquatorScale) == 0xd0, "FNebulaEffect::EquatorScale");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, MoveBitPercent) == 0xd4, "FNebulaEffect::MoveBitPercent");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FieldD8) == 0xd8, "FNebulaEffect::FieldD8");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, BitCount) == 0xdc, "FNebulaEffect::BitCount");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, Bits) == 0xe0, "FNebulaEffect::Bits");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, BackgroundGap) == 0x250, "FNebulaEffect::BackgroundGap");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, BackgroundDuration) == 0x254, "FNebulaEffect::BackgroundDuration");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, BackgroundTimer) == 0x258, "FNebulaEffect::BackgroundTimer");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, BackgroundColor) == 0x25c, "FNebulaEffect::BackgroundColor");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, BackgroundIntensity) == 0x268, "FNebulaEffect::BackgroundIntensity");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, BackgroundActive) == 0x26c, "FNebulaEffect::BackgroundActive");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, AmbientLight) == 0x270, "FNebulaEffect::AmbientLight");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, DynamicGap) == 0x274, "FNebulaEffect::DynamicGap");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, DynamicDuration) == 0x278, "FNebulaEffect::DynamicDuration");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, DynamicTimer) == 0x27c, "FNebulaEffect::DynamicTimer");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, DynamicColor) == 0x280, "FNebulaEffect::DynamicColor");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, AmbientIntensity) == 0x28c, "FNebulaEffect::AmbientIntensity");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, IntensityIncrease) == 0x290, "FNebulaEffect::IntensityIncrease");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, Immersion) == 0x294, "FNebulaEffect::Immersion");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FogDistance) == 0x298, "FNebulaEffect::FogDistance");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FogNear) == 0x29c, "FNebulaEffect::FogNear");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FogColor) == 0x2a0, "FNebulaEffect::FogColor");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, CurrentFogNear) == 0x2ac, "FNebulaEffect::CurrentFogNear");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, CurrentFogFar) == 0x2b0, "FNebulaEffect::CurrentFogFar");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, ExclusionReach) == 0x2b4, "FNebulaEffect::ExclusionReach");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, FogFarFloor) == 0x2bc, "FNebulaEffect::FogFarFloor");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, SunBurnthroughIntensity) == 0x2c4, "FNebulaEffect::SunBurnthroughIntensity");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, SunBurnthroughScale) == 0x2c8, "FNebulaEffect::SunBurnthroughScale");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, HasAmbient) == 0x2cc, "FNebulaEffect::HasAmbient");
RETAIL_LAYOUT_ASSERT(offsetof(FNebulaEffect, AmbientColor) == 0x2cd, "FNebulaEffect::AmbientColor");
