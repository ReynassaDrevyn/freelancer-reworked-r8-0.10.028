// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#pragma once

// M13 zone-driven spatial reconstruction through the RP11 Modern world pass.
// Classic retains the authored fog, billboards, and fog planes.

struct FNebulaEffect;
struct ICamera;

namespace Universe
{
    struct IZone;
}

namespace NebulaVolume
{
    // StarSys [Nebula] loader (star_sys.cpp), after FNebulaEffect::Load: remembers the nebula
    // (the set the volume picks from) and its file name for the [NebulaOverride] file= match.
    void RegisterNebula(FNebulaEffect* Nebula, char const* File);
    // NebulaDestroy (cli_nebula.cpp): forgets the nebula.
    void UnregisterNebula(FNebulaEffect* Nebula);

    void LoadSettings(char const* iniPath);
    // Prepare immutable noise and shader programs during system loading.
    void Prepare();
    void Prewarm(unsigned samples, bool duringEntry);
    void SetQuality(unsigned tier);
    unsigned Quality();
    void Shutdown();

    // SpaceObjDrawPass, right after the field controller is picked: chooses the nebulae the
    // volume draws this frame -- every registered nebula the camera is inside, and with
    // [Nebula] exterior those within exterior_max_distance of their surface, nearest first, at
    // most max_nebulae. Controller / Enclosure are DAT_00675244 / DAT_0067524c; bNebulaOption:
    // the [EFFECTS] and NEBULA game options (off = nothing, as retail draws no nebula then);
    // SceneFar: the far plane the opaque scene is drawn with outside a nebula's core (a nebula
    // whose surface lies beyond it is drawn in the far bucket's painter order instead of over
    // the opaque scene).
    // Then runs the lightning: strikes inside the drawn nebulae's clouds (point lights of the
    // ray march) and the ship light they drive. With nothing drawn every strike goes and a
    // light the strikes drove is left dark for retail.
    void BeginFrame(ICamera* Camera, FNebulaEffect* Controller, int Enclosure, bool bNebulaOption,
                    float SceneFar);
    // NebulaAmbientTick (cli_nebula.cpp, FUN_005097c0): true while the volume's lightning
    // strikes drive this nebula's [DynamicLightning] GameLight (+0x270) -- the camera fully
    // inside it, the volume drawing it with lightning_enabled and lightning_lights_ships; the
    // retail random-direction flash then stays out. False on RP8 and whenever the volume is
    // off.
    bool DrivesNebulaLight(FNebulaEffect const* Nebula);
    // True between BeginFrame and Draw when at least one nebula will be drawn.
    bool IsActive();
    // True between BeginFrame and Draw when the volume draws this nebula.
    bool IsActiveFor(FNebulaEffect const* Nebula);
    // Retail-part switches ([Nebula] replace_*), only meaningful while active. The exterior ones
    // (object fog, bits, fill sheets) answer true only while the volume draws the nebula at full
    // strength (closer than exterior_max_distance - exterior_fade_distance): in the fade band
    // both are drawn.
    // ReplacesObjectFog gates StarSysApplyObjectLighting's fog block (FUN_005554d0), which
    // every fogged object goes through with its containing nebula: ships and solars
    // (Gameobj +0x38) and asteroid fields with contains_fog_zone (CliAsteroidAmbientPass hands
    // it the field controller), so asteroids inside the volume lose their D3D fog too.
    bool ReplacesObjectFog(FNebulaEffect const* Nebula);
    bool ReplacesFogOverlay(FNebulaEffect const* Nebula);
    bool ReplacesClouds(FNebulaEffect const* Nebula);
    // FNebulaEffect::DrawBoltsPass -> NebulaDrawBolts (the exterior billboards, FUN_00507ed0) and
    // FNebulaEffect::DrawFogShell -> NebulaUpdateBoltCamera (the two crossing fill sheets,
    // FUN_005074e0), both for the controller and for the far-bucket ZItemNebula nodes.
    bool ReplacesExteriorBits(FNebulaEffect const* Nebula);
    bool ReplacesFillSheets(FNebulaEffect const* Nebula);
    // [Nebula] real_background: while the volume draws the field controller from inside, also
    // fully inside, SpaceObjDrawPass draws the star sphere and clears to the system's space
    // colour instead of the fog colour -- the volume's haze provides the fog. True from
    // BeginFrame through the end of the frame (the clear colour is set after Draw); false when
    // the controller's draw failed.
    bool ShowsRealBackground();
    // SpaceObjDrawPass's far plane fully inside a field (retail: FogFarClamp, about [Fog] far
    // + 500): with [Nebula] extend_far_plane, pushed out to 1.5 march caps (the haze has hidden
    // everything there; the thinner haze would otherwise show objects popping in at retail's
    // plane) and at least past the extended asteroid spawn distance, at most MaxFar. RetailFar
    // unchanged when inactive.
    float InsideFarPlane(float RetailFar, float MaxFar);
    // CliAsteroidTickOne (cli_asteroid.cpp): the depth (metres along the view axis) out to which
    // the cube asteroids of the field in FieldZone should be drawn so that their spawn boundary
    // lies where the volume's haze leaves [Nebula] asteroid_spawn_transmittance (plus the
    // camera's distance to the nebula when outside it), at most asteroid_max_spawn_distance;
    // An optional style also widens the fade at the authored draw distance as the camera
    // enters the shell. SolidDistance bounds the part of the field that stays opaque.
    struct AsteroidViewRange
    {
        float Reach = 0.0f;
        float FadeFraction = 0.0f;
        float EdgeFade = 0.0f;
        float SolidDistance = 0.0f;
        float FieldDistance = 0.0f;
        float FadeSeconds = 0.0f;
        bool DarkMaterial = false;
    };
    AsteroidViewRange GetAsteroidViewRange(Universe::IZone const* FieldZone);
    // Extended interior cubes stay opaque and disappear into the fog at reach.
    bool OpaqueAsteroidFade();

    // What the frame draws that the scene depth does not hold, reported while active (between
    // BeginFrame and Draw; ignored otherwise). Each nebula pass uses what was drawn before it.
    // FStarSphere::DrawBillboard (the star glow / centre sprites, no depth test or write, also
    // the in-nebula burn-through): the star's world position, the sprite's half size (m) and its
    // alpha argument. Where the glow is most of the scene the volume attenuates the pixel by the
    // transmittance up to the star, not by the whole ray's (a star in front of a nebula stays
    // visible; behind it, it is hidden as before).
    void NoteStarGlow(float const* WorldPos, float Radius, float Alpha);
    // FClientSolarGameobj::Slot188 (planets and moons; the far bucket draws them without a depth
    // test): their bounding sphere ends the volume's rays like the scene depth would.
    void NoteOpaqueSphere(float const* WorldCentre, float Radius);
    // CliAsteroidTickOne's extended cube walk (GetAsteroidViewRange): its cubes fade out between
    // FadeEnd - FadeBand and FadeEnd (view depth, m) and still write depth while translucent;
    // the volume adds the medium behind them for the part they let through.
    void NoteAsteroidFade(float FadeEnd, float FadeBand, float CubeSize, bool smoothFade);

    // Queues volumes farthest first. The RP11 HDR pass marches them against scene depth.
    // Near and Far are the planes the scene was drawn with. Clears the client frame state.
    void Draw(ICamera* Camera, float Near, float Far);
}
