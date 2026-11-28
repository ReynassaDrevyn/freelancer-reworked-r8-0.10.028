// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "retail_layout.h"

#pragma once

// Retail SunEffect / StarSphere — freelancer.exe PTR_FUN_005db658 (7 slots).
// Source path (embedded): Client\space\StarSphere.h. Epic: star-sphere.
// Distinct from TexturePanels (PTR_LAB_005db1b4) and from skybox "star_sphere" perf option.
//
// Layout from FUN_00510d10 ctor + LAB_00511020 Load stores. Child at +0x14 is 0x30c
// (FUN_0050d300); glow descriptors at +0x10/+0x0c are 0x50 (star_glow / star_center).

#include <cstddef>
struct FTexShape;

// FUN_004215b0 — write identity 3×3 into Out9 (nine floats, no translation).
void Win3DIdentityRotation3x3(float* Out9);

// FUN_00422690 (cdecl) — GWin3DModelview = ObjectOrNull ? view(vt+0x40, __stdcall) * Matrix12
// : Matrix12; pipeline state 7 set -> SetModelview, else SetView(view or identity) +
// SetWorld(Matrix12). ObjectOrNull is a camera (TexturePanelsDrawPiece 0050b6ba) or null
// (DrawClouds 005518c6, the UI tables).
void Win3DBindModelview(void* ObjectOrNull, float const* Matrix12);

// Star-glow CacheString-ish record (0x50). Shape name: length@+0, chars@+4 (0x20).
struct FStarGlowDesc
{
    unsigned ShapeLen;       // +0x00  FUN_00417c50 return length
    char ShapeName[0x20];    // +0x04
    float Scale;             // +0x24
    float InnerColor[3];     // +0x28
    float OuterColor[3];     // +0x34
    float Alpha;             // +0x40
    unsigned Field44;        // +0x44
    FTexShape const* Shape;        // +0x48
    unsigned char Field4C;   // +0x4c
    unsigned char Pad4D[3];
};
RETAIL_LAYOUT_ASSERT(sizeof(FStarGlowDesc) == 0x50, "star_glow desc 0x50");

// SunEffect body at StarSphere+0x14 (operator_new 0x30c, FUN_0050d300).
struct FCoronaSlot
{
    float X; // retail +0x0
    float Y; // retail +0x4
    float U; // retail +0x8
    float V; // retail +0xc
    float Alpha; // retail +0x10
    unsigned char Updated; // retail +0x14
    unsigned char Reserved15[0x3];
};
static_assert(sizeof(FCoronaSlot) == 0x18, "FCoronaSlot retail extent");
static_assert(offsetof(FCoronaSlot, X) == 0x0, "FCoronaSlot::X");
static_assert(offsetof(FCoronaSlot, Y) == 0x4, "FCoronaSlot::Y");
static_assert(offsetof(FCoronaSlot, U) == 0x8, "FCoronaSlot::U");
static_assert(offsetof(FCoronaSlot, V) == 0xc, "FCoronaSlot::V");
static_assert(offsetof(FCoronaSlot, Alpha) == 0x10, "FCoronaSlot::Alpha");
static_assert(offsetof(FCoronaSlot, Updated) == 0x14, "FCoronaSlot::Updated");
struct FSunEffectBody
{
    FCoronaSlot Inner[13]; // retail +0x0
    FCoronaSlot Outer[12]; // retail +0x138
    int EdgeFlags[12]; // retail +0x258
    float InnerColor[3]; // retail +0x288
    float MidColor[3]; // retail +0x294
    float OuterColor[3]; // retail +0x2a0
    float RadiusScale; // retail +0x2ac
    int Lod; // retail +0x2b0
    int MaxLod; // retail +0x2b4
    int MinLod; // retail +0x2b8
    unsigned ShapeLength; // retail +0x2bc
    char ShapeName[32]; // retail +0x2c0
    FTexShape const* Shape; // retail +0x2e0
    unsigned char HasAlpha; // retail +0x2e4
    unsigned char Reserved2E5[0x3];
    float FadeIn; // retail +0x2e8
    float FadeOut; // retail +0x2ec
    float InteriorTween; // retail +0x2f0
    float RayTween; // retail +0x2f4
    int LodThresholds[5]; // retail +0x2f8
};
RETAIL_LAYOUT_ASSERT(sizeof(FSunEffectBody) == 0x30c, "FSunEffectBody retail extent");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, Inner) == 0x0, "FSunEffectBody::Inner");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, Outer) == 0x138, "FSunEffectBody::Outer");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, EdgeFlags) == 0x258, "FSunEffectBody::EdgeFlags");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, InnerColor) == 0x288, "FSunEffectBody::InnerColor");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, MidColor) == 0x294, "FSunEffectBody::MidColor");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, OuterColor) == 0x2a0, "FSunEffectBody::OuterColor");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, RadiusScale) == 0x2ac, "FSunEffectBody::RadiusScale");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, Lod) == 0x2b0, "FSunEffectBody::Lod");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, MaxLod) == 0x2b4, "FSunEffectBody::MaxLod");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, MinLod) == 0x2b8, "FSunEffectBody::MinLod");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, ShapeLength) == 0x2bc, "FSunEffectBody::ShapeLength");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, ShapeName) == 0x2c0, "FSunEffectBody::ShapeName");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, Shape) == 0x2e0, "FSunEffectBody::Shape");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, HasAlpha) == 0x2e4, "FSunEffectBody::HasAlpha");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, FadeIn) == 0x2e8, "FSunEffectBody::FadeIn");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, FadeOut) == 0x2ec, "FSunEffectBody::FadeOut");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, InteriorTween) == 0x2f0, "FSunEffectBody::InteriorTween");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, RayTween) == 0x2f4, "FSunEffectBody::RayTween");
RETAIL_LAYOUT_ASSERT(offsetof(FSunEffectBody, LodThresholds) == 0x2f8, "FSunEffectBody::LodThresholds");


// Lens-flare / spines child shell (0x40). Load parsers FUN_0050f3a0 / 0050fba0 fill
// the element ranges; draw (FUN_0050f850 / 00510160) walks [Begin, End).
struct FSunSpine
{
    float Cos; // retail +0x0
    float Sin; // retail +0x4
    float Length; // retail +0x8
    float Width; // retail +0xc
    float InnerColor[3]; // retail +0x10
    float OuterColor[3]; // retail +0x1c
    float Alpha; // retail +0x28
};
static_assert(sizeof(FSunSpine) == 0x2c, "FSunSpine retail extent");
static_assert(offsetof(FSunSpine, Cos) == 0x0, "FSunSpine::Cos");
static_assert(offsetof(FSunSpine, Sin) == 0x4, "FSunSpine::Sin");
static_assert(offsetof(FSunSpine, Length) == 0x8, "FSunSpine::Length");
static_assert(offsetof(FSunSpine, Width) == 0xc, "FSunSpine::Width");
static_assert(offsetof(FSunSpine, InnerColor) == 0x10, "FSunSpine::InnerColor");
static_assert(offsetof(FSunSpine, OuterColor) == 0x1c, "FSunSpine::OuterColor");
static_assert(offsetof(FSunSpine, Alpha) == 0x28, "FSunSpine::Alpha");

struct FStarFxChild40
{
    unsigned char Allocator; // retail +0x0
    unsigned char Reserved1[0x3];
    unsigned char* Begin; // retail +0x4
    unsigned char* End; // retail +0x8
    unsigned char* Capacity; // retail +0xc
    unsigned ShapeLength; // retail +0x10
    char ShapeName[32]; // retail +0x14
    FTexShape const* Shape; // retail +0x34
    float MinRadius; // retail +0x38
    float MaxRadius; // retail +0x3c
};
RETAIL_LAYOUT_ASSERT(sizeof(FStarFxChild40) == 0x40, "FStarFxChild40 retail extent");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, Allocator) == 0x0, "FStarFxChild40::Allocator");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, Begin) == 0x4, "FStarFxChild40::Begin");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, End) == 0x8, "FStarFxChild40::End");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, Capacity) == 0xc, "FStarFxChild40::Capacity");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, ShapeLength) == 0x10, "FStarFxChild40::ShapeLength");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, ShapeName) == 0x14, "FStarFxChild40::ShapeName");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, Shape) == 0x34, "FStarFxChild40::Shape");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, MinRadius) == 0x38, "FStarFxChild40::MinRadius");
RETAIL_LAYOUT_ASSERT(offsetof(FStarFxChild40, MaxRadius) == 0x3c, "FStarFxChild40::MaxRadius");


struct IObjInspect;
struct FStarSphere;

// StarEffects::Star — seven thiscall virtual methods.
struct FStarSphere
{
    explicit FStarSphere(IObjInspect* InOwner); // FUN_00510d10
    virtual ~FStarSphere();                     // +0x00 FUN_00510ef0 / FUN_00510f10
    virtual int Load(char const* IniPath, char const* Nickname); // +0x04
    virtual void UpdateIntensity(float Dt);                     // +0x08
    virtual void DrawSimple(void* Camera);                      // +0x0c
    virtual void Draw(void* Camera, float Dt);                   // +0x10
    virtual void DrawFlare(void* Camera, float Dt);              // +0x14
    virtual void DrawBillboard(void* Camera, float A, float B);   // +0x18

    IObjInspect* Owner;              // +0x04 borrowed solar IObjRW primary base
    float Radius;                    // +0x08  default 1000
    FStarGlowDesc* StarCenter;       // +0x0c
    FStarGlowDesc* StarGlow;         // +0x10
    FSunEffectBody* SunBody;         // +0x14  lens_glow target
    FStarFxChild40* LensFlare;       // +0x18
    FStarFxChild40* Spines;          // +0x1c
    float IntensityFadeIn;           // +0x20  default 1
    float IntensityFadeOut;          // +0x24  default 1
    float ZoneOcclusionFadeIn;       // +0x28  default 2
    float ZoneOcclusionFadeOut;      // +0x2c  default 2
    float Field30;                   // +0x30  pi
    float ZoneOcclusion;             // +0x34  approaches FUN_00511b90
    float Field38;                   // +0x38  1 − FUN_0050f2a0(SunBody)
    unsigned char Pad3C[0x24];       // +0x3c .. +0x5f
    float Dt;                        // +0x60  UpdateIntensity stores Dt (RET 4)
    float Intensity;                 // +0x64  default 1
    float WorldPos[3];               // +0x68 .. +0x70  owner position in VIEW space (Draw 0x511dc0)
    float Pad74;                     // +0x74
    float ScreenDepth;               // +0x78  Project OutZ
    float ScreenX;                   // +0x7c  Project OutX
    float ScreenY;                   // +0x80  Project OutY
    float ScreenZFlat;               // +0x84  forced 0 for 2D corona
    float PixelScale;                // +0x88  znear·xscale / depth
};
RETAIL_LAYOUT_ASSERT(offsetof(FStarSphere, SunBody) == 0x14, "SunBody +0x14");
RETAIL_LAYOUT_ASSERT(offsetof(FStarSphere, Dt) == 0x60, "Dt +0x60");
RETAIL_LAYOUT_ASSERT(offsetof(FStarSphere, Intensity) == 0x64, "Intensity +0x64");
RETAIL_LAYOUT_ASSERT(offsetof(FStarSphere, WorldPos) == 0x68, "WorldPos +0x68");
RETAIL_LAYOUT_ASSERT(offsetof(FStarSphere, PixelScale) == 0x88, "PixelScale +0x88");

// DAT_0067509c — SunEffect perf quality (LAB_00510bf0). Draw/DrawFlare gate on > 0.
extern float G_SunEffectQuality;

// FUN_0050c950 — parse [star_glow] nickname into Desc from IniPath. Returns 0 on ok.
int StarGlowLoadFromIni(FStarGlowDesc* Desc, char const* IniPath, char const* Nickname);
// FUN_0050d420 — parse [lens_glow] into SunBody. Returns 0 on ok.
int LensGlowLoadFromIni(FSunEffectBody* Body, char const* IniPath, char const* Nickname);
// FUN_0050f3a0 — parse [lens_flare] into child at StarSphere+0x18. Returns 0 on ok.
int LensFlareLoadFromIni(FStarFxChild40* Flare, char const* IniPath, char const* Nickname);
// FUN_0050fba0 — parse [spines] into child at StarSphere+0x1c. Returns 0 on ok.
int SpinesLoadFromIni(FStarFxChild40* Spines, char const* IniPath, char const* Nickname);
// FUN_0050d930 — bake corona ring positions/UVs after lens_glow load.
int SunBodyBakeCorona(FSunEffectBody* Body);
// FUN_0050d300
FSunEffectBody* SunEffectBodyInit(FSunEffectBody* Body);
// FUN_00510f90 — solar\\StarArch.ini path + Pipeline block + shapes load.
void LoadSolarStarArchIni();
// FUN_00511010 — clear the StarArch ShapeDB (DAT_006750a0); called by the space teardown
// FUN_0054aec0 (DestroySpaceState, 0x0054afb6).
void ClearSolarStarArchShapes();


// The live star list, a std::list<FStarSphere*> at DAT_0067517c: allocator byte, head (the
// sentinel, DAT_00675180), size (DAT_00675184). Its static initializer FUN_0050c580 allocates the
// self-linked sentinel and registers LAB_0050c5c0, which frees every node and the sentinel.
struct FStarSphereListNode
{
    FStarSphereListNode* Next; // +0x00
    FStarSphereListNode* Prev; // +0x04
    FStarSphere* Sphere;       // +0x08
};
struct FStarSphereList
{
    unsigned char AllocatorByte;   // +0x00 DAT_0067517c
    unsigned char Pad01[3];
    FStarSphereListNode* Sentinel; // +0x04 DAT_00675180
    int Count;                     // +0x08 DAT_00675184
};

// FUN_0050c620 -- &DAT_0067517c. Walked by the cockpit env-fx passes (FUN_0051c970 / 0051c9e0)
// and the field draw (space_scene_obj_draw.cpp), and by the SunEffect perf apply LAB_00510bf0.
FStarSphereList* StarSphereList();
// FUN_0050c630 (cdecl) -- new FStarSphere (0x8c, FUN_00510d10 with Owner), appended to the list;
// returns the list's last element. Caller: the solar ini reader FUN_005485c0 ("star").
FStarSphere* StarSphereCreateListed(IObjInspect* Owner);
// FUN_0050c6e0 -- slot 0 (deleting destructor, flag 1) on every non-null element, then every
// node erased. Caller: StarSys leave FUN_00554ab0 at 0x00554c12.
void StarSphereDestroyAll();
// FUN_005125f0 (thiscall on the sphere, RET 4) -- the owner's (+4) IObjInspect slot 0
// get_position copied into *Out; returns Out. No tests. Callers: the Ship draw LAB_00546050
// (0x00546206) and the Solar radius slot FUN_00548110 (0x00548125).
class Vector;
Vector* StarSphereGetOwnerPosition(FStarSphere const* Sphere, Vector* Out);
// FUN_00512620 (thiscall on the sphere) -- max(glow scale, centre scale or 0) * Radius; the glow
// is read with no test. Caller: the Solar radius slot FUN_00548110 (0x00548144).
float StarSphereMaxGlowScale(FStarSphere const* Sphere);
