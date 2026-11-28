#include "playtest_trace.h"
#include "RP11.h"
#include "DeviceInfo.h"
#include "luaprofile.h"
#include "readfile.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <d3dcompiler.h>
#include <fstream>
#include <iterator>
#include <new>
#include <sstream>
namespace {
std::atomic<uint64_t> nextGpuGeneration{0};
constexpr GENRESULT Unsupported = -7;
const float Identity12[] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
DXGI_FORMAT GpuFormat(unsigned pf) {
  switch (pf) {
  case rp11::PixelBC5: return DXGI_FORMAT_BC5_UNORM;
  case rp11::PixelBC7: return DXGI_FORMAT_BC7_UNORM;
  case rp11::PixelBC7Srgb: return DXGI_FORMAT_BC7_UNORM_SRGB;
  default: break;
  }
  return pf == 10               ? DXGI_FORMAT_BC1_UNORM
         : pf == 11 || pf == 12 ? DXGI_FORMAT_BC2_UNORM
         : pf == 13 || pf == 14 ? DXGI_FORMAT_BC3_UNORM
                                : DXGI_FORMAT_B8G8R8A8_UNORM;
}
struct Rp11ColorFormat {
  DXGI_FORMAT storage, srgb;
};
Rp11ColorFormat ColorFormat(DXGI_FORMAT format) {
  switch (format) {
  case DXGI_FORMAT_B8G8R8A8_UNORM:
    return {DXGI_FORMAT_B8G8R8A8_TYPELESS, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB};
  case DXGI_FORMAT_BC1_UNORM:
    return {DXGI_FORMAT_BC1_TYPELESS, DXGI_FORMAT_BC1_UNORM_SRGB};
  case DXGI_FORMAT_BC2_UNORM:
    return {DXGI_FORMAT_BC2_TYPELESS, DXGI_FORMAT_BC2_UNORM_SRGB};
  case DXGI_FORMAT_BC3_UNORM:
    return {DXGI_FORMAT_BC3_TYPELESS, DXGI_FORMAT_BC3_UNORM_SRGB};
  // Modern base/emissive BC7 declares sRGB in the DDS file. Keep BC7
  // typed: creating a second SRGB view of a BC7 typeless texture faults
  // on the WARP driver used by offscreen verification.
  default:
    return {format, DXGI_FORMAT_UNKNOWN};
  }
}
unsigned PfFormat(unsigned pf) {
  static const unsigned formats[] = {
      0,  41, 20,         23,         24,         26,         25,        21,
      22, 0,  0x31545844, 0x32545844, 0x33545844, 0x34545844, 0x35545844};
  return pf < 15 ? formats[pf] : 0;
}
std::string ShaderPath() {
  char path[MAX_PATH];
  HMODULE module = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCSTR>(&ShaderPath), &module);
  GetModuleFileNameA(module, path, MAX_PATH);
  std::string s(path);
  return s.substr(0, s.find_last_of("\\/")) +
         "/../DATA_EXTRA/SHADERS/ffp/core.hlsl";
}
template <class T> std::string Key(const T &value) {
  return std::string(reinterpret_cast<const char *>(&value), sizeof(value));
}
D3D11_BLEND Blend(unsigned b, bool alpha = false) {
  static const D3D11_BLEND v[] = {D3D11_BLEND_ZERO,
                                  D3D11_BLEND_ZERO,
                                  D3D11_BLEND_ONE,
                                  D3D11_BLEND_SRC_COLOR,
                                  D3D11_BLEND_INV_SRC_COLOR,
                                  D3D11_BLEND_SRC_ALPHA,
                                  D3D11_BLEND_INV_SRC_ALPHA,
                                  D3D11_BLEND_DEST_ALPHA,
                                  D3D11_BLEND_INV_DEST_ALPHA,
                                  D3D11_BLEND_DEST_COLOR,
                                  D3D11_BLEND_INV_DEST_COLOR,
                                  D3D11_BLEND_SRC_ALPHA_SAT};
  auto result = b < 12 ? v[b] : D3D11_BLEND_ONE;
  if (alpha) {
    if (result == D3D11_BLEND_SRC_COLOR)
      result = D3D11_BLEND_SRC_ALPHA;
    if (result == D3D11_BLEND_INV_SRC_COLOR)
      result = D3D11_BLEND_INV_SRC_ALPHA;
    if (result == D3D11_BLEND_DEST_COLOR)
      result = D3D11_BLEND_DEST_ALPHA;
    if (result == D3D11_BLEND_INV_DEST_COLOR)
      result = D3D11_BLEND_INV_DEST_ALPHA;
  }
  return result;
}
} // namespace
void FDirectX11::Log(const char *msg, HRESULT hr) {
  if (FDUMP)
    FDUMP(FAILED(hr) ? 0x100001 : 0x100003, "RP11: %s (0x%08lx)\n", msg, hr);
}
GENRESULT FDirectX11::Deferred(const char *feature) {
  if (reported.insert(feature).second)
    Log(feature);
  return Unsupported;
}
FDirectX11::FDirectX11() {
  pipeline = {1, 1, 1, 0, 1, 1, 2, 1, 0, 0x3f800000, 0xffffffff, 1, 0, 0, 0};
  abilities = {0, 0, 1, 0, 1, 0, 16384, 16384, 1, 1, 1,
               1, 1, 1, 0, 0, 1, 0,     0,     0, 0};
  for (auto &row : gamma)
    for (unsigned i = 0; i < 256; i++)
      row[i] = static_cast<unsigned short>(i * 257);
  std::copy(Identity12, Identity12 + 12, world12);
  std::copy(Identity12, Identity12 + 12, view12);
  rp11::Affine(world, world12, true);
  rp11::Affine(view, view12, false);
  rp11::Identity(projection);
  for (auto &bone : bones)
    rp11::Identity(bone);
  for (auto &m : texMatrices)
    rp11::Identity(m);
  scratchIb.flags = 0x200;
  scratchIb.stride = 2;
  scratchIb.count = 65536;
  scratchIb.data.resize(131072);
  scratchIb.allocation.Reset(scratchIb.data.data(),scratchIb.data.capacity());
  ResetRenderStatesToDefaults();
  defaults = render;
  defaultsReady = true;
}
FDirectX11::~FDirectX11() { ShutdownPipeline(); }
void FDirectX11::PublishDetail(bool sample) {
#if defined(FL_ANALYZER_ENABLED)
  analyzer::CaptureContext capture{};
  if(!FlAnalyzerCaptureContext(&capture,sizeof(capture)))return;
  LARGE_INTEGER now,freq;QueryPerformanceCounter(&now);QueryPerformanceFrequency(&freq);
  if(detail.epoch!=capture.epoch){detail.epoch=capture.epoch;detail.baseline=metrics;}
  detail.generation=gpuGeneration;detail.frame=capture.frame;detail.qpc=now.QuadPart;
  detail.totals=metrics;detail.width=mode.Width;detail.height=mode.Height;
  if(target){D3D11_TEXTURE2D_DESC d{};target->GetDesc(&d);detail.width=d.Width;detail.height=d.Height;}
  if(sample && device && uint64_t(now.QuadPart)>=nextBudgetQpc){
    nextBudgetQpc=uint64_t(now.QuadPart)+freq.QuadPart;detail.budgetQpc=now.QuadPart;
    if(!budgetAdapter){
      ComPtr<IDXGIDevice> dxgi;ComPtr<IDXGIAdapter> actual;
      if(SUCCEEDED(device.As(&dxgi)) && SUCCEEDED(dxgi->GetAdapter(&actual))){
        DXGI_ADAPTER_DESC desc{};if(SUCCEEDED(actual->GetDesc(&desc)))
          detail.adapterLuid=(uint64_t(uint32_t(desc.AdapterLuid.HighPart))<<32)|desc.AdapterLuid.LowPart;
        actual.As(&budgetAdapter);
      }
    }
    auto read=[&](DXGI_MEMORY_SEGMENT_GROUP group,uint64_t& status,uint64_t& usage,uint64_t& budget){
      usage=budget=0;
      if(!budgetAdapter){status=2;return;}
      DXGI_QUERY_VIDEO_MEMORY_INFO info{};
      if(FAILED(budgetAdapter->QueryVideoMemoryInfo(0,group,&info))){status=3;return;}
      status=1;usage=info.CurrentUsage;budget=info.Budget;
    };
    read(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,detail.localStatus,detail.localUsage,detail.localBudget);
    read(DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,detail.nonlocalStatus,detail.nonlocalUsage,detail.nonlocalBudget);
  }
  FlAnalyzerRendererDetail(&detail,sizeof(detail));
#else
  (void)sample;
#endif
}
void FDirectX11::CancelGpuFrame() {
  if(gpuTiming)gpuTiming->ring.Cancel();
  gpuFrameAttempted=false;gpuSceneOpen=false;hudTimingOpen=false;
}
void FDirectX11::ResetGpuTiming(bool releaseCaptureTargets) {
  if (releaseCaptureTargets)
    ResetPairedCaptureTargets();
  CancelGpuFrame();
  ResetWorldTargets();
  // Destroy the ring before its backend, and release the old context before
  // device/target replacement. Each renderer generation gets a fresh driver.
  if(gpuTiming)gpuPreviousStatus=gpuTiming->ring.Status();
  gpuTiming.reset();gpuGeneration=++nextGpuGeneration;
}
void FDirectX11::BeginGpuFrame(bool scene) {
  // The memory budget is sampled for diagnostics. Defer the driver queries
  // while paired capture changes render targets and stages its readback.
  PublishDetail(pairedCapture.phase == CapturePhase::Idle);
  gpuFrameAttempted=true;gpuSceneOpen=scene;
#if defined(FL_ANALYZER_ENABLED)
  analyzer::CaptureContext capture{};
  // A capture can start after the CPU frame's opening scope. Wait for its
  // first real frame ID rather than attaching GPU work to unknown frame zero.
  if(!FlAnalyzerCaptureContext(&capture,sizeof(capture)) || capture.frame==0) {
    if(gpuTiming)gpuTiming->ring.Cancel();
    return;
  }
  if(!device || !context)return;
  if(!gpuTiming)gpuTiming.emplace(device.Get(),context.Get(),gpuPreviousStatus);
  if(gpuTiming->ring.BeginFrame(capture,gpuGeneration) && scene)
    gpuTiming->ring.BeginPass(rp11::gpu::Pass::SceneAndUi);
#endif
}
GENRESULT DACOM_API FDirectX11::InnerUnknown::QueryInterface(const char *id,
                                                             void **out) {
  return owner->QueryLocal(id, out);
}
unsigned long DACOM_API FDirectX11::InnerUnknown::AddRef() { return ++refs; }
unsigned long DACOM_API FDirectX11::InnerUnknown::Release() {
  auto n = --refs;
  if (!n)
    delete owner;
  return n;
}
GENRESULT DACOM_API FDirectX11::QueryInterface(const char *id, void **out) {
  return outer == &inner ? QueryLocal(id, out) : outer->QueryInterface(id, out);
}
unsigned long DACOM_API FDirectX11::AddRef() { return outer->AddRef(); }
unsigned long DACOM_API FDirectX11::Release() { return outer->Release(); }
GENRESULT FDirectX11::QueryLocal(const char *id, void **out) {
  if (!id || !out)
    return GR_INVALID_PARMS;
  *out = nullptr;
  IDAComponent *face = nullptr;
  if (!std::strcmp(id, RpNativeInterface)) {
    auto native = static_cast<IRenderPipelineNative *>(this);
    native->AddRef();
    *out = native;
    return GR_OK;
  }
  if (!std::strcmp(id, RpModernLookInterface)) {
    auto* api = static_cast<IRpModernLook*>(this);
    api->AddRef();
    *out = api;
    return GR_OK;
  }
  if (!std::strcmp(id, RpTransientLightInterface)) {
    auto* api = static_cast<IRpTransientLight*>(this);
    api->AddRef();
    *out = api;
    return GR_OK;
  }
  if (!std::strcmp(id, RpPlanetInterface)) {
    auto* api = static_cast<IRpPlanet*>(this);
    api->AddRef();
    *out = api;
    return GR_OK;
  }
  if (!std::strcmp(id, RpNebulaInterface) || !std::strcmp(id, RpNebulaEffectsInterface) ||
      !std::strcmp(id, RpNebulaAsteroidInterface) || !std::strcmp(id, RpNebulaPrewarmInterface)) {
    auto* api = static_cast<IRpNebula*>(this);
    api->AddRef();
    *out = api;
    return GR_OK;
  }
  if (!std::strcmp(id, RpDrawTraceInterface)) {
    auto trace = static_cast<IRpDrawTrace *>(this);
    trace->AddRef();
    *out = trace;
    return GR_OK;
  }
#define FACE(i, t)                                                             \
  if (!std::strcmp(id, Iids::i))                                               \
    face = static_cast<t *>(this);                                             \
  else
  FACE(RenderPipeline8B, IRenderPipeline)
  FACE(VertexBufferManager, IVertexBufferManager)
  FACE(RPDraw, IRPDraw)
  FACE(RPIndexBuffer, IRPIndexBuffer)
  FACE(RPVertexBuffer, IRPVertexBuffer)
  FACE(GammaControl, IGammaControl)
  FACE(RPTexture, IRPTexture) FACE(AggregateComponent, IAggregateComponent) {
    return GR_INTERFACE_UNSUPPORTED;
  }
#undef FACE
  face->AddRef();
  *out = face;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::Initialize() { return GR_OK; }
HRESULT FDirectX11::CreateDevice(bool warp) {
  PublishDetail(false);
  if (device)
    return S_OK;
  D3D_FEATURE_LEVEL level;
  D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_0};
  HRESULT hr =
      D3D11CreateDevice(warp ? nullptr : adapter.Get(),
                        warp      ? D3D_DRIVER_TYPE_WARP
                        : adapter ? D3D_DRIVER_TYPE_UNKNOWN
                                  : D3D_DRIVER_TYPE_HARDWARE,
                        nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, requested, 1,
                        D3D11_SDK_VERSION, &device, &level, &context);
  if (FAILED(hr)) {
    Log("device creation failed", hr);
    return hr;
  }
  D3D11_BUFFER_DESC d{};
  d.ByteWidth = sizeof(Rp11Constants);
  d.Usage = D3D11_USAGE_DEFAULT;
  d.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  hasUploadedConstants = false;
  hr = device->CreateBuffer(&d, nullptr, constantBuffer.Put(metrics,d.ByteWidth));
  if (FAILED(hr))
    return hr;
  hr = InitializePresentation();
  return FAILED(hr) ? hr : Warmup();
}
GENRESULT DACOM_API FDirectX11::Startup(const char *name) {
  if (name)
    section = name;
  if (auto parser = AcquireProfileParser()) {
    if (auto sec = parser->OpenSection(section.c_str(), 0)) {
      auto read = [&](const char *name, unsigned &value) {
        char text[128]{};
        parser->GetString(sec, name, text, sizeof(text));
        if (!*text)
          return;
        if (!_stricmp(text, "true"))
          value = 1;
        else if (!_stricmp(text, "false"))
          value = 0;
        else
          value = static_cast<unsigned>(std::strtoul(text, nullptr, 0));
      };
      read("ZENABLE", defaults[0x7]);
      read("FILLMODE", defaults[0x8]);
      read("SHADEMODE", defaults[0x9]);
      read("LINEPATTERN", defaults[0xA]);
      read("ZWRITEENABLE", defaults[0xE]);
      read("ALPHATESTENABLE", defaults[0xF]);
      read("LASTPIXEL", defaults[0x10]);
      read("SRCBLEND", defaults[0x13]);
      read("DESTBLEND", defaults[0x14]);
      read("CULLMODE", defaults[0x16]);
      read("ZFUNC", defaults[0x17]);
      read("ALPHAREF", defaults[0x18]);
      read("ALPHAFUNC", defaults[0x19]);
      read("DITHERENABLE", defaults[0x1A]);
      read("ALPHABLENDENABLE", defaults[0x1B]);
      read("FOGENABLE", defaults[0x1C]);
      read("SPECULARENABLE", defaults[0x1D]);
      read("ZVISIBLE", defaults[0x1E]);
      read("FOGCOLOR", defaults[0x22]);
      read("FOGTABLEMODE", defaults[0x23]);
      read("FOGSTART", defaults[0x24]);
      read("FOGEND", defaults[0x25]);
      read("FOGDENSITY", defaults[0x26]);
      read("EDGEANTIALIAS", defaults[0x28]);
      read("ZBIAS", defaults[0x2F]);
      read("RANGEFOGENABLE", defaults[0x30]);
      read("STENCILENABLE", defaults[0x34]);
      read("STENCILFAIL", defaults[0x35]);
      read("STENCILZFAIL", defaults[0x36]);
      read("STENCILPASS", defaults[0x37]);
      read("STENCILFUNC", defaults[0x38]);
      read("STENCILREF", defaults[0x39]);
      read("STENCILMASK", defaults[0x3A]);
      read("STENCILWRITEMASK", defaults[0x3B]);
      read("TEXTUREFACTOR", defaults[0x3C]);
      read("WRAP0", defaults[0x80]);
      read("WRAP1", defaults[0x81]);
      read("WRAP2", defaults[0x82]);
      read("WRAP3", defaults[0x83]);
      read("WRAP4", defaults[0x84]);
      read("WRAP5", defaults[0x85]);
      read("WRAP6", defaults[0x86]);
      read("WRAP7", defaults[0x87]);
      read("CLIPPING", defaults[0x88]);
      read("LIGHTING", defaults[0x89]);
      read("AMBIENT", defaults[0x8B]);
      read("FOGVERTEXMODE", defaults[0x8C]);
      read("COLORVERTEX", defaults[0x8D]);
      read("LOCALVIEWER", defaults[0x8E]);
      read("NORMALIZENORMALS", defaults[0x8F]);
      read("DIFFUSEMATERIALSOURCE", defaults[0x91]);
      read("SPECULARMATERIALSOURCE", defaults[0x92]);
      read("AMBIENTMATERIALSOURCE", defaults[0x93]);
      read("EMISSIVEMATERIALSOURCE", defaults[0x94]);
      read("VERTEXBLEND", defaults[0x97]);
      read("CLIPPLANEENABLE", defaults[0x98]);
      read("SOFTWAREVERTEXPROCESSING", defaults[0x99]);
      read("POINTSIZE", defaults[0x9A]);
      read("POINTSIZE_MIN", defaults[0x9B]);
      read("POINTSPRITEENABLE", defaults[0x9C]);
      read("POINTSCALEENABLE", defaults[0x9D]);
      read("POINTSCALE_A", defaults[0x9E]);
      read("POINTSCALE_B", defaults[0x9F]);
      read("POINTSCALE_C", defaults[0xA0]);
      read("MULTISAMPLEANTIALIAS", defaults[0xA1]);
      read("MULTISAMPLEMASK", defaults[0xA2]);
      read("PATCHEDGESTYLE", defaults[0xA3]);
      read("PATCHSEGMENTS", defaults[0xA4]);
      read("DEBUGMONITORTOKEN", defaults[0xA5]);
      read("POINTSIZE_MAX", defaults[0xA6]);
      read("INDEXEDVERTEXBLENDENABLE", defaults[0xA7]);
      read("COLORWRITEENABLE", defaults[0xA8]);
      read("TWEENFACTOR", defaults[0xAA]);
      read("BLENDOP", defaults[0xAB]);
      read("POSITIONORDER", defaults[0xAC]);
      read("NORMALORDER", defaults[0xAD]);
      read("TEXTURE", pipeline[0x0]);
      read("LIGHTING", pipeline[0x1]);
      read("VIEWSPACE_LIGHTS", pipeline[0x7]);
      read("STATE_CACHE", pipeline[0xB]);
      read("CLEAR_COLOR", pipeline[0x8]);
      read("CLEAR_ZDEPTH", pipeline[0x9]);
      read("CLEAR_STENCIL", pipeline[0xA]);
      read("TEXTURE_LOD", pipeline[0x2]);
      read("TEXTURE_ALLOW_8BIT", pipeline[0x3]);
      read("TEXTURE_ALLOW_32BIT", pipeline[0x4]);
      read("TEXTURE_ALLOW_DXT", pipeline[0x5]);
      read("BROKEN_MULTITEXTURE", pipeline[0x6]);
      read("BROKEN_MOD2X", pipeline[0xC]);
      read("BROKEN_FLIP", pipeline[0xD]);
      parser->CloseSection(sec);
    }
    parser->Release();
  }
  render = defaults;
  HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
  if (FAILED(hr))
    return hr;
  hr = factory->EnumAdapters1(0, &adapter);
  if (FAILED(hr))
    return hr;
  adapter->GetDesc1(&adapterDesc);
  abilities[3] = static_cast<unsigned long>(
      std::min<size_t>(adapterDesc.DedicatedVideoMemory, 0xffffffffu));
  ComPtr<IDXGIOutput> output;
  if (SUCCEEDED(adapter->EnumOutputs(0, &output))) {
    UINT count = 0;
    output->GetDisplayModeList(DXGI_FORMAT_B8G8R8A8_UNORM, 0, &count, nullptr);
    displayModes.resize(count);
    if (count)
      output->GetDisplayModeList(DXGI_FORMAT_B8G8R8A8_UNORM, 0, &count,
                                 displayModes.data());
  }
  if (displayModes.empty()) {
    DXGI_MODE_DESC d{};
    d.Width = 1024;
    d.Height = 768;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.RefreshRate = {60, 1};
    displayModes.push_back(d);
  }
  return GR_OK;
}
HRESULT FDirectX11::CreateTargets(unsigned w, unsigned h, bool offscreen) {
  if (!device || !w || !h || w > 16384 || h > 16384)
    return E_INVALIDARG;
  ResetGpuTiming();
  context->ClearState();
  targetView.Reset();
  targetResource.Reset();
  target.Reset();
  depthView.Reset();
  depth.Reset();
  presentView.Reset();
  presentTarget.Reset();
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = w;
  desc.Height = h;
  desc.MipLevels = desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  HRESULT hr = device->CreateTexture2D(&desc, nullptr, target.Put(metrics,uint64_t(w)*h*4));
  if (FAILED(hr))
    return hr;
  hr = device->CreateRenderTargetView(target.Get(), nullptr, targetView.Put(metrics));
  if (FAILED(hr))
    return hr;
  hr = device->CreateShaderResourceView(target.Get(), nullptr, targetResource.Put(metrics));
  if (FAILED(hr))
    return hr;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET;
  hr = offscreen ? device->CreateTexture2D(&desc, nullptr, presentTarget.Put(metrics,uint64_t(w)*h*4))
                 : swap->GetBuffer(0, __uuidof(ID3D11Texture2D), presentTarget.PutBorrowed().VoidAddress());
  if (FAILED(hr))
    return hr;
  hr = device->CreateRenderTargetView(presentTarget.Get(), nullptr,
                                      presentView.Put(metrics));
  if (FAILED(hr))
    return hr;
  D3D11_TEXTURE2D_DESC z{};
  z.Width = w;
  z.Height = h;
  z.MipLevels = z.ArraySize = 1;
  z.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
  z.SampleDesc.Count = 1;
  z.BindFlags = D3D11_BIND_DEPTH_STENCIL;
  hr = device->CreateTexture2D(&z, nullptr, depth.Put(metrics,uint64_t(w)*h*4));
  if (FAILED(hr))
    return hr;
  hr = device->CreateDepthStencilView(depth.Get(), nullptr, depthView.Put(metrics));
  if (FAILED(hr))
    return hr;
  viewport = {0, 0, float(w), float(h), 0, 1};
  hr = PreparePairedCaptureTargets();
  if (FAILED(hr))
    Log("paired capture staging allocation failed", hr);
  return S_OK;
}
HRESULT FDirectX11::CreateHeadless(unsigned w, unsigned h, bool software) {
  HRESULT hr = CreateDevice(software);
  if (FAILED(hr))
    return hr;
  mode.Width = w;
  mode.Height = h;
  return CreateTargets(w, h, true);
}
GENRESULT DACOM_API FDirectX11::CreateBuffers(HWND hwnd, int *requested,
                                              int *out) {
  if (!hwnd || !requested || screenLocked)
    return GR_INVALID_PARMS;
  if (!factory) {
    HRESULT hr = Startup(section.c_str());
    if (FAILED(hr))
      return hr;
  }
  HRESULT hr = CreateDevice(false);
  if (FAILED(hr))
    return hr;
  mode = *reinterpret_cast<Rp11Mode *>(requested);
  if (mode.Width <= 0 || mode.Height <= 0)
    return GR_INVALID_PARMS;
  window = hwnd;
  if (!wasBorderless && mode.Fullscreen) {
    windowedStyle = GetWindowLongPtr(hwnd, GWL_STYLE);
    windowedExStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    GetWindowRect(hwnd, &savedWindowRect);
  }
  if (wasBorderless && !mode.Fullscreen) {
    SetWindowLongPtr(hwnd, GWL_STYLE, windowedStyle);
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, windowedExStyle);
    SetWindowPos(hwnd, nullptr, savedWindowRect.left, savedWindowRect.top,
                 savedWindowRect.right - savedWindowRect.left,
                 savedWindowRect.bottom - savedWindowRect.top,
                 SWP_NOZORDER | SWP_FRAMECHANGED);
  }
  wasBorderless = mode.Fullscreen != 0;
  if (mode.Fullscreen) {
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor);
    SetWindowLongPtr(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowPos(hwnd, nullptr, monitor.rcMonitor.left, monitor.rcMonitor.top,
                 mode.Width, mode.Height, SWP_NOZORDER | SWP_FRAMECHANGED);
  }
  ResetGpuTiming();
  context->OMSetRenderTargets(0, nullptr, nullptr);
  targetView.Reset();
  depthView.Reset();
  target.Reset();
  depth.Reset();
  presentView.Reset();
  presentTarget.Reset();
  targetResource.Reset();
  if (swap)
    hr =
        swap->ResizeBuffers(0, mode.Width, mode.Height, DXGI_FORMAT_UNKNOWN, 0);
  else {
    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = mode.Width;
    d.Height = mode.Height;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 2;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    hr = factory->CreateSwapChainForHwnd(device.Get(), hwnd, &d, nullptr,
                                         nullptr, &swap);
    if (SUCCEEDED(hr))
      factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
  }
  if (FAILED(hr)) {
    Log("swap chain creation/resize failed", hr);
    return hr;
  }
  hr = CreateTargets(mode.Width, mode.Height, false);
  if (FAILED(hr))
    return hr;
  mode.Format = 32;
  mode.ZBits = 24;
  mode.StencilBits = 8;
  mode.BufferCount = 2;
  if (out)
    std::memcpy(out, &mode, sizeof(mode));
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::ShutdownPipeline() {
  ResetGpuTiming();
  if (context)
    context->ClearState();
  while (!textures.empty())
    DestroyTexture(*textures.begin());
  systemSky = {};
  localProbes.clear();
  activeProbe = 0;
  sunTargets = {};
  shadowSampler.Reset();
  shadowsReady = false;
  worldMaterials.clear();
  materialPaths.clear();
  readMaterialPaths = false;
  VbMgrReleaseAll();
  for (auto b : vbs)
    delete b;
  vbs.clear();
  for (auto b : ibs)
    delete b;
  ibs.clear();
  selectedVb = selectedIb = nullptr;
  programs.clear();
  lights.clear();
  lightSources.clear();
  lightEnabled.clear();
  lightDirty.clear();
  blends.clear();
  depths.clear();
  rasters.clear();
  samplers.clear();
  vertices = {};
  indices = {};
  constantBuffer.Reset();
  overlayCallback = nullptr;
  overlayUser = nullptr;
  presentView.Reset();
  presentTarget.Reset();
  targetResource.Reset();
  auxiliaryState.Reset();
  context1.Reset();
  ClearTransientLights();
  atmosphereLayer = nullptr;
  atmosphereLuts.clear();
  nebula = {};
  gammaVs.Reset();
  gammaPs.Reset();
  gammaResource.Reset();
  gammaTexture.Reset();
  reducePs.Reset();
  exposurePs.Reset();
  bloomPs.Reset();
  tonePs.Reset();
  postSampler.Reset();
  postConstants.Reset();
  lockedScreen.clear();
  screenLocked = false;
  depthView.Reset();
  targetView.Reset();
  target.Reset();
  depth.Reset();
  swap.Reset();
  context.Reset();
  device.Reset();
  budgetAdapter.Reset();nextBudgetQpc=0;
  adapter.Reset();
  factory.Reset();
  displayModes.clear();
  PublishDetail(false);
  return GR_OK;
}
GENRESULT DACOM_API
FDirectX11::DestroyGpuResources() { // D3D11 resources survive focus/minimize;
                                    // CreateBuffers handles resize.
  worldPass = false;
  CancelGpuFrame();
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetPipelineState(int id, int value) {
  if (id < 0 || id >= int(pipeline.size()))
    return GR_INVALID_PARMS;
  pipeline[id] = value;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetPipelineState(int id, int *out) {
  if (!out || id < 0 || id >= int(pipeline.size()))
    return GR_INVALID_PARMS;
  *out = pipeline[id];
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::QueryDeviceAbility(unsigned id,
                                                   unsigned long *out) {
  if (!out || id >= abilities.size())
    return GR_INVALID_PARMS;
  *out = abilities[id];
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetDisplayModeCount(unsigned *out) {
  if (!out)
    return GR_INVALID_PARMS;
  *out = unsigned(displayModes.size());
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetDisplayModeEnum(unsigned i, void *out) {
  if (!out || i >= displayModes.size())
    return GR_INVALID_PARMS;
  struct ModeEntry {
    unsigned index, width, height, refresh, pf;
  };
  auto &d = displayModes[i];
  *static_cast<ModeEntry *>(out) = {i, d.Width, d.Height,
                                    d.RefreshRate.Denominator
                                        ? d.RefreshRate.Numerator /
                                              d.RefreshRate.Denominator
                                        : 60,
                                    8};
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SelectMode(int *in, unsigned *out) {
  if (!in || !out)
    return GR_INVALID_PARMS;
  auto &d = *reinterpret_cast<Rp11Mode *>(in);
  for (unsigned i = 0; i < displayModes.size(); i++)
    if (int(displayModes[i].Width) == d.Width &&
        int(displayModes[i].Height) == d.Height) {
      *out = i;
      return GR_OK;
    }
  return GR_GENERIC;
}
GENRESULT DACOM_API FDirectX11::GetDeviceInfo(void *out) {
  if (!out)
    return GR_INVALID_PARMS;
  FRp11AdapterInfo info{};
  std::strcpy(info.Identifier.Driver, "RP11/DXGI");
  WideCharToMultiByte(CP_UTF8, 0, adapterDesc.Description, -1,
                      info.Identifier.Description,
                      sizeof(info.Identifier.Description), nullptr, nullptr);
  info.Identifier.VendorId = adapterDesc.VendorId;
  info.Identifier.DeviceId = adapterDesc.DeviceId;
  info.Identifier.SubSysId = adapterDesc.SubSysId;
  info.Identifier.Revision = adapterDesc.Revision;
  info.CanRenderWindowed = 1;
  info.ModeCount = unsigned(displayModes.size());
  info.Caps.MaxTextureWidth = info.Caps.MaxTextureHeight = 16384;
  info.Caps.MaxTextureBlendStages = info.Caps.MaxSimultaneousTextures = 2;
  info.Caps.MaxActiveLights = 64;
  info.Caps.MaxStreams = 1;
  info.Caps.MaxStreamStride = 2048;
  info.DisplayMode = {unsigned(mode.Width), unsigned(mode.Height), 60, 22};
  std::memcpy(out, &info, sizeof(info));
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetModeBlob(void *a, void *b) {
  if (a) {
    unsigned index = 0;
    std::memcpy(a, &index, sizeof(index));
  }
  if (b)
    std::memcpy(b, &mode, sizeof(mode));
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::ClearBuffers(unsigned long flags,
                                             const void *rect) {
  if (!context || !targetView)
    return GR_GENERIC;
  if (rect) {
    // D3D11 ClearView cannot clear our packed depth/stencil surface. Draw the
    // rectangle with unconditional writes, then restore the deferred state.
    const auto &area = *static_cast<const RECT *>(rect);
    if (area.right <= area.left || area.bottom <= area.top)
      return GR_OK;
    auto savedRender = render;
    auto savedViewport = viewport;
    auto savedStage = stages[0];
    auto savedTexture = bound[0];
    D3D11_TEXTURE2D_DESC desc{};
    target->GetDesc(&desc);
    viewport = {0, 0, float(desc.Width), float(desc.Height), 0, 1};
    render[D3DRS_ALPHATESTENABLE] = render[D3DRS_ALPHABLENDENABLE] = 0;
    render[D3DRS_FOGENABLE] = render[D3DRS_SPECULARENABLE] = 0;
    render[D3DRS_CULLMODE] = D3DCULL_NONE;
    render[D3DRS_FILLMODE] = D3DFILL_SOLID;
    render[D3DRS_COLORWRITEENABLE] = flags & 1 ? 15 : 0;
    render[D3DRS_ZENABLE] = render[D3DRS_ZWRITEENABLE] = (flags & 2) != 0;
    render[D3DRS_ZFUNC] = D3DCMP_ALWAYS;
    render[D3DRS_STENCILENABLE] = (flags & 4) != 0;
    render[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    render[D3DRS_STENCILPASS] = 3; // REPLACE in both legacy and D3D11 enums.
    render[D3DRS_STENCILREF] = pipeline[10];
    render[D3DRS_STENCILMASK] = render[D3DRS_STENCILWRITEMASK] = 255;
    bound[0] = nullptr;
    stages[0][D3DTSS_COLOROP] = stages[0][D3DTSS_ALPHAOP] = D3DTOP_DISABLE;
    float z;
    std::memcpy(&z, &pipeline[9], sizeof(z));
    struct ClearVertex {
      float x, y, z, rhw;
      unsigned color;
    };
    const float l = float(area.left) - .5f, r = float(area.right) - .5f;
    const float t = float(area.top) - .5f, b = float(area.bottom) - .5f;
    ClearVertex quad[] = {{l, t, z, 1, pipeline[8]},
                          {r, t, z, 1, pipeline[8]},
                          {r, b, z, 1, pipeline[8]},
                          {l, b, z, 1, pipeline[8]}};
    auto hr = Draw(D3DPT_TRIANGLEFAN, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, quad, 4,
                   nullptr, 0);
    render = savedRender;
    viewport = savedViewport;
    stages[0] = savedStage;
    bound[0] = savedTexture;
    return hr;
  }
  if ((flags & 1) && DrawTarget()) {
    unsigned c = pipeline[8];
    float rgba[] = {float((c >> 16) & 255) / 255, float((c >> 8) & 255) / 255,
                    float(c & 255) / 255, float(c >> 24) / 255};
    context->ClearRenderTargetView(DrawTarget(), rgba);
  }
  if ((flags & 6) && !shadowDepthTarget && DrawDepth()) {
    float z;
    std::memcpy(&z, &pipeline[9], 4);
    context->ClearDepthStencilView(DrawDepth(),
                                   ((flags & 2) ? D3D11_CLEAR_DEPTH : 0) |
                                       ((flags & 4) ? D3D11_CLEAR_STENCIL : 0),
                                   z, static_cast<UINT8>(pipeline[10]));
  }
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SwapBuffers() {
  if (!swap) {
    CancelGpuFrame();
    return GR_GENERIC;
  }
  if (IsIconic(window)) {
    CancelGpuFrame();
    return GR_OK;
  }
  HRESULT hr = ComposeFrame(true);
  if (FAILED(hr))
    return hr;
  analyzer::Count(analyzer::Id::PlaytestDraws, metrics.draws - reportedPlaytestDraws);
  reportedPlaytestDraws = metrics.draws;
  analyzer::Count(analyzer::Id::PlaytestSkyBytes, systemSky.color.EstimatedBytes());
  analyzer::Count(analyzer::Id::PlaytestSunShadowBytes, sunTargets.texture.EstimatedBytes());
  uint64_t probeBytes = 0;
  for (const auto &entry : localProbes)
    probeBytes += entry.second.texture.color.EstimatedBytes();
  analyzer::Count(analyzer::Id::PlaytestProbeBytes, probeBytes);
  analyzer::Count(analyzer::Id::PlaytestNebulaBytes, nebula.noise.EstimatedBytes() +
      nebula.volume.texture.EstimatedBytes() + nebula.resolvedDepth.texture.EstimatedBytes() +
      nebula.composited.texture.EstimatedBytes());
  uint64_t atmosphereBytes = 0;
  for (const auto& lut : atmosphereLuts)
    atmosphereBytes += lut.second.texture.EstimatedBytes();
  analyzer::Count(analyzer::Id::PlaytestAtmosphereBytes, atmosphereBytes);
  unsigned combat = 0, transit = 0;
  for (const auto& entry : transientLights)
    if (entry.left > 0)
      (entry.light.source == RpTransientLightSource::Combat ? combat : transit)++;
  analyzer::Count(analyzer::Id::PlaytestCombatLights, combat);
  analyzer::Count(analyzer::Id::PlaytestTransitLights, transit);
  const unsigned interval = mode.Interval == int(0x80000000u) ? 0u
                            : mode.Interval == 2              ? 2u
                            : mode.Interval == 4              ? 3u
                            : mode.Interval == 8              ? 4u
                                                              : 1u;
  hr = swap->Present(interval, 0);
  if (FAILED(hr)) {
    CancelPairedCapture(hr);
    ResetGpuTiming(false); // Present failure does not change the capture target size.
  }
  // A covered window still owns valid buffers. The client retries failures.
  return hr == DXGI_STATUS_OCCLUDED ? GR_OK : hr;
}
GENRESULT DACOM_API FDirectX11::SetViewportRect(int x, int y, int w, int h) {
  if (w <= 0 || h <= 0)
    return GR_INVALID_PARMS;
  viewport.TopLeftX = float(x);
  viewport.TopLeftY = float(y);
  viewport.Width = float(w);
  viewport.Height = float(h);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetViewportRect(int *x, int *y, int *w,
                                                int *h) {
  if (!x || !y || !w || !h)
    return GR_INVALID_PARMS;
  *x = int(viewport.TopLeftX);
  *y = int(viewport.TopLeftY);
  *w = int(viewport.Width);
  *h = int(viewport.Height);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetDepthRange(float a, float b) {
  viewport.MinDepth = a;
  viewport.MaxDepth = b;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetDepthRange(float *a, float *b) {
  if (!a || !b)
    return GR_INVALID_PARMS;
  *a = viewport.MinDepth;
  *b = viewport.MaxDepth;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetWindow(HWND h, int x, int y, int w, int ht) {
  window = h;
  windowRect = {x, y, x + w, y + ht};
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetWindow(HWND *h, int *x, int *y, int *w,
                                          int *ht) {
  if (!h || !x || !y || !w || !ht)
    return GR_INVALID_PARMS;
  *h = window;
  *x = windowRect.left;
  *y = windowRect.top;
  *w = windowRect.right - windowRect.left;
  *ht = windowRect.bottom - windowRect.top;
  return GR_OK;
}

GENRESULT DACOM_API FDirectX11::SetWorld(const float *m) {
  if (!m)
    return GR_INVALID_PARMS;
  std::memcpy(world12, m, sizeof(world12));
  rp11::Affine(world, m, false);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetWorld(float *m) {
  if (!m)
    return GR_INVALID_PARMS;
  std::memcpy(m, world12, sizeof(world12));
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetView(const float *m) {
  if (!m)
    return GR_INVALID_PARMS;
  std::memcpy(view12, m, sizeof(view12));
  rp11::Affine(view, m, true);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetView(float *m) {
  if (!m)
    return GR_INVALID_PARMS;
  std::memcpy(m, view12, sizeof(view12));
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetModelview(const float *m) {
  if (!m)
    return GR_INVALID_PARMS;
  std::memcpy(world12, m, sizeof(world12));
  std::memcpy(view12, Identity12, sizeof(view12));
  rp11::Affine(world, m, pipeline[7] != 0);
  rp11::Affine(view, Identity12, pipeline[7] == 0);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetModelview(float *m) {
  if (!m)
    return GR_INVALID_PARMS;
  float a[16], b[16], c[16]{};
  rp11::Affine(a, world12, false);
  rp11::Affine(b, view12, false);
  // Affine transposes DA's column-vector matrices. Transpose(W)*Transpose(V)
  // transposed back below is V*W, matching x86math::MulTransform(View, World).
  for (unsigned i = 0; i < 4; i++)
    for (unsigned j = 0; j < 4; j++)
      for (unsigned k = 0; k < 4; k++)
        c[i * 4 + j] += a[i * 4 + k] * b[k * 4 + j];
  for (unsigned row = 0; row < 3; row++)
    for (unsigned col = 0; col < 3; col++)
      m[row * 3 + col] = c[col * 4 + row];
  std::copy(c + 12, c + 15, m + 9);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetProjection(const float *m) {
  if (!m)
    return GR_INVALID_PARMS;
  rp11::Transpose(projection, m);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetProjection(float *m) {
  if (!m)
    return GR_INVALID_PARMS;
  rp11::Transpose(m, projection);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetOrtho(float l, float r, float b, float t,
                                         float n, float f) {
  if (l == r || b == t || n == f)
    return GR_INVALID_PARMS;
  rp11::Identity(projection);
  projection[0] = 2 / (r - l);
  projection[5] = 2 / (t - b);
  projection[10] = 2 / (f - n);
  projection[12] = -(r + l) / (r - l);
  projection[13] = -(t + b) / (t - b);
  projection[14] = -n / (f - n);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetPerspective(float fov, float aspect, float n,
                                               float f) {
  if (aspect <= 0 || n <= 0 || f <= n || fov <= 0 || fov >= 180)
    return GR_INVALID_PARMS;
  std::fill(projection, projection + 16, 0.f);
  float y = 1 / std::tan(fov * 3.14159265358979323846f / 180);
  projection[0] = y / aspect;
  projection[5] = y;
  projection[10] = f / (f - n);
  projection[11] = 1;
  projection[14] = -n * f / (f - n);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetLookat(float ex, float ey, float ez,
                                          float ax, float ay, float az,
                                          float ux, float uy, float uz) {
  float z[] = {ax - ex, ay - ey, az - ez};
  auto normalize = [](float *v) {
    float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (n < 1e-12f)
      return false;
    for (unsigned i = 0; i < 3; i++)
      v[i] /= n;
    return true;
  };
  if (!normalize(z))
    return GR_INVALID_PARMS;
  float x[] = {uy * z[2] - uz * z[1], uz * z[0] - ux * z[2],
               ux * z[1] - uy * z[0]};
  if (!normalize(x))
    return GR_INVALID_PARMS;
  float y[] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2],
               z[0] * x[1] - z[1] * x[0]};
  float m[] = {x[0],
               x[1],
               x[2],
               y[0],
               y[1],
               y[2],
               z[0],
               z[1],
               z[2],
               -(x[0] * ex + x[1] * ey + x[2] * ez),
               -(y[0] * ex + y[1] * ey + y[2] * ez),
               -(z[0] * ex + z[1] * ey + z[2] * ez)};
  return SetView(m);
}
GENRESULT DACOM_API FDirectX11::SetWorldN(int index, const float *m) {
  if (!m || index < 0 || index >= 256)
    return GR_INVALID_PARMS;
  rp11::Affine(bones[index], m, false);
  return index == 0 ? SetWorld(m) : GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetLight(void *h, const FRpLight *l) {
  if (!h || !l)
    return GR_INVALID_PARMS;
  lights[h] = *l;

  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetLight(void *h, FRpLight *l) {
  auto i = lights.find(h);
  if (!l || i == lights.end())
    return GR_INVALID_PARMS;
  *l = i->second;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::DestroyLight(void *h) {
  lights.erase(h);
  lightEnabled.erase(h);
  lightSources.erase(h);
  lightDirty.erase(h);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::AddLight(void *h) {
  if (!h)
    return GR_INVALID_PARMS;
  auto hr = SetLight(h, static_cast<const FRpLight *>(h));
  if (hr >= 0) {
    lightSources[h] = static_cast<const FRpLight *>(h);
    lightDirty.insert(h);
  }
  return hr;
}
GENRESULT DACOM_API FDirectX11::RemoveLight(void *h) { return DestroyLight(h); }
GENRESULT DACOM_API FDirectX11::UpdateLight(void *h) {
  if (!lights.count(h) || !lightSources[h])
    return GR_INVALID_PARMS;
  lightDirty.insert(h);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetLightEnable(void *h, int enabled) {
  if (!lights.count(h))
    return GR_INVALID_PARMS;
  // Registered scene lights can exceed the per-draw shader light budget.
  if (enabled && !lightEnabled[h] &&
      std::count_if(lightEnabled.begin(), lightEnabled.end(),
                    [](const auto &entry) { return entry.second; }) >= 64) {
    Log("cannot enable more than 64 simultaneous lights", E_INVALIDARG);
    return GR_INVALID_PARMS;
  }
  lightEnabled[h] = enabled != 0;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetLightEnable(void *h, int *out) {
  if (!out || !lights.count(h))
    return GR_INVALID_PARMS;
  *out = lightEnabled[h];
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetMaterial(const FRpMaterial *m) {
  if (!m)
    return GR_INVALID_PARMS;
  material = *m;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetMaterial(FRpMaterial *m) {
  if (!m)
    return GR_INVALID_PARMS;
  *m = material;
  return GR_OK;
}
Rp11Texture *FDirectX11::Texture(void *h) const {
  auto t = static_cast<Rp11Texture *>(h);
  return textures.count(t) ? t : nullptr;
}
HRESULT FDirectX11::NewTexture(unsigned w, unsigned h, unsigned pf,
                               unsigned mips, unsigned faces,
                               Rp11Texture *&out) {
  out = nullptr;
  if (!device || !w || !h || w > 16384 || h > 16384 ||
      (!rp11::PixelBytes(pf) && !rp11::BlockBytes(pf)) ||
      (faces != 1 && faces != 6))
    return E_INVALIDARG;
  unsigned maxMips = 1;
  for (unsigned n = std::max(w, h); n > 1; n >>= 1)
    ++maxMips;
  if (!mips)
    mips = maxMips;
  if (mips > maxMips)
    return E_INVALIDARG;
  auto t = std::make_unique<Rp11Texture>();
  t->width = w;
  t->height = h;
  t->mips = mips;
  t->faces = faces;
  t->pf = pf == 1 ? 7 : pf;
  D3D11_TEXTURE2D_DESC d{};
  d.Width = w;
  d.Height = h;
  d.MipLevels = mips;
  d.ArraySize = faces;
  const DXGI_FORMAT viewFormat = GpuFormat(t->pf);
  const auto colorFormat = ColorFormat(viewFormat);
  d.Format = colorFormat.storage;
  d.SampleDesc.Count = 1;
  d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  d.MiscFlags = faces == 6 ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
  // Deterministic initial contents, without retaining CPU copies for unlocked
  // textures.
  std::vector<std::vector<uint8_t>> zeros(size_t(mips) * faces);
  std::vector<D3D11_SUBRESOURCE_DATA> initial(zeros.size());
  for (unsigned face = 0; face < faces; face++)
    for (unsigned m = 0; m < mips; m++) {
      unsigned sub = face * mips + m, w0 = std::max(1u, w >> m),
               h0 = std::max(1u, h >> m),
               pitch = rp11::RowPitch(t->pf >= 10 ? t->pf : 7, w0);
      zeros[sub].resize(size_t(pitch) * rp11::Rows(t->pf, h0));
      initial[sub].pSysMem = zeros[sub].data();
      initial[sub].SysMemPitch = pitch;
    }
  HRESULT hr = device->CreateTexture2D(&d, initial.data(), t->gpu.Put(metrics,rp11::TextureEstimate(d)));
  if (FAILED(hr))
    return hr;
  metrics.uploadBytes+=rp11::TextureEstimate(d);
  D3D11_SHADER_RESOURCE_VIEW_DESC view{};
  view.Format = viewFormat;
  if (faces == 6) {
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
    view.TextureCube.MipLevels = mips;
  } else {
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = mips;
  }
  hr = device->CreateShaderResourceView(t->gpu.Get(), &view, t->view.Put(metrics));
  if (FAILED(hr))
    return hr;
  if (colorFormat.srgb != DXGI_FORMAT_UNKNOWN) {
    view.Format = colorFormat.srgb;
    hr = device->CreateShaderResourceView(t->gpu.Get(), &view, t->colorView.Put(metrics));
    if (FAILED(hr))
      return hr;
  }
  out = t.release();
  textures.insert(out);
  return S_OK;
}
GENRESULT DACOM_API FDirectX11::CreateTexture(int w, int h, unsigned *pf,
                                              unsigned levels,
                                              unsigned /*flags*/, void **out) {
  if (!pf || !out || w <= 0 || h <= 0)
    return GR_INVALID_PARMS;
  *out = nullptr;
  // DAOP/DAOT and DAA1/DAA4/DAA8 are format classes from TextureLibrary.
  // BGRA8 preserves their color/alpha precision on the native D3D11 backend.
  unsigned format = (*pf == 15 || *pf == 16 || (*pf >= 19 && *pf <= 21))
                        ? 7 : (*pf ? *pf : 7);
  Rp11Texture *t;
  HRESULT hr = NewTexture(w, h, format, levels, 1, t);
  if (SUCCEEDED(hr)) {
    *pf = t->pf;
    *out = t;
  }
  return hr;
}
GENRESULT DACOM_API FDirectX11::DestroyTexture(void *h) {
  auto t = Texture(h);
  if (!t)
    return GR_INVALID_PARMS;
  for (auto &b : bound)
    if (b == t)
      b = nullptr;
  textures.erase(t);
  delete t;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::IsTexture(void *h) {
  return Texture(h) ? GR_OK : GR_GENERIC;
}
size_t FDirectX11::CpuTextureBytes() const {
  size_t size = 0;
  for (auto t : textures)
    for (auto &s : t->shadows)
      size += s.second.size();
  return size;
}
HRESULT FDirectX11::Shadow(Rp11Texture &t, unsigned sub) {
  if (t.shadows.count(sub))
    return S_OK;
  D3D11_TEXTURE2D_DESC d{};
  t.gpu->GetDesc(&d);
  d.Usage = D3D11_USAGE_STAGING;
  d.BindFlags = 0;
  d.MiscFlags = 0;
  d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  rp11::OwnedResource<ID3D11Texture2D> staging;
  HRESULT hr = device->CreateTexture2D(&d, nullptr, staging.Put(metrics,rp11::TextureEstimate(d)));
  if (FAILED(hr))
    return hr;
  context->CopyResource(staging.Get(), t.gpu.Get());
  D3D11_MAPPED_SUBRESOURCE map{};
  hr = context->Map(staging.Get(), sub, D3D11_MAP_READ, 0, &map);
  if (FAILED(hr))
    return hr;
  unsigned mip = sub % t.mips, w = std::max(1u, t.width >> mip),
           h = std::max(1u, t.height >> mip);
  std::vector<uint8_t> pixels;
  bool ok = true;
  if (t.pf >= 10) {
    unsigned pitch = rp11::RowPitch(t.pf, w), rows = rp11::Rows(t.pf, h);
    pixels.resize(size_t(pitch) * rows);
    for (unsigned y = 0; y < rows; y++)
      std::memcpy(pixels.data() + size_t(y) * pitch,
                  static_cast<const uint8_t *>(map.pData) +
                      size_t(y) * map.RowPitch,
                  pitch);
  } else
    ok = rp11::FromBgra(t.pf, w, h, static_cast<const uint8_t *>(map.pData),
                        map.RowPitch, pixels);
  context->Unmap(staging.Get(), sub);
  if (!ok)
    return E_FAIL;
  t.shadows.emplace(sub, std::move(pixels));
  return S_OK;
}
GENRESULT DACOM_API FDirectX11::LockTexture(void *h, int level, void *out) {
  auto t = Texture(h);
  if (!t || !out || level < 0 ||
      unsigned(level) >= (t->faces == 6 ? 6 : t->mips))
    return GR_INVALID_PARMS;
  unsigned sub = t->faces == 6 ? level * t->mips : level;
  if (t->locks.count(sub))
    return GR_GENERIC;
  HRESULT hr = Shadow(*t, sub);
  if (FAILED(hr))
    return hr;
  unsigned mip = sub % t->mips, w = std::max(1u, t->width >> mip),
           ht = std::max(1u, t->height >> mip);
  *static_cast<FRpTextureLock *>(out) = {w, ht, rp11::RowPitch(t->pf, w),
                                         t->shadows[sub].data(), t->pf};
  t->locks.insert(sub);
  return GR_OK;
}
HRESULT FDirectX11::Upload(Rp11Texture &t, unsigned sub, const void *data,
                           unsigned pitch, unsigned sourcePf,
                           const uint8_t *palette) {
  if (!data || sub >= t.faces * t.mips)
    return E_INVALIDARG;
  unsigned mip = sub % t.mips, w = std::max(1u, t.width >> mip),
           h = std::max(1u, t.height >> mip);
  std::vector<uint8_t> bgra;
  const void *upload = data;
  unsigned gpuPitch = pitch;
  if (t.pf >= 10) {
    if (sourcePf != t.pf || pitch < rp11::RowPitch(t.pf, w))
      return E_INVALIDARG;
  } else {
    if (!rp11::ToBgra(sourcePf, w, h, pitch, data, palette, bgra))
      return E_INVALIDARG;
    upload = bgra.data();
    gpuPitch = w * 4;
  }
  context->UpdateSubresource(t.gpu.Get(), sub, nullptr, upload, gpuPitch, 0);
  metrics.uploadBytes+=uint64_t(rp11::RowPitch(t.pf>=10?t.pf:7,w))*rp11::Rows(t.pf,h);
  auto shadow = t.shadows.find(sub);
  if (shadow != t.shadows.end()) {
    if (t.pf >= 10) {
      unsigned p = rp11::RowPitch(t.pf, w);
      std::vector<uint8_t> copy(size_t(p) * rp11::Rows(t.pf, h));
      for (unsigned y = 0; y < rp11::Rows(t.pf, h); y++)
        std::memcpy(copy.data() + size_t(y) * p,
                    static_cast<const uint8_t *>(data) + size_t(y) * pitch, p);
      shadow->second = std::move(copy);
    } else if (!rp11::FromBgra(t.pf, w, h, bgra.data(), w * 4, shadow->second))
      return E_FAIL;
  }
  return S_OK;
}
GENRESULT DACOM_API FDirectX11::UnlockTexture(void *h, int level) {
  auto t = Texture(h);
  if (!t || level < 0)
    return GR_INVALID_PARMS;
  unsigned sub = t->faces == 6 ? level * t->mips : level;
  if (!t->locks.erase(sub))
    return GR_INVALID_PARMS;
  unsigned w = std::max(1u, t->width >> (sub % t->mips));
  return Upload(*t, sub, t->shadows[sub].data(), rp11::RowPitch(t->pf, w),
                t->pf);
}
GENRESULT DACOM_API FDirectX11::GetTextureFormat(void *h, int *pf) {
  auto t = Texture(h);
  if (!t || !pf)
    return GR_INVALID_PARMS;
  *pf = t->pf;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetTextureDim(void *h, unsigned *w,
                                              unsigned *ht, int *levels) {
  auto t = Texture(h);
  if (!t || !w || !ht || !levels)
    return GR_INVALID_PARMS;
  *w = t->width;
  *ht = t->height;
  *levels = t->faces == 6 ? 6 : t->mips;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetTextureLevelData(
    void *h, int level, int w, int ht, unsigned pitch, unsigned *pf,
    const void *pixels, void * /*unused*/, void *palette) {
  auto t = Texture(h);
  if (!t || !pf || level < 0 ||
      unsigned(level) >= (t->faces == 6 ? 6 : t->mips))
    return GR_INVALID_PARMS;
  unsigned sub = t->faces == 6 ? level * t->mips : level, mip = sub % t->mips;
  if (w <= 0 || ht <= 0 || t->locks.count(sub))
    return GR_INVALID_PARMS;
  unsigned dw = std::max(1u, t->width >> mip),
           dh = std::max(1u, t->height >> mip);
  if (unsigned(w) == dw && unsigned(ht) == dh)
    return Upload(*t, sub, pixels, pitch, *pf, static_cast<uint8_t *>(palette));
  if (t->pf >= 10)
    return Deferred("compressed destination scaling is unsupported");
  std::vector<uint8_t> source, scaled;
  if (!rp11::ToBgra(*pf, w, ht, pitch, pixels, static_cast<uint8_t *>(palette),
                    source))
    return GR_INVALID_PARMS;
  scaled.resize(size_t(dw) * dh * 4);
  // Resampling is needed when the caller selects a smaller texture than its TGA
  // source.
  for (unsigned y = 0; y < dh; y++)
    for (unsigned x = 0; x < dw; x++) {
      float sx = std::clamp((x + .5f) * w / dw - .5f, 0.f, float(w - 1)),
            sy = std::clamp((y + .5f) * ht / dh - .5f, 0.f, float(ht - 1));
      unsigned x0 = unsigned(sx), y0 = unsigned(sy),
               x1 = std::min(x0 + 1, unsigned(w - 1)),
               y1 = std::min(y0 + 1, unsigned(ht - 1));
      float fx = sx - x0, fy = sy - y0;
      for (unsigned c = 0; c < 4; c++) {
        auto sample = [&](unsigned ix, unsigned iy) {
          return source[(size_t(iy) * w + ix) * 4 + c];
        };
        float a = sample(x0, y0) * (1 - fx) + sample(x1, y0) * fx,
              b = sample(x0, y1) * (1 - fx) + sample(x1, y1) * fx;
        scaled[(size_t(y) * dw + x) * 4 + c] =
            uint8_t(a * (1 - fy) + b * fy + .5f);
      }
    }
  return Upload(*t, sub, scaled.data(), dw * 4, 7);
}
GENRESULT DACOM_API FDirectX11::BlitTexture(void *dst, int dl, void *src,
                                            int sl) {
  auto d = Texture(dst), s = Texture(src);
  if (!d || !s || dl < 0 || sl < 0 ||
      unsigned(dl) >= (d->faces == 6 ? 6 : d->mips) ||
      unsigned(sl) >= (s->faces == 6 ? 6 : s->mips))
    return GR_INVALID_PARMS;
  unsigned ds = d->faces == 6 ? dl * d->mips : dl,
           ss = s->faces == 6 ? sl * s->mips : sl;
  if (GpuFormat(d->pf) != GpuFormat(s->pf) ||
      std::max(1u, d->width >> (ds % d->mips)) !=
          std::max(1u, s->width >> (ss % s->mips)) ||
      std::max(1u, d->height >> (ds % d->mips)) !=
          std::max(1u, s->height >> (ss % s->mips)))
    return GR_INVALID_PARMS;
  if (d->locks.count(ds) || s->locks.count(ss))
    return GR_GENERIC;
  context->CopySubresourceRegion(d->gpu.Get(), ds, 0, 0, 0, s->gpu.Get(), ss,
                                 nullptr);
  bool retained = d->shadows.erase(ds) != 0;
  return retained ? Shadow(*d, ds) : GR_OK;
}
HRESULT FDirectX11::LoadImage(const rp11::Image &image, void **out) {
  if (!out)
    return E_INVALIDARG;
  *out = nullptr;
  Rp11Texture *t;
  HRESULT hr = NewTexture(image.width, image.height, image.pf, image.mips,
                          image.faces, t);
  if (FAILED(hr))
    return hr;
  for (unsigned i = 0; i < image.levels.size(); i++) {
    auto &l = image.levels[i];
    hr = Upload(*t, i, l.bytes.data(), l.pitch, image.pf);
    if (FAILED(hr)) {
      DestroyTexture(t);
      return hr;
    }
  }
  *out = t;
  return S_OK;
}
GENRESULT DACOM_API FDirectX11::GetImageInfo(FRpImageInfo *info, unsigned size,
                                             const void *data) {
  if (!info)
    return GR_INVALID_PARMS;
  rp11::Image image;
  std::string error;
  if (!rp11::DecodeImage(data, size, image, error)) {
    Log(error.c_str());
    return GR_GENERIC;
  }
  *info = {image.width,
           image.height,
           1,
           image.mips,
           static_cast<D3DFORMAT>(PfFormat(image.sourcePf)),
           image.faces == 6 ? D3DRTYPE_CUBETEXTURE : D3DRTYPE_TEXTURE,
           image.fileFormat};
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::LoadSurfaceData(void *h, int level,
                                                unsigned size,
                                                const void *data) {
  auto t = Texture(h);
  if (!t || level < 0 || unsigned(level) >= (t->faces == 6 ? 6 : t->mips))
    return GR_INVALID_PARMS;
  rp11::Image image;
  std::string error;
  if (!rp11::DecodeImage(data, size, image, error)) {
    Log(error.c_str());
    return GR_GENERIC;
  }
  unsigned sub = t->faces == 6 ? level * t->mips : level;
  return SetTextureLevelData(h, level, image.width, image.height,
                             image.levels[0].pitch, &image.pf,
                             image.levels[0].bytes.data(), nullptr, nullptr);
}
GENRESULT FDirectX11::LoadFile(IFileSystem *fs, const char *name, void **out,
                               bool cube) {
  if (!fs || !name || !out)
    return GR_INVALID_PARMS;
  *out = nullptr;
  FFileSystemDesc desc{};
  playtest::SlowScope timing("texture_load", name);
  desc.Size = offsetof(FFileSystemDesc, MemBuffer);
  desc.ComponentName = "FileSystem";
  desc.Path = name;
  desc.Access = GENERIC_READ;
  desc.ShareMode = FILE_SHARE_READ;
  desc.Creation = OPEN_EXISTING;
  desc.Flags = FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN;
  desc.Field30 = ~0ul;
  FFileHandle file = fs->OpenByDesc(&desc);
  // A missing node means "not this format" (-8), as RP8's OpenTextureFileMap reports. The
  // texture library then tries its next loader; animated (legacy) texture records have no
  // CUBE node and are only reached this way.
  if (file == -1)
    return static_cast<GENRESULT>(-8);
  unsigned long high = 0, size = fs->GetSize(file, &high), read = 0;
  std::vector<uint8_t> bytes;
  if (!high && size <= 512 * 1024 * 1024)
    bytes.resize(size);
  bool ok = !bytes.empty() && fs->Read(file, bytes.data(), size, &read, 0) &&
            read == size;
  fs->CloseFile(file);
  if (!ok)
    return GR_GENERIC;
  rp11::Image image;
  std::string error;
  if (!rp11::DecodeImage(bytes.data(), bytes.size(), image, error)) {
    Log(error.c_str());
    return GR_GENERIC;
  }
  if (cube != (image.faces == 6))
    return GR_INVALID_PARMS;
  return LoadImage(image, out);
}
GENRESULT DACOM_API FDirectX11::LoadTexture(IFileSystem *fs, const char *name,
                                            void **out) {
  return LoadFile(fs, name, out, false);
}
GENRESULT DACOM_API FDirectX11::LoadCubemap(IFileSystem *fs, const char *name,
                                            void **out) {
  return LoadFile(fs, name, out, true);
}

GENRESULT DACOM_API FDirectX11::BeginScene() {
  if(context)BeginGpuFrame(true);
  return context ? GR_OK : GR_GENERIC;
}
GENRESULT DACOM_API FDirectX11::EndScene() {
  EndWorldPass();
  if (gpuTiming && hudTimingOpen)
    gpuTiming->ring.EndWorldPass(rp11::gpu::WorldPass::Hud);
  hudTimingOpen = false;
  if(gpuTiming && gpuSceneOpen)gpuTiming->ring.EndPass(rp11::gpu::Pass::SceneAndUi);
  gpuSceneOpen=false;
  return context ? GR_OK : GR_GENERIC;
}
GENRESULT DACOM_API FDirectX11::ResetRenderStatesToDefaults() {
  if (defaultsReady) {
    render = defaults;
    return GR_OK;
  }
  render.fill(0);
  render[0x7] = 0x1;
  render[0x8] = 0x3;
  render[0x9] = 0x2;
  render[0xA] = 0x0;
  render[0xE] = 0x1;
  render[0xF] = 0x0;
  render[0x10] = 0x1;
  render[0x13] = 0x2;
  render[0x14] = 0x1;
  render[0x16] = 0x1;
  render[0x17] = 0x2;
  render[0x18] = 0x0;
  render[0x19] = 0x8;
  render[0x1A] = 0x0;
  render[0x1B] = 0x0;
  render[0x1C] = 0x0;
  render[0x1D] = 0x0;
  render[0x1E] = 0x1;
  render[0x22] = 0x0;
  render[0x23] = 0x1;
  render[0x24] = 0x0;
  render[0x25] = 0x0;
  render[0x26] = 0x0;
  render[0x28] = 0x0;
  render[0x2F] = 0x0;
  render[0x30] = 0x0;
  render[0x34] = 0x0;
  render[0x35] = 0x1;
  render[0x36] = 0x1;
  render[0x37] = 0x1;
  render[0x38] = 0x8;
  render[0x39] = 0xFFFFFFFF;
  render[0x3A] = 0xFFFFFFFF;
  render[0x3B] = 0xFFFFFFFF;
  render[0x3C] = 0x0;
  render[0x80] = 0x0;
  render[0x81] = 0x0;
  render[0x82] = 0x0;
  render[0x83] = 0x0;
  render[0x84] = 0x0;
  render[0x85] = 0x0;
  render[0x86] = 0x0;
  render[0x87] = 0x0;
  render[0x88] = 0x1;
  render[0x89] = 0x0;
  render[0x8B] = 0x0;
  render[0x8C] = 0x0;
  render[0x8D] = 0x0;
  render[0x8E] = 0x0;
  render[0x8F] = 0x0;
  render[0x91] = 0x1;
  render[0x92] = 0x2;
  render[0x93] = 0x2;
  render[0x94] = 0x0;
  render[0x97] = 0x0;
  render[0x98] = 0x0;
  render[0x99] = 0x0;
  render[0x9A] = 0x3F800000;
  render[0x9B] = 0x3F800000;
  render[0x9C] = 0x0;
  render[0x9D] = 0x0;
  render[0x9E] = 0x3F800000;
  render[0x9F] = 0x0;
  render[0xA0] = 0x0;
  render[0xA1] = 0x1;
  render[0xA2] = 0xFFFFFFFF;
  render[0xA3] = 0x0;
  render[0xA4] = 0x0;
  render[0xA5] = 0x0;
  render[0xA6] = 0x3F800000;
  render[0xA7] = 0x0;
  render[0xA8] = 0xF;
  render[0xAA] = 0x0;
  render[0xAB] = 0x1;
  render[0xAC] = 0x1;
  render[0xAD] = 0x1;
  for (auto &stage : stages) {
    stage.fill(0);
    stage[D3DTSS_COLOROP] = D3DTOP_DISABLE;
    stage[D3DTSS_ALPHAOP] = D3DTOP_DISABLE;
    stage[D3DTSS_COLORARG1] = stage[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
    stage[D3DTSS_COLORARG2] = stage[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
    stage[D3DTSS_ADDRESSU] = stage[D3DTSS_ADDRESSV] = stage[D3DTSS_ADDRESSW] =
        D3DTADDRESS_WRAP;
    stage[D3DTSS_MINFILTER] = stage[D3DTSS_MAGFILTER] = D3DTEXF_LINEAR;
    stage[D3DTSS_MIPFILTER] = D3DTEXF_POINT;
    stage[D3DTSS_MAXANISOTROPY] = 1;
  }
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetRenderState(D3DRENDERSTATETYPE s,
                                               int value) {
  if (unsigned(s) >= render.size())
    return GR_INVALID_PARMS;
  render[s] = value;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetRenderState(D3DRENDERSTATETYPE s, int *out) {
  if (!out || unsigned(s) >= render.size())
    return GR_INVALID_PARMS;
  *out = render[s];
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetTextureStageState(int stage, int type,
                                                     int value) {
  if (stage < 0 || stage >= 8 || type < 0 || type >= 29)
    return GR_INVALID_PARMS;
  stages[stage][type] = value;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetTextureStageState(int stage, int type,
                                                     int *out) {
  if (!out || stage < 0 || stage >= 8 || type < 0 || type >= 29)
    return GR_INVALID_PARMS;
  *out = stages[stage][type];
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetTextureStageTransform(int stage,
                                                         const float *m) {
  if (!m || stage < 0 || stage >= 8)
    return GR_INVALID_PARMS;
  std::memcpy(texMatrices[stage], m, 16 * sizeof(float));
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetTextureStageTransform(int stage, float *m) {
  if (!m || stage < 0 || stage >= 8)
    return GR_INVALID_PARMS;
  std::memcpy(m, texMatrices[stage], 16 * sizeof(float));
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetTextureStageTexture(int stage, void *h) {
  if (stage < 0 || stage >= 8 || (h && !Texture(h)))
    return GR_INVALID_PARMS;
  bound[stage] = Texture(h);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetTextureStageTexture(int stage, void **h) {
  if (!h || stage < 0 || stage >= 8)
    return GR_INVALID_PARMS;
  *h = bound[stage];
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::VerifyState() {
  return device ? GR_OK : GR_GENERIC;
}
void DACOM_API FDirectX11::RegisterWorldTexture(void *handle, const char *name) {
  auto *texture = Texture(handle);
  if (!texture || !name || texture->faces != 1)
    return;
  const auto directory = std::filesystem::path(ShaderPath()).parent_path().parent_path().parent_path() /
                         "MATERIALS/modern";
  if (!readMaterialPaths) {
    readMaterialPaths = true;
    std::ifstream table(directory / "textures.txt");
    std::string key, folder;
    while (table >> key >> folder) {
      if (folder.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos)
        materialPaths.try_emplace(key, folder);
    }
  }
  std::string key(name);
  for (char &c : key)
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
  const auto path = materialPaths.find(key);
  if (path == materialPaths.end())
    return;
  auto loaded = worldMaterials.try_emplace(path->second);
  auto &material = loaded.first->second;
  if (loaded.second) {
    constexpr const char *files[] = {"base.dds", "normal.dds", "surface.dds", "emissive.dds"};
    for (unsigned i = 0; i < Rp11WorldMaterial::Count; ++i) {
      const auto file = directory / path->second / files[i];
      std::ifstream input(file, std::ios::binary);
      const std::vector<char> bytes((std::istreambuf_iterator<char>(input)), {});
      void *map = nullptr;
      if (bytes.empty() || bytes.size() > UINT_MAX ||
          FAILED(LoadMemory(static_cast<unsigned>(bytes.size()), bytes.data(), &map))) {
        Log(("incomplete world material " + path->second).c_str(), E_FAIL);
        for (auto *allocated : material.maps)
          if (allocated)
            DestroyTexture(allocated);
        material = {};
        break;
      }
      material.maps[i] = Texture(map);
    }
  }
  if (material.maps[Rp11WorldMaterial::Base])
    texture->worldMaterial = &material;
}

const Rp11WorldMaterial *FDirectX11::BoundWorldMaterial() const {
  return IsHdrWorld() && bound[0] && pipeline[0] && pipeline[6] &&
         stages[0][D3DTSS_COLOROP] != D3DTOP_DISABLE ? bound[0]->worldMaterial : nullptr;
}

bool FDirectX11::UsesSrgbView(unsigned stage, bool modernLighting) const {
  return modernLighting && bound[stage] && bound[stage]->colorView;
}

void DACOM_API FDirectX11::SetDrawTraceFrame(FPlaytestDrawState* frame) {
  drawTrace = frame;
  drawTraceFirst = metrics.draws;
  previousDrawn = {};
  SetDrawTraceMaterial(nullptr, 0, nullptr);
}

void DACOM_API FDirectX11::SetDrawTraceMaterial(const char* name, uint32_t crc,
                                               FRpDrawMaterial* selected) {
  drawTraceMaterial = selected;
  drawTraceMaterialCrc = crc;
  strncpy_s(drawTraceMaterialName, name ? name : "", _TRUNCATE);
}

void FDirectX11::ReadDrawnState(Rp11ShaderKey key, bool modernLighting,
                                const Rp11Constants& constants,
                                Rp11Texture* const* texturesUsed, ID3D11BlendState* blendState,
                                ID3D11DepthStencilState* depthState) {
  auto& row = pendingDrawn;
  row = {};
  row.shaderKey = key;
  row.stage1 = (key & Rp11Stage1) != 0;
  row.modernLighting = modernLighting;
  row.shadowPass = shadowDepthTarget != nullptr;
  row.materialCrc = drawTraceMaterialCrc;
  std::copy_n(drawTraceMaterialName, std::size(row.material), row.material);
  std::copy_n(constants.diffuse, 4, row.diffuse);
  std::copy_n(constants.emissive, 4, row.emissive);

  D3D11_BLEND_DESC blend{};
  blendState->GetDesc(&blend);
  const auto& target = blend.RenderTarget[0];
  row.blend = target.BlendEnable != 0;
  row.srcBlend = static_cast<uint8_t>(target.SrcBlend);
  row.destBlend = static_cast<uint8_t>(target.DestBlend);
  row.blendOp = static_cast<uint8_t>(target.BlendOp);
  row.writeMask = target.RenderTargetWriteMask;
  D3D11_DEPTH_STENCIL_DESC depth{};
  depthState->GetDesc(&depth);
  row.depth = depth.DepthEnable != 0;
  row.depthWrite = depth.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL;
  row.depthFunc = static_cast<uint8_t>(depth.DepthFunc);
  row.stencil = depth.StencilEnable != 0;

  ID3D11ShaderResourceView* views[2]{};
  // Read the context slots after binding. D3D can clear an SRV that conflicts
  // with an active target, so the requested array alone is insufficient.
  context->PSGetShaderResources(0, 2, views);
  for (unsigned i = 0; i < 2; ++i) {
    const auto& stage = constants.stages[i];
    auto& recorded = row.stages[i];
    std::copy_n(stage.color, 3, recorded.color);
    std::copy_n(stage.alpha, 3, recorded.alpha);
    recorded.texCoord = stage.coord[0];
    recorded.transform = stage.coord[1];
    auto* view = views[i];
    if (!view)
      continue;
    D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
    view->GetDesc(&desc);
    recorded.viewBound = true;
    recorded.viewFormat = desc.Format;
    recorded.viewDimension = desc.ViewDimension;
    if (desc.ViewDimension == D3D11_SRV_DIMENSION_TEXTURE2D)
      recorded.mipLevels = desc.Texture2D.MipLevels;
    else if (desc.ViewDimension == D3D11_SRV_DIMENSION_TEXTURECUBE)
      recorded.mipLevels = desc.TextureCube.MipLevels;
    auto* texture = texturesUsed[i];
    if (texture && (view == texture->view.Get() || view == texture->colorView.Get())) {
      if (!texture->drawTraceId)
        texture->drawTraceId = ++nextDrawTraceTexture;
      recorded.textureId = texture->drawTraceId;
    }
    view->Release();
  }
}

void FDirectX11::RecordDrawnCall() {
  pendingDrawn.index = metrics.draws - drawTraceFirst + 1;
  if (auto* facegroup = drawTraceMaterial) {
    if (drawTrace->drawnCount == std::size(drawTrace->drawn)) {
      drawTrace->drawnTruncated = true;
    } else {
      if (!facegroup->drawCount)
        facegroup->firstDraw = drawTrace->drawnCount;
      auto& sample = drawTrace->drawn[drawTrace->drawnCount++];
      sample.call = pendingDrawn;
      // Fullscreen passes bypass the fixed-function recorder. A gap identifies
      // that intervening draw without misattributing its material or stages.
      if (previousDrawn.index + 1 == pendingDrawn.index)
        sample.preceding = previousDrawn;
      ++facegroup->drawCount;
    }
  }
  previousDrawn = pendingDrawn;
}

HRESULT FDirectX11::Flush(unsigned fvf) {
  if (!device || !targetView)
    return E_FAIL;
  Rp11Program *p;
  const auto key = ShaderKey(fvf);
  const bool blended = render[D3DRS_ALPHABLENDENABLE] != 0;
  const bool fadingNebulaAsteroid = asteroidPass && nebulaAsteroidMaterial && blended;
  const bool fogFadingAsteroid = IsHdrWorld() && fadingNebulaAsteroid &&
                                 nebula.fadingAsteroidEffects;
  const bool modernLighting = IsHdrWorld() && !worldLegacySurface &&
      (key & Rp11Lighting) && (fvf & D3DFVF_NORMAL) &&
      (!blended || fadingNebulaAsteroid);
  HRESULT hr = Program(key, p);
  if (FAILED(hr))
    return hr;
  context->IASetInputLayout(p->layout.Get());
  context->VSSetShader(p->vs.Get(), nullptr, 0);
  context->PSSetShader(p->ps.Get(), nullptr, 0);
  context->GSSetShader(nullptr, nullptr, 0);
  auto *drawTarget = DrawTarget();
  context->OMSetRenderTargets(1, &drawTarget, DrawDepth());
  context->RSSetViewports(1, &viewport);
  Rp11Constants c{};
  FillConstants(modernLighting, c);
  if (fogFadingAsteroid) {
    c.blend[3] |= 512u;
    for (unsigned layer = 0; layer < nebula.effectLayers; ++layer) {
      const auto& composite = nebula.pending[layer].composite;
      c.nebulaAsteroidFade[layer][0] = composite[13];
      c.nebulaAsteroidFade[layer][1] = composite[15] > 0.f ? composite[14] : 0.f;
      c.nebulaAsteroidFade[layer][2] = composite[17];
      c.nebulaAsteroidFade[layer][3] = composite[12];
      std::copy_n(composite.begin() + 20, 4, c.nebulaAsteroidVeil[layer]);
    }
  }
  if (!hasUploadedConstants || std::memcmp(&uploadedConstants, &c, sizeof(c)) != 0) {
    context->UpdateSubresource(constantBuffer.Get(), 0, nullptr, &c, 0, 0);
    uploadedConstants = c;
    hasUploadedConstants = true;
    metrics.uploadBytes += sizeof(c);
  }
  context->VSSetConstantBuffers(0, 1, constantBuffer.GetAddressOf());
  context->PSSetConstantBuffers(0, 1, constantBuffer.GetAddressOf());
  ID3D11ShaderResourceView *views[13]{};
  for (unsigned stage = 0; stage < 2; ++stage)
    if (bound[stage])
      views[stage] = UsesSrgbView(stage, modernLighting) ? bound[stage]->colorView.Get() : bound[stage]->view.Get();
  const auto *mapped = modernLighting ? BoundWorldMaterial() : nullptr;
  if (mapped) {
    views[0] = mapped->maps[Rp11WorldMaterial::Base]->view.Get();
    views[2] = mapped->maps[Rp11WorldMaterial::Normal]->view.Get();
    views[3] = mapped->maps[Rp11WorldMaterial::Surface]->view.Get();
    views[4] = mapped->maps[Rp11WorldMaterial::Emissive]->view.Get();
  }
  if (modernLighting) {
    views[5] = exposure[exposureIndex].resource.Get();
    views[6] = systemSky.resource.Get();
    if (shadowsReady)
      views[7] = sunTargets.resource.Get();
    if (activeProbe)
      views[8] = localProbes.at(activeProbe).texture.resource.Get();
  }
  views[9] = IsHdrWorld() ? atmosphereLayer : nullptr;
  if (c.nebulaEffectLayers != 0) {
    views[10] = nebula.effectDepth.resource.Get();
    views[11] = nebula.effectOptical.resource.Get();
  }
  if (fogFadingAsteroid)
    views[12] = nebula.effectRadiance.resource.Get();
  context->PSSetShaderResources(0, unsigned(std::size(views)), views);
  context->PSSetSamplers(2, 1, shadowSampler.GetAddressOf());
  context->PSSetSamplers(3, 1, postSampler.GetAddressOf());
  D3D11_BLEND_DESC blend{};
  auto &rt = blend.RenderTarget[0];
  rt.BlendEnable = !shadowDepthTarget && blended;
  rt.SrcBlend = Blend(render[D3DRS_SRCBLEND]);
  rt.DestBlend = Blend(render[D3DRS_DESTBLEND]);
  rt.BlendOp =
      static_cast<D3D11_BLEND_OP>(std::clamp(render[D3DRS_BLENDOP], 1u, 5u));
  rt.SrcBlendAlpha = Blend(render[D3DRS_SRCBLEND], true);
  rt.DestBlendAlpha = Blend(render[D3DRS_DESTBLEND], true);
  rt.BlendOpAlpha = rt.BlendOp;
  rt.RenderTargetWriteMask =
      static_cast<UINT8>(render[D3DRS_COLORWRITEENABLE] & 15);
  auto bk = Key(blend);
  auto bi = blends.find(bk);
  if (bi == blends.end()) {
    playtest::SlowScope timing("pipeline_blend_create");
    rp11::OwnedResource<ID3D11BlendState> state;
    hr = device->CreateBlendState(&blend, state.Put(metrics));
    if (FAILED(hr))
      return hr;
    bi = blends.emplace(bk, std::move(state)).first;
  }
  context->OMSetBlendState(bi->second.Get(), nullptr, ~0u);
  D3D11_DEPTH_STENCIL_DESC ds{};
  ds.DepthEnable = render[D3DRS_ZENABLE] != 0;
  // Fading rocks blend over the already fogged scene and retain its depth.
  const bool depthWrite = render[D3DRS_ZWRITEENABLE] && !(IsHdrWorld() && fadingNebulaAsteroid);
  ds.DepthWriteMask = depthWrite ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
  ds.DepthFunc = static_cast<D3D11_COMPARISON_FUNC>(
      std::clamp(render[D3DRS_ZFUNC], 1u, 8u));
  ds.StencilEnable = render[D3DRS_STENCILENABLE] != 0;
  ds.StencilReadMask = static_cast<UINT8>(render[D3DRS_STENCILMASK]);
  ds.StencilWriteMask = static_cast<UINT8>(render[D3DRS_STENCILWRITEMASK]);
  ds.FrontFace.StencilFunc = static_cast<D3D11_COMPARISON_FUNC>(
      std::clamp(render[D3DRS_STENCILFUNC], 1u, 8u));
  ds.FrontFace.StencilFailOp = static_cast<D3D11_STENCIL_OP>(
      std::clamp(render[D3DRS_STENCILFAIL], 1u, 8u));
  ds.FrontFace.StencilDepthFailOp = static_cast<D3D11_STENCIL_OP>(
      std::clamp(render[D3DRS_STENCILZFAIL], 1u, 8u));
  ds.FrontFace.StencilPassOp = static_cast<D3D11_STENCIL_OP>(
      std::clamp(render[D3DRS_STENCILPASS], 1u, 8u));
  unsigned stencilReference = render[D3DRS_STENCILREF];
  if (nebula.trackAsteroids && IsHdrWorld() && ds.DepthEnable &&
      ds.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL && !ds.StencilEnable) {
    // Track the foremost depth-writing surface. When it is replaced by
    // another opaque object, that draw also replaces the asteroid bit.
    constexpr unsigned asteroidBit = 0x80;
    ds.StencilEnable = true;
    ds.StencilReadMask = ds.StencilWriteMask = asteroidBit;
    ds.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                    D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS};
    // Blended fragments already contain the background. The exemption is
    // valid only where the asteroid supplied the opaque color.
    stencilReference = nebula.unfoggedAsteroids && !rt.BlendEnable ? asteroidBit : 0;
  }
  ds.BackFace = ds.FrontFace;
  if (shadowDepthTarget) {
    ds.DepthEnable = true;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    ds.StencilEnable = false;
  }
  auto dk = Key(ds);
  auto di = depths.find(dk);
  if (di == depths.end()) {
    playtest::SlowScope timing("pipeline_depth_create");
    rp11::OwnedResource<ID3D11DepthStencilState> state;
    hr = device->CreateDepthStencilState(&ds, state.Put(metrics));
    if (FAILED(hr))
      return hr;
    di = depths.emplace(dk, std::move(state)).first;
  }
  context->OMSetDepthStencilState(di->second.Get(), stencilReference);
  D3D11_RASTERIZER_DESC rs{};
  rs.MultisampleEnable = worldPass && worldTargets.color && configuredSamples > 1;
  rs.FillMode = render[D3DRS_FILLMODE] == D3DFILL_WIREFRAME
                    ? D3D11_FILL_WIREFRAME
                    : D3D11_FILL_SOLID;
  rs.CullMode = render[D3DRS_CULLMODE] == D3DCULL_NONE ? D3D11_CULL_NONE
                                                       : D3D11_CULL_BACK;
  rs.FrontCounterClockwise = render[D3DRS_CULLMODE] == D3DCULL_CW;
  rs.DepthClipEnable = render[D3DRS_CLIPPING] != 0;
  rs.DepthBias = -static_cast<int>(std::min(render[D3DRS_ZBIAS], 16u));
  if (shadowDepthTarget) {
    rs.DepthClipEnable = true;
    rs.MultisampleEnable = false;
    rs.DepthBias = 2;
    rs.SlopeScaledDepthBias = 0.75f;
    rs.DepthBiasClamp = 0.002f;
  }
  auto rk = Key(rs);
  auto ri = rasters.find(rk);
  if (ri == rasters.end()) {
    playtest::SlowScope timing("pipeline_rasterizer_create");
    rp11::OwnedResource<ID3D11RasterizerState> state;
    hr = device->CreateRasterizerState(&rs, state.Put(metrics));
    if (FAILED(hr))
      return hr;
    ri = rasters.emplace(rk, std::move(state)).first;
  }
  context->RSSetState(ri->second.Get());
  for (unsigned stage = 0; stage < 2; ++stage) {
    const auto &s = stages[stage];
    D3D11_SAMPLER_DESC samp{};
    unsigned min = s[D3DTSS_MINFILTER], mag = s[D3DTSS_MAGFILTER],
             mip = s[D3DTSS_MIPFILTER];
    samp.Filter = static_cast<D3D11_FILTER>((min == D3DTEXF_LINEAR ? 0x10 : 0) |
                                            (mag == D3DTEXF_LINEAR ? 4 : 0) |
                                            (mip == D3DTEXF_LINEAR ? 1 : 0));
    if (min == D3DTEXF_ANISOTROPIC || mag == D3DTEXF_ANISOTROPIC)
      samp.Filter = D3D11_FILTER_ANISOTROPIC;
    samp.AddressU = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(
        std::clamp(s[D3DTSS_ADDRESSU], 1u, 5u));
    samp.AddressV = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(
        std::clamp(s[D3DTSS_ADDRESSV], 1u, 5u));
    samp.AddressW = static_cast<D3D11_TEXTURE_ADDRESS_MODE>(
        std::clamp(s[D3DTSS_ADDRESSW], 1u, 5u));
    samp.MaxAnisotropy = std::clamp(s[D3DTSS_MAXANISOTROPY], 1u, 16u);
    // Only use the override on mipmapped, linearly sampled world textures.
    // Point-filtered textures, cube data, and HUD draws keep their own state.
    const auto *texture = bound[stage];
    if (worldPass && activeAnisotropy > 1 && texture && texture->faces == 1 &&
        texture->mips > 1 && min == D3DTEXF_LINEAR && mag == D3DTEXF_LINEAR &&
        mip != D3DTEXF_NONE && texture->pf != rp11::PixelBC5) {
      samp.Filter = D3D11_FILTER_ANISOTROPIC;
      samp.MaxAnisotropy = activeAnisotropy;
    }
    samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samp.MinLOD = float(s[D3DTSS_MAXMIPLEVEL]);
    samp.MaxLOD = mip == D3DTEXF_NONE ? 0 : D3D11_FLOAT32_MAX;
    std::memcpy(&samp.MipLODBias, &s[D3DTSS_MIPMAPLODBIAS], 4);
    unsigned bc = s[D3DTSS_BORDERCOLOR];
    samp.BorderColor[0] = float((bc >> 16) & 255) / 255;
    samp.BorderColor[1] = float((bc >> 8) & 255) / 255;
    samp.BorderColor[2] = float(bc & 255) / 255;
    samp.BorderColor[3] = float(bc >> 24) / 255;
    auto sk = Key(samp);
    auto si = samplers.find(sk);
    if (si == samplers.end()) {
      playtest::SlowScope timing("pipeline_sampler_create");
      rp11::OwnedResource<ID3D11SamplerState> state;
      hr = device->CreateSamplerState(&samp, state.Put(metrics));
      if (FAILED(hr))
        return hr;
      si = samplers.emplace(sk, std::move(state)).first;
    }
    context->PSSetSamplers(stage, 1, si->second.GetAddressOf());
  }
  if (drawTrace) {
    Rp11Texture* const texturesUsed[] = {
        mapped ? mapped->maps[Rp11WorldMaterial::Base] : bound[0], bound[1]};
    ReadDrawnState(key, modernLighting, c, texturesUsed, bi->second.Get(), di->second.Get());
  }
  return S_OK;
}
HRESULT FDirectX11::UploadRing(Rp11Ring &ring, unsigned bind, const void *data,
                               unsigned bytes, unsigned &offset) {
  if (!bytes || !data)
    return E_INVALIDARG;
  bool discard = !ring.gpu || ring.cursor + bytes > ring.capacity;
  unsigned aligned = (bytes + 15) & ~15u;
  if (!ring.gpu || aligned > ring.capacity) {
    ring.gpu.Reset();
    ring.capacity = std::max(1024u * 1024u, aligned);
    ring.cursor = 0;
    D3D11_BUFFER_DESC d{};
    d.ByteWidth = ring.capacity;
    d.Usage = D3D11_USAGE_DYNAMIC;
    d.BindFlags = bind;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    HRESULT hr = device->CreateBuffer(&d, nullptr, ring.gpu.Put(metrics,d.ByteWidth));
    if (FAILED(hr))
      return hr;
    discard = true;
  }
  if (discard)
    ring.cursor = 0;
  D3D11_MAPPED_SUBRESOURCE map{};
  HRESULT hr = context->Map(ring.gpu.Get(), 0,
                            discard ? D3D11_MAP_WRITE_DISCARD
                                    : D3D11_MAP_WRITE_NO_OVERWRITE,
                            0, &map);
  if (FAILED(hr))
    return hr;
  offset = ring.cursor;
  std::memcpy(static_cast<uint8_t *>(map.pData) + offset, data, bytes);
  context->Unmap(ring.gpu.Get(), 0);
  metrics.uploadBytes+=bytes;
  ring.cursor += aligned;
  return S_OK;
}
GENRESULT FDirectX11::Draw(unsigned prim, unsigned fvf, const void *data,
                           unsigned count, const uint16_t *index,
                           unsigned indexCount) {
  rp11::Layout layout;
  if (!data || !count || !rp11::DescribeFvf(fvf, layout) || prim < 1 ||
      prim > 6 || count > UINT_MAX / layout.stride)
    return GR_INVALID_PARMS;
  unsigned drawCount = index ? indexCount : count;
  if (!rp11::PrimitiveCount(prim, drawCount))
    return GR_OK;
  for (unsigned i = 0; index && i < indexCount; i++)
    if (index[i] >= count)
      return GR_INVALID_PARMS;
  HRESULT hr = Flush(fvf);
  if (FAILED(hr))
    return hr;
  unsigned vbOffset;
  hr = UploadRing(vertices, D3D11_BIND_VERTEX_BUFFER, data,
                  count * layout.stride, vbOffset);
  if (FAILED(hr))
    return hr;
  context->IASetVertexBuffers(0, 1, vertices.gpu.GetAddressOf(), &layout.stride,
                              &vbOffset);
  std::vector<uint16_t> fan;
  if (prim == 6) {
    if (!rp11::FanIndices(drawCount, index, fan))
      return GR_INVALID_PARMS;
    index = fan.data();
    indexCount = unsigned(fan.size());
    prim = 4;
  }
  static const D3D11_PRIMITIVE_TOPOLOGY topo[] = {
      D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED,
      D3D11_PRIMITIVE_TOPOLOGY_POINTLIST,
      D3D11_PRIMITIVE_TOPOLOGY_LINELIST,
      D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP,
      D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST,
      D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP};
  context->IASetPrimitiveTopology(topo[prim]);
  if (index) {
    unsigned offset;
    hr = UploadRing(indices, D3D11_BIND_INDEX_BUFFER, index, indexCount * 2,
                    offset);
    if (FAILED(hr))
      return hr;
    context->IASetIndexBuffer(indices.gpu.Get(), DXGI_FORMAT_R16_UINT, offset);
  }
  if (drawTrace)
    RecordDrawnCall();
  if (index)
    context->DrawIndexed(indexCount, 0, 0);
  else
    context->Draw(count, 0);
  ++drawCalls;++metrics.draws;
  metrics.primitives+=rp11::PrimitiveCount(prim,index?indexCount:count);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::DrawPrimitive(unsigned long p, unsigned f,
                                              const void *v, unsigned n,
                                              void *) {
  return Draw(p, f, v, n, nullptr, 0);
}
GENRESULT DACOM_API FDirectX11::DrawIndexedPrimitiveUp(
    unsigned long p, unsigned f, const void *v, unsigned n, const void *i,
    unsigned ni, unsigned long) {
  if (!i)
    return GR_INVALID_PARMS;
  return Draw(p, f, v, n, static_cast<const uint16_t *>(i), ni);
}
HRESULT FDirectX11::Readback(std::vector<uint8_t> &pixels) {
  return ReadSurface(target.Get(), pixels);
}
HRESULT FDirectX11::ReadSurface(ID3D11Texture2D *surface,
                                std::vector<uint8_t> &pixels) {
  if (!surface)
    return E_FAIL;
  D3D11_TEXTURE2D_DESC d{};
  surface->GetDesc(&d);
  d.Usage = D3D11_USAGE_STAGING;
  d.BindFlags = 0;
  d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  rp11::OwnedResource<ID3D11Texture2D> staging;
  HRESULT hr = device->CreateTexture2D(&d, nullptr, staging.Put(metrics,rp11::TextureEstimate(d)));
  if (FAILED(hr))
    return hr;
  context->CopyResource(staging.Get(), surface);
  D3D11_MAPPED_SUBRESOURCE m{};
  hr = context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m);
  if (FAILED(hr))
    return hr;
  pixels.resize(size_t(d.Width) * d.Height * 4);
  for (unsigned y = 0; y < d.Height; y++)
    std::memcpy(pixels.data() + size_t(y) * d.Width * 4,
                static_cast<const uint8_t *>(m.pData) + size_t(y) * m.RowPitch,
                d.Width * 4);
  context->Unmap(staging.Get(), 0);
  return S_OK;
}

Rp11Buffer *FDirectX11::Vb(void *h) const {
  if (h == reinterpret_cast<void *>(~uintptr_t(0)))
    return currentPool;
  auto b = static_cast<Rp11Buffer *>(h);
  return vbs.count(b) ? b : nullptr;
}
Rp11Buffer *FDirectX11::Ib(void *h) {
  if (h == reinterpret_cast<void *>(~uintptr_t(0)))
    return &scratchIb;
  auto b = static_cast<Rp11Buffer *>(h);
  return ibs.count(b) ? b : nullptr;
}
GENRESULT DACOM_API FDirectX11::CreateVb(unsigned f, unsigned count,
                                         unsigned **out, unsigned flags) {
  if (!out)
    return GR_INVALID_PARMS;
  *out = nullptr;
  rp11::Layout l;
  if (!rp11::DescribeFvf(f, l) || !count || count > UINT_MAX / l.stride)
    return GR_INVALID_PARMS;
  if (flags & 1) {
    auto &pooled = pools[f];
    if (!pooled) {
      unsigned *handle = nullptr;
      auto hr = CreateVb(f, std::max(4096u, count), &handle, 0x200);
      if (hr < 0)
        return hr;
      pooled = reinterpret_cast<Rp11Buffer *>(handle);
    } else if (count > pooled->count) {
      auto hr = ResizeVb(pooled, f, count);
      if (hr < 0)
        return hr;
    }
    currentPool = pooled;
    *out = reinterpret_cast<unsigned *>(pooled);
    return GR_OK;
  }
  auto b = std::make_unique<Rp11Buffer>();
  b->fvf = f;
  b->count = count;
  b->stride = l.stride;
  b->flags = flags;
  b->data.resize(size_t(count) * l.stride);
  b->allocation.Reset(b->data.data(),b->data.capacity());
  vbs.insert(b.get());
  *out = reinterpret_cast<unsigned *>(b.release());
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::DestroyVb(void **h) {
  if (!h)
    return GR_INVALID_PARMS;
  auto b = Vb(*h);
  if (!b)
    return GR_INVALID_PARMS;
  for (auto i = pools.begin(); i != pools.end();)
    if (i->second == b)
      i = pools.erase(i);
    else
      ++i;
  if (selectedVb == b)
    selectedVb = nullptr;
  if (currentPool == b)
    currentPool = nullptr;
  vbs.erase(b);
  delete b;
  *h = nullptr;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::ResizeVb(void *h, unsigned f, unsigned count) {
  auto b = Vb(h);
  rp11::Layout l;
  if (!b || b->locked || !rp11::DescribeFvf(f, l) || !count ||
      count > UINT_MAX / l.stride)
    return GR_INVALID_PARMS;
  b->data.resize(size_t(count) * l.stride);
  b->allocation.Reset(b->data.data(),b->data.capacity());
  b->fvf = f;
  b->stride = l.stride;
  b->count = count;
  b->cursor = 0;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::LockVb(void *h, unsigned *offset, void **out,
                                       unsigned count) {
  auto b = Vb(h);
  if (!b || !out || b->locked || !count || count > b->count)
    return GR_INVALID_PARMS;
  unsigned start = offset ? *offset / b->stride : 0;
  if (b->flags & 0x200)
    start = b->cursor + count > b->count ? 0 : b->cursor;
  if (start > b->count - count)
    return GR_INVALID_PARMS;
  b->cursor = start + count;
  b->lockStart = start;
  *out = b->data.data() + size_t(start) * b->stride;
  if (offset)
    *offset = start;
  b->locked = true;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::UnlockVb(void *h) {
  auto b = Vb(h);
  if (!b || !b->locked)
    return GR_INVALID_PARMS;
  b->locked = false;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::CopyVertexData(void *dest, unsigned f,
                                               const FRpVertexSrcDesc *src,
                                               unsigned start, unsigned count) {
  if (!src)
    return GR_INVALID_PARMS;
  return rp11::CopyStreams(dest, f, *src, start, count) ? GR_OK
                                                        : GR_INVALID_PARMS;
}
GENRESULT DACOM_API FDirectX11::CopyVertices(void *h, unsigned *offset,
                                             const FRpVertexSrcDesc *src,
                                             unsigned start, unsigned count) {
  if (!src)
    return GR_INVALID_PARMS;
  if (h == reinterpret_cast<void *>(~uintptr_t(0))) {
    unsigned *pooled = nullptr;
    auto hr = CreateVb(src->SrcFvf, count, &pooled, 1);
    if (hr < 0)
      return hr;
    h = pooled;
  }
  auto b = Vb(h);
  if (!b)
    return GR_INVALID_PARMS;
  bool wasLocked = b->locked;
  void *locked = nullptr;
  GENRESULT hr = GR_OK;
  if (wasLocked) {
    unsigned startAt = offset ? *offset : 0;
    if (startAt > b->count - b->lockStart ||
        count > b->count - b->lockStart - startAt)
      return GR_INVALID_PARMS;
    locked = b->data.data() + size_t(b->lockStart + startAt) * b->stride;
  } else {
    hr = LockVb(h, offset, &locked, count);
  }
  if (hr < 0)
    return hr;
  // RP9's converter writes at StartVertex in its destination. Use a bounded
  // scratch prefix instead of constructing a pointer before the locked
  // allocation.
  if (start > UINT_MAX / b->stride - count) {
    if (!wasLocked)
      UnlockVb(h);
    return GR_INVALID_PARMS;
  }
  std::vector<uint8_t> converted(size_t(start + count) * b->stride);
  hr = CopyVertexData(converted.data(), b->fvf, src, start, count);
  if (hr >= 0)
    std::memcpy(locked, converted.data() + size_t(start) * b->stride,
                size_t(count) * b->stride);
  if (!wasLocked)
    UnlockVb(h);
  return hr;
}
GENRESULT DACOM_API FDirectX11::SelectVb(void *h) {
  selectedVb = Vb(h);
  if (!h) {
    selectedIb = nullptr;
    baseVertex = 0;
  }
  return selectedVb ? GR_OK : GR_INVALID_PARMS;
}
GENRESULT DACOM_API FDirectX11::GetVbInfo(void *h, unsigned *f,
                                          unsigned *count) {
  auto b = Vb(h);
  if (!b || !f || !count)
    return GR_INVALID_PARMS;
  *f = b->fvf;
  *count = b->count;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::IsVbValid(void *h) {
  return h == reinterpret_cast<void*>(~uintptr_t(0)) || Vb(h) != nullptr;
}
GENRESULT DACOM_API FDirectX11::VbMgrInit(void *, void *, void *, void *) {
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::VbMgrReleaseAll() {
  while (!pools.empty()) {
    void *h = pools.begin()->second;
    DestroyVb(&h);
  }
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::LockVertexMemory(unsigned f, unsigned count,
                                                 FVertexMemoryLock *out) {
  if (!out)
    return GR_INVALID_PARMS;
  auto &b = pools[f];
  if (!b) {
    unsigned *h = nullptr;
    GENRESULT hr = CreateVb(f, std::max(4096u, count), &h, 0x200);
    if (hr < 0)
      return hr;
    b = reinterpret_cast<Rp11Buffer *>(h);
  }
  if (count > b->count) {
    GENRESULT hr = ResizeVb(b, f, count);
    if (hr < 0)
      return hr;
  }
  unsigned offset = 0;
  currentPool = b;
  GENRESULT hr = LockVb(b, &offset, &out->Vertices, count);
  out->Listing = {b, f, offset};
  // The manager contract also selects this stream for subsequent indexed draws.
  if (hr >= 0)
    selectedVb = b;
  return hr;
}
GENRESULT DACOM_API FDirectX11::UnlockVertexMemory(FVertexMemoryLock *out) {
  return out ? UnlockVb(out->Listing.VertexBuffer) : GR_INVALID_PARMS;
}
GENRESULT DACOM_API FDirectX11::CreateIb(unsigned count, unsigned **out,
                                         unsigned flags) {
  if (!out || !count || count > UINT_MAX / 2)
    return GR_INVALID_PARMS;
  auto b = std::make_unique<Rp11Buffer>();
  b->count = count;
  b->stride = 2;
  b->flags = (flags & 1) ? 0x200 : 0;
  b->data.resize(size_t(count) * 2);
  b->allocation.Reset(b->data.data(),b->data.capacity());
  ibs.insert(b.get());
  *out = reinterpret_cast<unsigned *>(b.release());
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::DestroyIb(void **h) {
  if (!h)
    return GR_INVALID_PARMS;
  auto b = Ib(*h);
  if (!b)
    return GR_INVALID_PARMS;
  if (b != &scratchIb) {
    if (selectedIb == b)
      selectedIb = nullptr;
    ibs.erase(b);
    delete b;
  }
  *h = nullptr;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::ResizeIb(void *h, unsigned count) {
  auto b = Ib(h);
  if (!b || b->locked || !count || count > UINT_MAX / 2)
    return GR_INVALID_PARMS;
  b->count = count;
  b->cursor = 0;
  b->data.resize(size_t(count) * 2);
  b->allocation.Reset(b->data.data(),b->data.capacity());
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::LockIb(void *h, unsigned *offset, void **out,
                                       unsigned count) {
  auto b = Ib(h);
  if (!b || !out || b->locked || !count || count > b->count)
    return GR_INVALID_PARMS;
  unsigned start = offset ? *offset : 0;
  if (b->flags & 0x200)
    start = b->cursor + count > b->count ? 0 : b->cursor;
  if (start > b->count - count)
    return GR_INVALID_PARMS;
  b->cursor = start + count;
  *out = b->data.data() + size_t(start) * 2;
  if (offset)
    *offset = start;
  b->locked = true;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::UnlockIb(void *h) {
  auto b = Ib(h);
  if (!b || !b->locked)
    return GR_INVALID_PARMS;
  b->locked = false;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::CopyIndices(void *h, unsigned *offset,
                                            const unsigned short *src,
                                            unsigned count) {
  if (!src)
    return GR_INVALID_PARMS;
  void *dest;
  GENRESULT hr = LockIb(h, offset, &dest, count);
  if (hr < 0)
    return hr;
  std::memcpy(dest, src, size_t(count) * 2);
  return UnlockIb(h);
}
GENRESULT DACOM_API FDirectX11::SelectIb(void *h, unsigned base, unsigned,
                                         unsigned) {
  selectedIb = Ib(h);
  baseVertex = base;
  return selectedIb ? GR_OK : GR_INVALID_PARMS;
}
GENRESULT DACOM_API FDirectX11::GetIbCapacity(void *h, unsigned *out) {
  auto b = Ib(h);
  if (!b || !out)
    return GR_INVALID_PARMS;
  *out = b->count;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::IsIbValid(void *h) {
  const auto* buffer = Ib(h);
  return buffer && !buffer->data.empty();
}
GENRESULT DACOM_API FDirectX11::DrawPrimitiveVb(unsigned long p, void *h,
                                                unsigned start, unsigned count,
                                                void *) {
  auto b = Vb(h);
  if (!b || b->locked || start > b->count || count > b->count - start)
    return GR_INVALID_PARMS;
  return Draw(p, b->fvf, b->data.data() + size_t(start) * b->stride, count,
              nullptr, 0);
}
GENRESULT DACOM_API FDirectX11::DrawIndexedPrimitiveVb(
    unsigned long p, void *h, unsigned base, unsigned count, const void *index,
    unsigned ni, unsigned long) {
  auto b = Vb(h);
  if (!b || !index || b->locked || base > b->count || count > b->count - base)
    return GR_INVALID_PARMS;
  return Draw(p, b->fvf, b->data.data() + size_t(base) * b->stride, count,
              static_cast<const uint16_t *>(index), ni);
}
GENRESULT DACOM_API FDirectX11::DrawIndexedPrimitive(unsigned long p,
                                                     unsigned min,
                                                     unsigned count,
                                                     unsigned start,
                                                     unsigned ni) {
  if (!selectedVb || !selectedIb || selectedIb->locked ||
      start > selectedIb->count || ni > selectedIb->count - start ||
      min > UINT_MAX - count)
    return GR_INVALID_PARMS;
  const auto *index =
      reinterpret_cast<const uint16_t *>(selectedIb->data.data()) + start;
  for (unsigned i = 0; i < ni; ++i)
    if (index[i] < min || index[i] >= min + count)
      return GR_INVALID_PARMS;
  return DrawIndexedPrimitiveVb(p, selectedVb, baseVertex, min + count, index,
                                ni, 0);
}
GENRESULT DACOM_API FDirectX11::SetGammaFunction(unsigned mask, float g,
                                                 float brightness,
                                                 float contrast, float bias) {
  if (g <= 0)
    return GR_INVALID_PARMS;
  for (unsigned channel = 0; channel < 3; channel++)
    if (mask & (1u << channel))
      for (unsigned i = 0; i < 256; i++) {
        float v =
            brightness +
            std::pow(std::max(0.f, contrast * (float(i) / 255) + bias), 1 / g);
        gamma[channel][i] =
            static_cast<unsigned short>(std::clamp(v, 0.f, 1.f) * 65535);
      }
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetGammaRamp(unsigned channel,
                                             const unsigned short *values) {
  if (!values || channel == 0 || (channel & ~7u))
    return GR_INVALID_PARMS;
  for (unsigned i = 0; i < 3; ++i)
    if (channel & (1u << i))
      std::memcpy(gamma[i], values, 512);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetGammaRamp(unsigned channel,
                                             unsigned short *values) {
  if (!values || (channel != 1 && channel != 2 && channel != 4))
    return GR_INVALID_PARMS;
  std::memcpy(values, gamma[channel == 1 ? 0 : channel == 2 ? 1 : 2], 512);
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::SetGammaEnable(unsigned char enable) {
  gammaEnabled = (enable & 1) != 0;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetGammaEnable() {
  return gammaEnabled ? GR_OK : GR_GENERIC;
}
GENRESULT DACOM_API FDirectX11::GetBufferInterface(void *, void *) {
  return Unsupported;
}
GENRESULT DACOM_API FDirectX11::GetDeviceStats(void *) {
  return device ? Unsupported : GR_GENERIC;
}
GENRESULT DACOM_API FDirectX11::GetTextureInterface(void *, void *, void *) {
  return Unsupported;
}
GENRESULT DACOM_API FDirectX11::SetRenderTarget(void *, void *, void *) {
  return Unsupported;
}
GENRESULT DACOM_API FDirectX11::GetRenderTarget(void *) { return Unsupported; }
GENRESULT DACOM_API FDirectX11::UnsupportedManagerOperation() {
  return Unsupported;
}
GENRESULT DACOM_API FDirectX11::UnsupportedVertexBufferOperation(void *) {
  return Unsupported;
}
#ifndef RP11_COMPONENT_TEST
struct Rp11Factory final : IComponentFactory {
  unsigned long refs = 1;
  GENRESULT DACOM_API QueryInterface(const char *id, void **out) override {
    if (!out || !id)
      return GR_INVALID_PARMS;
    *out = nullptr;
    if (std::strcmp(id, Iids::ComponentFactory) != 0)
      return GR_INTERFACE_UNSUPPORTED;
    *out = this;
    AddRef();
    return GR_OK;
  }
  unsigned long DACOM_API AddRef() override { return ++refs; }
  unsigned long DACOM_API Release() override {
    auto n = --refs;
    if (!n)
      delete this;
    return n;
  }
  GENRESULT DACOM_API CreateInstance(AGGDESC *desc, void **out) override {
    if (!desc || !out)
      return GR_INVALID_PARMS;
    *out = nullptr;
    auto d = reinterpret_cast<Rp11AggDesc *>(desc);
    if (d->Size != sizeof(Rp11AggDesc) || !d->Name ||
        std::strcmp(d->Name, "DirectX11") || (d->Outer && !d->Inner))
      return GR_INTERFACE_UNSUPPORTED;
    auto p = new (std::nothrow) FDirectX11;
    if (!p)
      return GR_OUT_OF_MEMORY;
    if (d->Outer) {
      p->outer = d->Outer;
      *d->Inner = &p->inner;
    }
    if (d->Section && *d->Section)
      p->section = d->Section;
    *out = static_cast<IRenderPipeline *>(p);
    return GR_OK;
  }
};
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    auto manager = DACOM_Acquire();
    if (manager) {
      auto factory = new (std::nothrow) Rp11Factory;
      if (factory) {
        manager->RegisterComponent(
            factory, "DirectX11",
            0x40000000u);
        factory->Release();
      }
    }
  }
  return TRUE;
}
#endif
