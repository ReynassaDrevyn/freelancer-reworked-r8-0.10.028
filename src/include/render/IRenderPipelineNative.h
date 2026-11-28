#pragma once
#include "dacom.h"
#include <cstdint>
struct ID3D11Device;
struct ID3D11DeviceContext;
// Optional M12 interface. RP8 and RP9 do not expose it. Native pointers are
// borrowed until ShutdownPipeline; consumers must release resources before it.
inline constexpr char RpNativeInterface[] = "Reworked_IRenderPipelineNative_5";
struct FPlaytestDrawState;
struct FRpDrawMaterial;

// Optional fixed-function DRAWSTATE extension. All pointers are borrowed for the marked scene.
inline constexpr char RpDrawTraceInterface[] = "Reworked_IRpDrawTrace_1";
struct IRpDrawTrace : IDAComponent {
  virtual void DACOM_API SetDrawTraceFrame(FPlaytestDrawState*) = 0;
  virtual void DACOM_API SetDrawTraceMaterial(const char* name, uint32_t crc, FRpDrawMaterial*) = 0;
};

struct FRpRendererStats {
  std::uint64_t drawCalls, textureBytes, retainedCpuBytes;
  unsigned shaderVariants, shaderCompiles, width, height;
  double warmupMilliseconds;
};
// Linear radiance projected onto the constant and three directional
// spherical harmonics bands, in world space.
struct FRpWorldEnvironment { float coefficients[4][4]{}; };
using RpWorldCubeDraw = void (*)(void* user, unsigned face, unsigned extent);
// D3D cube faces in Freelancer's world space, with the lookup Z axis reversed.
// The first vector points into the face, and the second points up.
inline constexpr float RpWorldCubeAxes[6][2][3] = {
    {{1,0,0}, {0,1,0}}, {{-1,0,0}, {0,1,0}},
    {{0,1,0}, {0,0,1}}, {{0,-1,0}, {0,0,-1}},
    {{0,0,-1}, {0,1,0}}, {{0,0,1}, {0,1,0}},
};
// The orthographic capture camera looks along -Z in its local coordinates.
struct FRpSunCascade {
    float center[3]{}, position[3]{}, orientation[9]{};
    float radius = 0, depth = 0;
    unsigned extent = 0;
};
using RpSunShadowDraw = void (*)(void *user, const FRpSunCascade &cascade);
using RpOverlayCallback = void (*)(void *user);
struct FRpPairedCaptureResult {
  GENRESULT result[2]{}; // Classic, Modern
  std::uint64_t finishedQpc[2]{};
};
struct IRenderPipelineNative : IDAComponent {
  virtual ID3D11Device *DACOM_API GetNativeDevice() = 0;
  virtual ID3D11DeviceContext *DACOM_API GetNativeContext() = 0;
  // Called after gamma/scene composition and before Present. Native GPU state
  // is isolated/restored. Callback must not reenter IRenderPipeline or Present.
  virtual void DACOM_API SetOverlayCallback(RpOverlayCallback callback,
                                            void *user) = 0;
  virtual GENRESULT DACOM_API GetRendererStats(FRpRendererStats *out) = 0;
  // Settings apply at the next world pass. Counts of 1 disable each filter.
  virtual void DACOM_API SetWorldQuality(unsigned samples, unsigned anisotropy) = 0;
  // The space camera's scene and cockpit go here. The HUD and Win3D keep
  // using the regular single-sample target after EndWorldPass.
  virtual void DACOM_API SetWorldColor(bool hdr, float bloom) = 0;
  virtual void DACOM_API SetWorldEnvironment(const FRpWorldEnvironment &environment) = 0;
  virtual void DACOM_API RegisterWorldTexture(void *texture, const char *name) = 0;
  virtual void DACOM_API BeginWorldPass() = 0;
  virtual void DACOM_API EndWorldPass() = 0;
  virtual void DACOM_API SetWorldLegacySurface(bool legacy) = 0;
  virtual GENRESULT DACOM_API BeginPairedCapture(const wchar_t *prefix) = 0;
  virtual GENRESULT DACOM_API CopyPairedCaptureView(bool modern) = 0;
  virtual void DACOM_API CancelPairedCapture(GENRESULT reason) = 0;
  // Progresses the readback by at most one view per frame. Waiting is for teardown only.
  virtual bool DACOM_API PollPairedCapture(FRpPairedCaptureResult *result, bool waitForEncoder) = 0;
  // Capture happens at system load. The callback draws one legacy view per face.
  virtual bool DACOM_API BakeWorldEnvironment(RpWorldCubeDraw, void*, uint32_t) { return false; }
  virtual void DACOM_API SetWorldCamera(const float*, const float*) {}
  virtual bool DACOM_API IsWorldLightingActive() const { return false; }
  virtual void DACOM_API SelectWorldProbe(uint32_t, const float*, float, float,
                                         RpWorldCubeDraw, void*, uint32_t) {}
  virtual bool DACOM_API BakeSunShadows(const float*, const float*, unsigned, float,
                                      RpSunShadowDraw, void*) { return false; }
};

inline constexpr char RpModernLookInterface[] = "Reworked_IRpModernLook_2";
struct IRpModernLook : IDAComponent {
  virtual void DACOM_API ConfigureModernLook(bool sunlight, bool asteroidSurfaces) = 0;
  virtual bool DACOM_API SetAsteroidPass(bool active) = 0;
  virtual void DACOM_API SetNebulaAsteroidMaterial(bool active) = 0;
};
