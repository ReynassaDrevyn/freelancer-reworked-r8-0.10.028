#include "playtest_trace.h"
#include "RP11.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <d3dcompiler.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <wincodec.h>
namespace {
const char GammaShader[] = R"(
Texture2D Scene:register(t0);Texture1D<float4> Ramp:register(t1);
struct Vertex {float4 position:SV_Position;};
Vertex VSMain(uint id:SV_VertexID) {Vertex v;v.position=float4(id==2?3:-1,id==1?3:-1,0,1);return v;}
float4 PSMain(Vertex v):SV_Target {
 float4 c=Scene.Load(int3(v.position.xy,0));
 float3 x=saturate(c.rgb)*255;int3 lo=int3(x);int3 hi=min(lo+1,255);float3 t=frac(x);
 return float4(lerp(Ramp.Load(int2(lo.r,0)).r,Ramp.Load(int2(hi.r,0)).r,t.r),
               lerp(Ramp.Load(int2(lo.g,0)).g,Ramp.Load(int2(hi.g,0)).g,t.g),
               lerp(Ramp.Load(int2(lo.b,0)).b,Ramp.Load(int2(hi.b,0)).b,t.b),c.a);
})";

const char PostShader[] = R"(
Texture2D<float4> Scene : register(t0);
Texture2D<float4> Reduced : register(t1);
Texture2D<float> Exposure : register(t2);
SamplerState LinearClamp : register(s0);
cbuffer PostSettings : register(b0) { float2 SceneSize; float Bloom; float Adaptation; float StrongSunlight; };

float3 Decode(float3 rgb) {
  rgb=max(0,rgb);
  return lerp(rgb/12.92,pow((rgb+0.055)/1.055,2.4),step(0.04045,rgb));
}
float3 Encode(float3 rgb) {
  rgb=max(0,rgb);
  return lerp(12.92*rgb,1.055*pow(rgb,1.0/2.4)-0.055,step(0.0031308,rgb));
}

float4 Reduce(float4 position : SV_Position) : SV_Target {
  float2 uv = position.xy / max(floor(SceneSize / 4), 1);
  float2 d = 1 / SceneSize;
  float3 color = 0, bright = 0;
  [unroll] for (int y = -1; y <= 1; y += 2)
    [unroll] for (int x = -1; x <= 1; x += 2) {
      float3 sampleColor = Decode(Scene.SampleLevel(LinearClamp, uv + d*float2(x,y), 0).rgb);
      color += sampleColor * 0.25;
      float peak=max(sampleColor.r,max(sampleColor.g,sampleColor.b));
      bright += sampleColor * (0.25 * saturate((peak-1.15)/max(peak,0.001)));
    }
  float luminance = dot(color, float3(0.2126, 0.7152, 0.0722));
  return float4(bright, log2(max(luminance, 0.01)));
}

float4 BloomUpsample(float4 position : SV_Position) : SV_Target {
  float2 halfStep = 0.5 / max(floor(SceneSize / 4), 1);
  float2 uv = position.xy * (2 * halfStep);
  float3 tight = Reduced.SampleLevel(LinearClamp, uv, 0).rgb;
  float3 soft = 0;
  [unroll] for (int y=-1; y<=1; y+=2)
    [unroll] for (int x=-1; x<=1; x+=2)
      soft += Reduced.SampleLevel(LinearClamp, uv+halfStep*float2(x,y), 1).rgb;
  return float4(tight*0.65+soft*0.0875,0);
}

float Adapt(float4 position : SV_Position) : SV_Target {
  uint width, height, levels;
  Reduced.GetDimensions(0, width, height, levels);
  float average = exp2(Reduced.Load(int3(0, 0, levels - 1)).a);
  float target = StrongSunlight ? clamp(0.14 / average, 0.92, 1.08) : clamp(0.14 / average, 0.85, 1.15);
  return lerp(Exposure.Load(int3(0, 0, 0)), target, Adaptation);
}

float4 Tone(float4 position : SV_Position) : SV_Target {
  float4 scene = Scene.Load(int3(position.xy, 0));
  float3 glow = Reduced.SampleLevel(LinearClamp, position.xy / SceneSize, 0).rgb;
  float3 linearColor = Decode(scene.rgb);
  float exposure = Exposure.Load(int3(0, 0, 0));
  // Preserve authored colors through the display range. Adaptive exposure
  // and the highlight shoulder act on the extra light around display white.
  float knee = StrongSunlight ? 0.70 : 0.93;
  float3 x = min(linearColor,knee)+exposure*(max(linearColor-knee,0)+Bloom*glow);
  float peak = max(x.r,max(x.g,x.b));
  float highlight = max(0,peak-knee);
  float mapped = min(peak,knee)+highlight/(1+highlight/(1-knee));
  float3 shoulder = x*(mapped/max(peak,1e-6));
  // Effects are authored for the channel clipping of the Classic target.
  // Additive flare cores lose saturation only after the scene exceeds display white.
  float scenePeak = max(scene.r,max(scene.g,scene.b));
  float3 authoredClip = saturate(scene.rgb);
  return float4(lerp(Encode(shoulder), authoredClip, smoothstep(1.0,2.0,scenePeak)),
                saturate(scene.a));
})";
}
HRESULT FDirectX11::LoadMemory(unsigned size, const void *bytes, void **out) {
  rp11::Image image;
  std::string error;
  if (!rp11::DecodeImage(bytes, size, image, error))
    return E_INVALIDARG;
  return LoadImage(image, out);
}
HRESULT FDirectX11::InitializePresentation() {
  ComPtr<ID3D11Device1> dev1;
  HRESULT hr = device.As(&dev1);
  if (FAILED(hr))
    return hr;
  hr = context.As(&context1);
  if (FAILED(hr))
    return hr;
  D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
  hr = dev1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION,
                                      __uuidof(ID3D11Device), nullptr,
                                      &auxiliaryState);
  if (FAILED(hr))
    return hr;
  ComPtr<ID3DBlob> vs, ps, error;
  ++metrics.compiles;
  hr = D3DCompile(GammaShader, sizeof(GammaShader), "RP11 gamma", nullptr,
                  nullptr, "VSMain", "vs_5_0", 0, 0, &vs, &error);
  if (FAILED(hr))
    return hr;
  ++metrics.compiles;
  hr = D3DCompile(GammaShader, sizeof(GammaShader), "RP11 gamma", nullptr,
                  nullptr, "PSMain", "ps_5_0", 0, 0, &ps, &error);
  if (FAILED(hr))
    return hr;
  hr = device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(),
                                  nullptr, gammaVs.Put(metrics));
  if (FAILED(hr))
    return hr;
  hr = device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(),
                                 nullptr, gammaPs.Put(metrics));
  if (FAILED(hr))
    return hr;
  D3D11_TEXTURE1D_DESC desc{};
  desc.Width = 256;
  desc.MipLevels = desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_R16G16B16A16_UNORM;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  hr = device->CreateTexture1D(&desc, nullptr, gammaTexture.Put(metrics,2048));
  if (FAILED(hr))
    return hr;
  hr = device->CreateShaderResourceView(gammaTexture.Get(), nullptr,
                                        gammaResource.Put(metrics));
  if (SUCCEEDED(hr)) {
    const HRESULT post = InitializePostProcessing();
    if (FAILED(post)) {
      tonePs.Reset();
      Log("world tone mapping unavailable, using the legacy color path", post);
    }
  }
  return hr;
}
void DACOM_API FDirectX11::SetWorldQuality(unsigned samples, unsigned anisotropy) {
  requestedSamples = samples == 2 || samples == 4 || samples == 8 ? samples : 1;
  requestedAnisotropy = std::clamp(anisotropy, 1u, 16u);
}

void DACOM_API FDirectX11::SetWorldColor(bool hdr, float bloom) {
  requestedHdr = hdr;
  bloomStrength = std::clamp(bloom, 0.f, 1.f);
}

void DACOM_API FDirectX11::ConfigureModernLook(bool sunlight, bool enhanceAsteroids) {
  strongSunlight = sunlight;
  asteroidSurfaces = enhanceAsteroids;
}

void DACOM_API FDirectX11::SetNebulaAsteroidMaterial(bool active) {
  nebulaAsteroidMaterial = active;
}

bool DACOM_API FDirectX11::SetAsteroidPass(bool active) {
  if (!IsHdrWorld())
    return false;
  if (active == asteroidPass)
    return active && asteroidSurfaces;
  asteroidPass = active;
  if (!active)
    nebulaAsteroidMaterial = false;
  if (nebula.effectsPhase)
    return active && asteroidSurfaces; // The frame's near-field timer has already closed.
  if (auto* timing = gpuTiming && gpuSceneOpen ? &gpuTiming->ring : nullptr) {
    if (active)
      timing->BeginWorldPass(rp11::gpu::WorldPass::Asteroids);
    else
      timing->EndWorldPass(rp11::gpu::WorldPass::Asteroids);
  }
  return active && asteroidSurfaces;
}

HRESULT FDirectX11::InitializePostProcessing() {
  const auto compile = [&](const char *entry, auto &shader) {
    ComPtr<ID3DBlob> code, error;
    ++metrics.compiles;
    HRESULT hr = D3DCompile(PostShader, sizeof(PostShader), "RP11 postprocess",
                           nullptr, nullptr, entry, "ps_5_0", 0, 0, &code, &error);
    if (FAILED(hr)) {
      if (error)
        Log(static_cast<const char *>(error->GetBufferPointer()), hr);
      return hr;
    }
    return device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(),
                                     nullptr, shader.Put(metrics));
  };
  HRESULT hr = compile("Reduce", reducePs);
  if (SUCCEEDED(hr))
    hr = compile("Adapt", exposurePs);
  if (SUCCEEDED(hr))
    hr = compile("BloomUpsample", bloomPs);
  if (SUCCEEDED(hr))
    hr = compile("Tone", tonePs);
  D3D11_SAMPLER_DESC sampler{};
  sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
  sampler.MaxAnisotropy = 1;
  sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
  sampler.MaxLOD = D3D11_FLOAT32_MAX;
  if (SUCCEEDED(hr))
    hr = device->CreateSamplerState(&sampler, postSampler.Put(metrics));
  D3D11_BUFFER_DESC constants{};
  constants.ByteWidth = 8 * sizeof(float);
  constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  if (SUCCEEDED(hr))
    hr = device->CreateBuffer(&constants, nullptr,
                              postConstants.Put(metrics, constants.ByteWidth));
  return hr;
}

void FDirectX11::ResetWorldTargets(bool keepExposure) {
  worldPass = activeHdr = configuredHdr = false;
  configuredSamples = 0;
  worldTargets = {};
  resolvedWorld = {};
  luminanceBloom = {};
  bloomResult = {};
  if (!keepExposure) {
    exposureIndex = 0;
    lastExposureMilliseconds = 0;
    exposure[0] = {};
    exposure[1] = {};
  }
}

HRESULT FDirectX11::CreatePostTarget(unsigned w, unsigned h, DXGI_FORMAT format,
                                      bool mips, PostTarget &out) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = w;
  desc.Height = h;
  desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
  if (mips) {
    for (unsigned dimension = std::max(w, h); dimension > 1; dimension >>= 1)
      ++desc.MipLevels;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
  }
  desc.Format = format;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  HRESULT hr = device->CreateTexture2D(&desc, nullptr,
      out.texture.Put(metrics, rp11::TextureEstimate(desc)));
  if (SUCCEEDED(hr))
    hr = device->CreateRenderTargetView(out.texture.Get(), nullptr, out.view.Put(metrics));
  if (SUCCEEDED(hr))
    hr = device->CreateShaderResourceView(out.texture.Get(), nullptr, out.resource.Put(metrics));
  return hr;
}

HRESULT FDirectX11::CreateWorldTargets(unsigned samples, bool hdr) {
  D3D11_TEXTURE2D_DESC colorDesc{}, depthDesc{};
  target->GetDesc(&colorDesc);
  depth->GetDesc(&depthDesc);
  if (hdr)
    colorDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
  if (samples > 1) {
    UINT colorQuality = 0, depthQuality = 0;
    if (FAILED(device->CheckMultisampleQualityLevels(colorDesc.Format, samples, &colorQuality)) ||
        FAILED(device->CheckMultisampleQualityLevels(depthDesc.Format, samples, &depthQuality)) ||
        !colorQuality || !depthQuality)
      return DXGI_ERROR_UNSUPPORTED;
  }

  WorldTargets pending;
  PostTarget resolved, reduced, glow, adapted[2];
  const bool needExposure = hdr && !exposure[0].texture;
  HRESULT hr = S_OK;
  if (samples > 1) {
    colorDesc.SampleDesc.Count = depthDesc.SampleDesc.Count = samples;
    colorDesc.BindFlags = D3D11_BIND_RENDER_TARGET;
    hr = device->CreateTexture2D(&colorDesc, nullptr,
        pending.color.Put(metrics, rp11::TextureEstimate(colorDesc)));
    if (SUCCEEDED(hr))
      hr = device->CreateRenderTargetView(pending.color.Get(), nullptr, pending.colorView.Put(metrics));
  }
  if (hdr || samples > 1) {
    if (hdr) {
      depthDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
      depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    }
    if (SUCCEEDED(hr))
      hr = device->CreateTexture2D(&depthDesc, nullptr,
          pending.depth.Put(metrics, rp11::TextureEstimate(depthDesc)));
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsv.ViewDimension = samples > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
    if (SUCCEEDED(hr))
      hr = device->CreateDepthStencilView(pending.depth.Get(), &dsv, pending.depthView.Put(metrics));
    if (hdr && SUCCEEDED(hr)) {
      D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
      srv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
      srv.ViewDimension = samples > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
      if (samples == 1)
        srv.Texture2D.MipLevels = 1;
      hr = device->CreateShaderResourceView(pending.depth.Get(), &srv, pending.depthResource.Put(metrics));
      if (SUCCEEDED(hr)) {
        srv.Format = DXGI_FORMAT_X24_TYPELESS_G8_UINT;
        device->CreateShaderResourceView(pending.depth.Get(), &srv, pending.stencilResource.Put(metrics));
      }
    }
  }
  if (hdr && SUCCEEDED(hr))
    hr = CreatePostTarget(colorDesc.Width, colorDesc.Height, colorDesc.Format, false, resolved);
  if (hdr && SUCCEEDED(hr))
    hr = CreatePostTarget(std::max(1u, colorDesc.Width / 4), std::max(1u, colorDesc.Height / 4),
                          colorDesc.Format, true, reduced);
  if (hdr && SUCCEEDED(hr))
    hr = CreatePostTarget(std::max(1u,colorDesc.Width/4), std::max(1u,colorDesc.Height/4),
                          colorDesc.Format, false, glow);
  if (needExposure && SUCCEEDED(hr))
    hr = CreatePostTarget(1, 1, DXGI_FORMAT_R16_FLOAT, false, adapted[0]);
  if (needExposure && SUCCEEDED(hr))
    hr = CreatePostTarget(1, 1, DXGI_FORMAT_R16_FLOAT, false, adapted[1]);
  if (FAILED(hr))
    return hr;

  worldTargets = std::move(pending);
  resolvedWorld = std::move(resolved);
  luminanceBloom = std::move(reduced);
  bloomResult = std::move(glow);
  if (needExposure) {
    const float identity[] = {1, 1, 1, 1};
    for (unsigned i = 0; i < 2; ++i) {
      exposure[i] = std::move(adapted[i]);
      context->ClearRenderTargetView(exposure[i].view.Get(), identity);
    }
  }
  return S_OK;
}

struct FDirectX11::ScopedWorldCapture {
  FDirectX11 &r;
  D3D11_VIEWPORT viewport;
  decltype(FDirectX11::render) render;
  decltype(FDirectX11::pipeline) pipeline;
  decltype(FDirectX11::stages) stages;
  decltype(FDirectX11::bound) bound;
  FRpMaterial material;
  float projection[16], world[16], view[16], world12[12], view12[12], texMatrices[8][16];

  explicit ScopedWorldCapture(FDirectX11 &owner)
      : r(owner), viewport(r.viewport), render(r.render), pipeline(r.pipeline),
        stages(r.stages), bound(r.bound), material(r.material) {
    std::memcpy(projection, r.projection, sizeof(projection));
    std::memcpy(world, r.world, sizeof(world));
    std::memcpy(view, r.view, sizeof(view));
    std::memcpy(world12, r.world12, sizeof(world12));
    std::memcpy(view12, r.view12, sizeof(view12));
    std::memcpy(texMatrices, r.texMatrices, sizeof(texMatrices));
  }

  ~ScopedWorldCapture() {
    r.cubeFaceTarget = nullptr;
    r.cubeFaceDepth = nullptr;
    r.shadowDepthTarget = nullptr;
    r.context->OMSetRenderTargets(0, nullptr, nullptr);
    r.viewport = viewport;
    r.render = render;
    r.pipeline = pipeline;
    r.stages = stages;
    for (unsigned i = 0; i < bound.size(); ++i)
      r.bound[i] = bound[i] && r.textures.count(bound[i]) ? bound[i] : nullptr;
    r.material = material;
    std::memcpy(r.projection, projection, sizeof(projection));
    std::memcpy(r.world, world, sizeof(world));
    std::memcpy(r.view, view, sizeof(view));
    std::memcpy(r.world12, world12, sizeof(world12));
    std::memcpy(r.view12, view12, sizeof(view12));
    std::memcpy(r.texMatrices, texMatrices, sizeof(texMatrices));
  }
};

bool DACOM_API FDirectX11::BakeWorldEnvironment(RpWorldCubeDraw draw, void *user,
                                                uint32_t encodedClear) {
  if (!device || !targetView || worldPass || cubeFaceTarget)
    return false;
  if (!draw) {
    systemSky = {};
    activeProbe = 0;
    localProbes.clear();
    return true;
  }
  WorldCube next;
  auto *timing = gpuTiming && gpuSceneOpen ? &gpuTiming->ring : nullptr;
  if (timing)
    timing->BeginWorldPass(rp11::gpu::WorldPass::SkyBake);
  const bool captured = CaptureWorldCube(next, 128, false, draw, user, encodedClear);
  if (timing)
    timing->EndWorldPass(rp11::gpu::WorldPass::SkyBake);
  if (!captured)
    return false;
  systemSky = std::move(next);
  return true;
}

void DACOM_API FDirectX11::SelectWorldProbe(uint32_t id, const float *center, float radius,
                                            float weight, RpWorldCubeDraw draw, void *user,
                                            uint32_t encodedClear) {
  if (!IsHdrWorld())
    return;
  activeProbe = 0;
  if (!id || !center || radius <= 0 || weight <= 0 || !draw)
    return;
  auto it = localProbes.find(id);
  if (it == localProbes.end()) {
    LocalProbe probe;
    auto *timing = gpuTiming && gpuSceneOpen ? &gpuTiming->ring : nullptr;
    if (timing)
      timing->BeginWorldPass(rp11::gpu::WorldPass::ProbeBake);
    const bool captured = CaptureWorldCube(probe.texture, 64, true, draw, user, encodedClear);
    if (timing)
      timing->EndWorldPass(rp11::gpu::WorldPass::ProbeBake);
    if (!captured)
      return;
    std::copy_n(center, 3, probe.center);
    probe.radius = radius;
    if (localProbes.size() == 6)
      localProbes.erase(localProbes.begin());
    localProbes.emplace(id, std::move(probe));
  }
  activeProbe = id;
  activeProbeWeight = std::min(weight, 1.f);
}

bool FDirectX11::CaptureWorldCube(WorldCube &next, unsigned extent, bool withDepth,
                                 RpWorldCubeDraw draw, void *user, uint32_t encodedClear) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = desc.Height = extent;
  desc.MipLevels = extent == 128 ? 8 : 7;
  desc.ArraySize = 6;
  desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE | D3D11_RESOURCE_MISC_GENERATE_MIPS;
  HRESULT hr = device->CreateTexture2D(&desc, nullptr,
      next.color.Put(metrics, rp11::TextureEstimate(desc)));
  if (FAILED(hr))
    return false;
  D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
  srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
  srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
  srv.TextureCube.MipLevels = desc.MipLevels;
  hr = device->CreateShaderResourceView(next.color.Get(), &srv, next.resource.Put(metrics));
  if (FAILED(hr))
    return false;

  rp11::OwnedResource<ID3D11Texture2D> captureDepth;
  rp11::OwnedResource<ID3D11DepthStencilView> captureDepthView;
  if (withDepth) {
    D3D11_TEXTURE2D_DESC depthDesc{};
    depthDesc.Width = depthDesc.Height = extent;
    depthDesc.MipLevels = depthDesc.ArraySize = depthDesc.SampleDesc.Count = 1;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    hr = device->CreateTexture2D(&depthDesc, nullptr,
        captureDepth.Put(metrics, rp11::TextureEstimate(depthDesc)));
    if (SUCCEEDED(hr))
      hr = device->CreateDepthStencilView(captureDepth.Get(), nullptr,
                                          captureDepthView.Put(metrics));
    if (FAILED(hr))
      return false;
  }

  ScopedWorldCapture state(*this);
  for (unsigned face = 0; face < 6 && SUCCEEDED(hr); ++face) {
    D3D11_RENDER_TARGET_VIEW_DESC rtv{};
    rtv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rtv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
    rtv.Texture2DArray.FirstArraySlice = face;
    rtv.Texture2DArray.ArraySize = 1;
    rp11::OwnedResource<ID3D11RenderTargetView> targetFace;
    hr = device->CreateRenderTargetView(next.color.Get(), &rtv, targetFace.Put(metrics));
    if (SUCCEEDED(hr)) {
      cubeFaceTarget = targetFace.Get();
      cubeFaceDepth = captureDepthView.Get();
      viewport = {0, 0, float(extent), float(extent), 0, 1};
      pipeline[8] = encodedClear;
      ClearBuffers(withDepth ? 3 : 1, nullptr);
      draw(user, face, extent);
      cubeFaceTarget = nullptr;
      context->OMSetRenderTargets(0, nullptr, nullptr);
    }
  }
  if (FAILED(hr))
    return false;
  // The sRGB view filters linear radiance into the roughness mip chain.
  context->GenerateMips(next.resource.Get());
  return true;
}

void DACOM_API FDirectX11::SetWorldCamera(const float *orientation, const float *position) {
  if (!orientation || !position)
    return;
  for (unsigned i = 0; i < 3; ++i) {
    worldCamera[i][0] = orientation[i*3];
    worldCamera[i][1] = orientation[i*3+1];
    worldCamera[i][2] = -orientation[i*3+2];
    worldCamera[i][3] = position[i];
  }
}

HRESULT FDirectX11::CreateSunShadowTargets(unsigned extent) {
  SunShadowTargets next;
  D3D11_TEXTURE2D_DESC texture{};
  texture.Width = texture.Height = extent;
  texture.MipLevels = 1;
  texture.ArraySize = 3;
  texture.Format = DXGI_FORMAT_R32_TYPELESS;
  texture.SampleDesc.Count = 1;
  texture.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
  HRESULT hr = device->CreateTexture2D(&texture, nullptr,
      next.texture.Put(metrics, rp11::TextureEstimate(texture)));
  if (FAILED(hr))
    return hr;
  D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
  srv.Format = DXGI_FORMAT_R32_FLOAT;
  srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
  srv.Texture2DArray.MipLevels = 1;
  srv.Texture2DArray.ArraySize = 3;
  hr = device->CreateShaderResourceView(next.texture.Get(), &srv, next.resource.Put(metrics));
  for (unsigned i = 0; i < 3 && SUCCEEDED(hr); ++i) {
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DXGI_FORMAT_D32_FLOAT;
    dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
    dsv.Texture2DArray.FirstArraySlice = i;
    dsv.Texture2DArray.ArraySize = 1;
    hr = device->CreateDepthStencilView(next.texture.Get(), &dsv, next.depth[i].Put(metrics));
  }
  if (SUCCEEDED(hr) && !shadowSampler) {
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    std::fill(std::begin(sampler.BorderColor), std::end(sampler.BorderColor), 1.f);
    sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    hr = device->CreateSamplerState(&sampler, shadowSampler.Put(metrics));
  }
  if (FAILED(hr))
    return hr;
  next.extent = extent;
  sunTargets = std::move(next);
  return S_OK;
}

bool DACOM_API FDirectX11::BakeSunShadows(const float *center, const float *sun,
                                         unsigned quality, float distance,
                                         RpSunShadowDraw draw, void *user) {
  if (!IsHdrWorld() || !center || !sun || !draw)
    return false;
  if (!quality) {
    shadowsReady = false;
    sunTargets = {};
    return false;
  }
  if (shadowsReady)
    return true;
  const unsigned extent = 256u << std::clamp(quality, 1u, 3u);
  if (sunTargets.extent != extent) {
    const HRESULT hr = CreateSunShadowTargets(extent);
    if (FAILED(hr)) {
      Log("sun shadow allocation failed", hr);
      return false;
    }
  }
  using Vector = std::array<float, 3>;
  const auto dot = [](const Vector &a, const Vector &b) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
  };
  const auto cross = [](const Vector &a, const Vector &b) -> Vector {
    return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
  };
  Vector towardSun{sun[0]-center[0], sun[1]-center[1], sun[2]-center[2]};
  const float length = std::sqrt(dot(towardSun, towardSun));
  if (!(length > 1.f))
    return false;
  for (auto &v : towardSun)
    v /= length;
  Vector right = cross(std::abs(towardSun[1]) < 0.98f ? Vector{0,1,0} : Vector{0,0,1}, towardSun);
  const float rightLength = std::sqrt(dot(right, right));
  for (auto &v : right)
    v /= rightLength;
  const auto up = cross(towardSun, right);
  const Vector focus{center[0], center[1], center[2]};
  std::copy(focus.begin(), focus.end(), shadowCenter);
  std::copy(towardSun.begin(), towardSun.end(), shadowDirection);

  ScopedWorldCapture state(*this);
  ID3D11ShaderResourceView *unbound = nullptr;
  context->PSSetShaderResources(7, 1, &unbound);
  auto *timing = gpuTiming && gpuSceneOpen ? &gpuTiming->ring : nullptr;
  if (timing)
    timing->BeginWorldPass(rp11::gpu::WorldPass::SunShadows);
  const float fractions[] = {0.01f, 0.1f, 1.f};
  for (unsigned i = 0; i < 3; ++i) {
    auto &cascade = sunCascades[i];
    cascade.radius = std::clamp(distance, 1500.f, 12000.f) * fractions[i];
    cascade.depth = 6.f * cascade.radius;
    cascade.extent = extent;
    const float worldTexel = 2.f * cascade.radius / extent;
    const auto snapOffset = [worldTexel](float value) {
      return std::round(value / worldTexel) * worldTexel - value;
    };
    // The near map follows the ship. Snapping it to the world grid moves
    // texels across a translating hull even when its pose is steady.
    const float x = i == 0 ? 0.f : snapOffset(dot(focus, right));
    const float y = i == 0 ? 0.f : snapOffset(dot(focus, up));
    for (unsigned axis = 0; axis < 3; ++axis) {
      cascade.center[axis] = focus[axis] + x*right[axis] + y*up[axis];
      cascade.position[axis] = cascade.center[axis] + 0.5f*cascade.depth*towardSun[axis];
      cascade.orientation[3*axis] = right[axis];
      cascade.orientation[3*axis+1] = up[axis];
      cascade.orientation[3*axis+2] = towardSun[axis];
    }
    viewport = {0, 0, float(extent), float(extent), 0, 1};
    shadowDepthTarget = sunTargets.depth[i].Get();
    context->ClearDepthStencilView(shadowDepthTarget, D3D11_CLEAR_DEPTH, 1.f, 0);
    const float radius = cascade.radius;
    SetOrtho(-radius, radius, -radius, radius, 0.f, cascade.depth);
    // The legacy orthographic helper doubles the Z scale. These depth maps
    // use the same [0, 1] range for rendering and receiver comparison.
    projection[10] = 1.f / cascade.depth;
    draw(user, cascade);
    shadowDepthTarget = nullptr;
    context->OMSetRenderTargets(0, nullptr, nullptr);
  }
  if (timing)
    timing->EndWorldPass(rp11::gpu::WorldPass::SunShadows);
  shadowsReady = true;
  return true;
}

namespace {

// Keep this key in sync with tools/precompile_nebula.py. Loose shader edits
// change the key and retain the development compiler path.
std::filesystem::path NebulaShaderCachePath(const std::filesystem::path& root, const wchar_t* source,
                                           const char* entry, const char* profile, unsigned flags) {
  uint64_t hash = 1469598103934665603ull;
  const auto add = [&](unsigned char byte) { hash = (hash ^ byte) * 1099511628211ull; };
  const std::string settings = std::string(entry) + "|" + profile + "|" + std::to_string(flags);
  for (unsigned char byte : settings)
    add(byte);
  const auto addFile = [&](const wchar_t* file) {
    add(0);
    std::ifstream input(root / file, std::ios::binary);
    char byte;
    while (input.get(byte))
      add(static_cast<unsigned char>(byte));
    return input.eof();
  };
  if (!addFile(source) || (flags && !addFile(L"common.hlsli")) ||
      (std::strcmp(entry, "PSRaymarch") == 0 && !addFile(L"nebula_volume.hlsli")))
    return {};
  std::ostringstream name;
  name << entry << '-' << std::hex << hash << ".cso";
  return root / "nebula" / "precompiled" / name.str();
}

} // namespace

void DACOM_API FDirectX11::ConfigureTransientLights(bool combat, bool transit) {
  combatLighting = combat;
  transitLighting = transit;
  for (auto& entry : transientLights)
    if (entry.light.source == RpTransientLightSource::Combat ? !combat : !transit)
      entry.left = 0.f;
}

void DACOM_API FDirectX11::OfferTransientLight(const FRpTransientLight* light) {
  if (!light || !(light->range > 0.f) || !(light->seconds > 0.f) ||
      (light->source == RpTransientLightSource::Combat ? !combatLighting : !transitLighting))
    return;
  const auto priority = [](const FRpTransientLight& candidate, float time) {
    return time * candidate.range *
        std::max({candidate.color[0], candidate.color[1], candidate.color[2]});
  };
  TransientLight* replace = &transientLights.front();
  float weakest = priority(replace->light, replace->left);
  for (auto& entry : transientLights) {
    const auto& old = entry.light;
    const float dx = old.position[0] - light->position[0];
    const float dy = old.position[1] - light->position[1];
    const float dz = old.position[2] - light->position[2];
    const float merge = .20f * std::min(old.range, light->range);
    if (entry.left > 0.f && old.source == light->source &&
        dx*dx + dy*dy + dz*dz <= merge*merge) {
      entry.left = std::max(entry.left, light->seconds);
      entry.light.seconds = std::max(old.seconds, light->seconds);
      entry.light.range = std::max(old.range, light->range);
      for (unsigned channel = 0; channel < 3; ++channel)
        entry.light.color[channel] = std::max(old.color[channel], light->color[channel]);
      return;
    }
    const float value = priority(old, entry.left);
    if (value < weakest) {
      replace = &entry;
      weakest = value;
    }
  }
  if (priority(*light, light->seconds) > weakest)
    *replace = {*light, light->seconds};
}

void DACOM_API FDirectX11::TickTransientLights(float elapsed) {
  for (auto& entry : transientLights)
    entry.left = std::max(0.f, entry.left - elapsed);
}

void DACOM_API FDirectX11::ClearTransientLights() {
  transientLights = {};
  selectedFlashes = {};
}

void DACOM_API FDirectX11::SelectTransientLights(const float* position, float radius) {
  selectedFlashes = {};
  if (!position || !IsHdrWorld())
    return;
  std::array<float, 4> contribution{};
  for (const auto& entry : transientLights) {
    const auto& light = entry.light;
    if (!(entry.left > 0.f))
      continue;
    const float dx = light.position[0] - position[0];
    const float dy = light.position[1] - position[1];
    const float dz = light.position[2] - position[2];
    const float d = std::max(0.f, std::sqrt(dx*dx+dy*dy+dz*dz) - radius);
    if (d >= light.range)
      continue;
    const float value = (1.f - d / light.range) *
        std::max({light.color[0], light.color[1], light.color[2]}) * entry.left / light.seconds;
    for (unsigned i = 0; i < selectedFlashes.size(); ++i) {
      if (value <= contribution[i])
        continue;
      std::move_backward(contribution.begin()+i, contribution.end()-1, contribution.end());
      std::move_backward(selectedFlashes.begin()+i, selectedFlashes.end()-1, selectedFlashes.end());
      contribution[i] = value;
      selectedFlashes[i] = &entry;
      break;
    }
  }
}

void DACOM_API FDirectX11::ConfigurePlanetGraphics(bool atmosphere, bool gasBands) {
  useAtmosphere = atmosphere;
  useGasBands = gasBands;
}

void DACOM_API FDirectX11::SetAtmosphereLayer(float shellHeight) {
  atmosphereLayer = nullptr;
  if (!IsHdrWorld() || !useAtmosphere || !(shellHeight > 0.f))
    return;
  // Quantized scale height keeps the table cache bounded across whole universes.
  const auto key = unsigned(std::clamp(shellHeight * 128.f, 1.f, 32.f) + .5f);
  if (const auto found = atmosphereLuts.find(key); found != atmosphereLuts.end()) {
    atmosphereLayer = found->second.view.Get();
    return;
  }
  constexpr unsigned extent = 32;
  constexpr unsigned intervals = 24;
  const float shell = float(key) / 128.f;
  const float densityHeight = shell / 6.f;
  std::array<float, extent * extent> texels{};
  for (unsigned x = 0; x < extent; ++x) {
    const float viewMu = float(x) / (extent - 1);
    const float limit = std::sqrt(viewMu * viewMu + shell * (2.f + shell)) - viewMu;
    const float step = limit / intervals;
    float optical = 0.f;
    for (unsigned i = 0; i < intervals; ++i) {
      const float along = (i + .5f) * step;
      const float h = std::sqrt(1.f + along * (along + 2.f * viewMu)) - 1.f;
      optical += step * std::exp(-h / densityHeight);
    }
    for (unsigned y = 0; y < extent; ++y) {
      const float sunMu = 2.f * y / (extent - 1) - 1.f;
      const float transition = std::clamp((sunMu + 0.17f) / 0.63f, 0.f, 1.f);
      const float day = transition * transition * (3.f - 2.f * transition);
      texels[y * extent + x] = (1.f - std::exp(-optical * 6.f)) * (.06f + .94f * day);
    }
  }
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = extent;
  desc.Height = extent;
  desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
  desc.Format = DXGI_FORMAT_R32_FLOAT;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  const D3D11_SUBRESOURCE_DATA initial{texels.data(), extent * sizeof(float), 0};
  PlanetAtmosphereLut lut;
  HRESULT hr = device->CreateTexture2D(&desc, &initial, lut.texture.Put(metrics, sizeof(texels)));
  if (SUCCEEDED(hr))
    hr = device->CreateShaderResourceView(lut.texture.Get(), nullptr, lut.view.Put(metrics));
  if (SUCCEEDED(hr))
    atmosphereLayer = atmosphereLuts.emplace(key, std::move(lut)).first->second.view.Get();
}

HRESULT FDirectX11::InitializeNebulaShaders(bool oneCachedStage) {
  if (nebula.shaderFailed || (oneCachedStage && !nebula.lazyShadersAvailable))
    return E_FAIL;
  constexpr unsigned programs = 5;
  constexpr unsigned stages = programs + 1;
  if (nebula.shaderStage == stages)
    return S_OK;
  playtest::SlowScope timing("rp11_nebula_shader_stage");
  const std::filesystem::path root = L"..\\DATA_EXTRA\\SHADERS";
  struct Program {
    const wchar_t* file;
    const char* entry;
    unsigned flags;
  };
  constexpr unsigned legacy = D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY;
  constexpr Program shaders[] = {
    {L"nebula_passes.hlsl", "Fullscreen", 0},
    {L"nebula_passes.hlsl", "ResolveNearest", 0},
    {L"nebula_passes.hlsl", "RestoreColor", 0},
    {L"nebula_volume.hlsl", "PSRaymarch", legacy},
    {L"nebula_composite.hlsl", "PSComposite", legacy},
  };
  rp11::OwnedResource<ID3D11PixelShader>* pixels[]{
    &nebula.depthPs, &nebula.restoreColorPs, &nebula.marchPs, &nebula.compositePs,
  };
  const auto createProgram = [&](unsigned index) {
    const auto& program = shaders[index];
    const char* profile = index ? "ps_5_0" : "vs_5_0";
    const auto create = [&](ID3DBlob* bytes) {
      if (index)
        return device->CreatePixelShader(bytes->GetBufferPointer(), bytes->GetBufferSize(),
                                         nullptr, pixels[index - 1]->Put(metrics));
      return device->CreateVertexShader(bytes->GetBufferPointer(), bytes->GetBufferSize(),
                                        nullptr, nebula.vs.Put(metrics));
    };
    const auto cached = NebulaShaderCachePath(root, program.file, program.entry, profile, program.flags);
    ComPtr<ID3DBlob> bytes;
    if (!cached.empty() && SUCCEEDED(D3DReadFileToBlob(cached.c_str(), &bytes))) {
      if (SUCCEEDED(create(bytes.Get())))
        return S_OK;
      bytes.Reset();
    }
    // Loose shader edits keep their original, on-demand fallback. Do not run
    // the source compiler as background work in a Classic flight frame.
    if (oneCachedStage)
      return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    ComPtr<ID3DBlob> error;
    ++metrics.compiles;
    const auto path = root / program.file;
    const auto hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
        program.entry, profile, program.flags, 0, &bytes, &error);
    if (FAILED(hr)) {
      if (error)
        Log(static_cast<const char*>(error->GetBufferPointer()), hr);
      return hr;
    }
    return create(bytes.Get());
  };
  do {
    const auto stage = nebula.shaderStage;
    const auto hr = stage < programs ? createProgram(stage) : InitializeNebulaShaderStates();
    if (FAILED(hr)) {
      if (oneCachedStage)
        nebula.lazyShadersAvailable = false;
      else
        nebula.shaderFailed = true;
      return hr;
    }
    ++nebula.shaderStage;
  } while (!oneCachedStage && nebula.shaderStage < stages);
  return oneCachedStage ? S_FALSE : S_OK;
}

HRESULT FDirectX11::InitializeNebulaShaderStates() {
  D3D11_BUFFER_DESC constants{};
  constants.ByteWidth = sizeof(FRpNebulaDraw::march);
  constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
  HRESULT hr = device->CreateBuffer(&constants, nullptr, nebula.marchConstants.Put(metrics, constants.ByteWidth));
  constants.ByteWidth = sizeof(FRpNebulaDraw::composite);
  if (SUCCEEDED(hr))
    hr = device->CreateBuffer(&constants, nullptr, nebula.compositeConstants.Put(metrics, constants.ByteWidth));
  const auto sampler = [&](D3D11_FILTER filter, D3D11_TEXTURE_ADDRESS_MODE address,
                            rp11::OwnedResource<ID3D11SamplerState>& output) {
    D3D11_SAMPLER_DESC desc{};
    desc.Filter = filter;
    desc.AddressU = desc.AddressV = desc.AddressW = address;
    desc.MaxLOD = 0;
    return device->CreateSamplerState(&desc, output.Put(metrics));
  };
  if (SUCCEEDED(hr))
    hr = sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_CLAMP, nebula.point);
  if (SUCCEEDED(hr))
    hr = sampler(D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT, D3D11_TEXTURE_ADDRESS_WRAP, nebula.wrap);
  if (SUCCEEDED(hr))
    hr = sampler(D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT, D3D11_TEXTURE_ADDRESS_CLAMP, nebula.clamp);
  D3D11_RASTERIZER_DESC raster{};
  raster.FillMode = D3D11_FILL_SOLID;
  raster.CullMode = D3D11_CULL_NONE;
  raster.DepthClipEnable = TRUE;
  raster.ScissorEnable = TRUE;
  if (SUCCEEDED(hr))
    hr = device->CreateRasterizerState(&raster, nebula.scissor.Put(metrics));
  return hr;
}

bool DACOM_API FDirectX11::UploadNebulaNoise(unsigned extent, const std::uint32_t* bgra) {
  if (!device || !bgra || extent == 0 || extent > 128 || FAILED(InitializeNebulaShaders()))
    return false;
  if (nebula.noiseView)
    return true;
  D3D11_TEXTURE3D_DESC desc{};
  desc.Width = desc.Height = desc.Depth = extent;
  desc.MipLevels = 1;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  // The M13 builder packed D3D9 A8R8G8B8 texels. Swizzle the immutable table once.
  std::vector<std::uint32_t> rgba(size_t(extent) * extent * extent);
  std::transform(bgra, bgra + rgba.size(), rgba.begin(), [](std::uint32_t value) {
    return (value & 0xff00ff00u) | ((value & 0x000000ffu) << 16) | ((value & 0x00ff0000u) >> 16);
  });
  const D3D11_SUBRESOURCE_DATA initial{rgba.data(), extent * 4, extent * extent * 4};
  auto hr = device->CreateTexture3D(&desc, &initial, nebula.noise.Put(metrics, rgba.size() * 4));
  if (SUCCEEDED(hr))
    hr = device->CreateShaderResourceView(nebula.noise.Get(), nullptr, nebula.noiseView.Put(metrics));
  return SUCCEEDED(hr);
}

bool DACOM_API FDirectX11::GetNebulaSurface(float scale, FRpNebulaSurface* surface) {
  if (!surface || !IsHdrWorld() || !worldTargets.depthResource)
    return false;
  D3D11_TEXTURE2D_DESC desc{};
  worldTargets.depth->GetDesc(&desc);
  if (!nebula.noiseView) {
    *surface = {desc.Width, desc.Height, 0, 0};
    return false;
  }
  if (!PrepareNebulaTargets(desc.Width, desc.Height, desc.SampleDesc.Count, scale))
    return false;
  *surface = {desc.Width, desc.Height, nebula.lowWidth, nebula.lowHeight};
  return true;
}

bool FDirectX11::PrepareNebulaTargets(unsigned width, unsigned height, unsigned samples, float scale) {
  const auto lowW = std::max(1u, unsigned(float(width) * scale));
  const auto lowH = std::max(1u, unsigned(float(height) * scale));
  if (nebula.width != width || nebula.height != height || !nebula.composited.texture) {
    PostTarget composited, depthResolve;
    HRESULT hr = CreatePostTarget(width, height, DXGI_FORMAT_R16G16B16A16_FLOAT, false, composited);
    if (SUCCEEDED(hr) && samples > 1)
      hr = CreatePostTarget(width, height, DXGI_FORMAT_R32_FLOAT, false, depthResolve);
    if (FAILED(hr))
      return false;
    nebula.composited = std::move(composited);
    nebula.resolvedDepth = std::move(depthResolve);
    nebula.width = width;
    nebula.height = height;
  }
  if (samples > 1 && !nebula.resolvedDepth.texture &&
      FAILED(CreatePostTarget(width, height, DXGI_FORMAT_R32_FLOAT, false, nebula.resolvedDepth)))
    return false;
  if (nebula.lowWidth != lowW || nebula.lowHeight != lowH || !nebula.volume.texture) {
    PostTarget low;
    if (FAILED(CreatePostTarget(lowW, lowH, DXGI_FORMAT_R16G16B16A16_FLOAT, false, low)))
      return false;
    nebula.volume = std::move(low);
    nebula.effectDepth = {};
    nebula.effectOptical = {};
    nebula.effectRadiance = {};
    nebula.profileCapacity = 0;
    nebula.radianceCapacity = 0;
    nebula.lowWidth = lowW;
    nebula.lowHeight = lowH;
  }
  return true;
}

bool FDirectX11::CreateNebulaWarmupTargets(unsigned samples) {
  auto& warm = nebula.warmup;
  WorldTargets pending;
  PostTarget input;
  if (FAILED(CreatePostTarget(4, 4, DXGI_FORMAT_R16G16B16A16_FLOAT, false, input)))
    return false;

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = desc.Height = 4;
  desc.MipLevels = desc.ArraySize = 1;
  desc.SampleDesc.Count = samples;
  desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
  desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
  auto hr = device->CreateTexture2D(&desc, nullptr,
      pending.depth.Put(metrics, rp11::TextureEstimate(desc)));
  D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
  dsv.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
  dsv.ViewDimension = samples > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
  if (SUCCEEDED(hr))
    hr = device->CreateDepthStencilView(pending.depth.Get(), &dsv, pending.depthView.Put(metrics));
  D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
  srv.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
  srv.ViewDimension = samples > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
  if (samples == 1)
    srv.Texture2D.MipLevels = 1;
  if (SUCCEEDED(hr))
    hr = device->CreateShaderResourceView(pending.depth.Get(), &srv, pending.depthResource.Put(metrics));
  srv.Format = DXGI_FORMAT_X24_TYPELESS_G8_UINT;
  if (SUCCEEDED(hr))
    hr = device->CreateShaderResourceView(pending.depth.Get(), &srv, pending.stencilResource.Put(metrics));
  if (samples > 1 && SUCCEEDED(hr)) {
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    hr = device->CreateTexture2D(&desc, nullptr, pending.color.Put(metrics, rp11::TextureEstimate(desc)));
    if (SUCCEEDED(hr))
      hr = device->CreateRenderTargetView(pending.color.Get(), nullptr, pending.colorView.Put(metrics));
  }
  if (FAILED(hr))
    return false;
  warm.world = std::move(pending);
  warm.input = std::move(input);
  return true;
}

void DACOM_API FDirectX11::PrewarmNebula(unsigned extent, const std::uint32_t* bgra,
                                        float scale, unsigned samples, bool duringEntry) {
  if (!target || worldPass || pairedCapture.phase != CapturePhase::Idle)
    return;
  if (!nebula.noiseView) {
    // Give Classic one stage per frame, including the texture upload.
    const auto hr = InitializeNebulaShaders(!duringEntry);
    if (hr != S_OK)
      return;
    playtest::SlowScope timing("rp11_nebula_prewarm_upload");
    if (!UploadNebulaNoise(extent, bgra) || !duringEntry)
      return;
  }
  auto& warm = nebula.warmup;
  D3D11_TEXTURE2D_DESC targetDesc{};
  target->GetDesc(&targetDesc);
  if (warm.width != targetDesc.Width || warm.height != targetDesc.Height ||
      warm.samples != samples || warm.scale != scale) {
    warm = {};
    warm.width = targetDesc.Width;
    warm.height = targetDesc.Height;
    warm.samples = samples;
    warm.scale = scale;
  }
  constexpr unsigned programCount = 4;
  if (warm.step > programCount)
    return;
  if (warm.step == 0) {
    playtest::SlowScope timing("rp11_nebula_prewarm_targets");
    // Two profiles cover the overlap of the Badlands and its neighbouring volume.
    constexpr unsigned initialProfiles = 2;
    if (!PrepareNebulaTargets(warm.width, warm.height, samples, scale) ||
        !PrepareNebulaEffectProfiles(initialProfiles) || !CreateNebulaWarmupTargets(samples)) {
      warm.step = programCount + 1;
      return;
    }
    ++warm.step;
    if (!duringEntry)
      return;
  }

  playtest::SlowScope timing("rp11_nebula_prewarm_draw");
  ComPtr<ID3DDeviceContextState> previous;
  context1->SwapDeviceContextState(auxiliaryState.Get(), &previous);
  context->ClearState();
  const D3D11_VIEWPORT pixel{0, 0, 1, 1, 0, 1};
  const D3D11_RECT clip{0, 0, 1, 1};
  context->RSSetViewports(1, &pixel);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context->VSSetShader(nebula.vs.Get(), nullptr, 0);
  const float clear[4]{0, 0, 0, 1};
  if (warm.step == 1) {
    context->ClearDepthStencilView(warm.world.depthView.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0);
    context->ClearRenderTargetView(warm.input.view.Get(), clear);
  }
  const auto draw = [&](ID3D11PixelShader* shader, unsigned count, ID3D11RenderTargetView* const* outputs) {
    context->OMSetRenderTargets(count, outputs, nullptr);
    context->PSSetShader(shader, nullptr, 0);
    context->Draw(3, 0);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    ID3D11ShaderResourceView* none[6]{};
    context->PSSetShaderResources(0, 6, none);
  };
  const auto mainDepth = samples > 1 ? nebula.resolvedDepth.resource.Get() : warm.world.depthResource.Get();
  do {
    switch (warm.step) {
    case 1:
      if (samples > 1) {
        context->PSSetShaderResources(0, 1, warm.world.depthResource.GetAddressOf());
        draw(nebula.depthPs.Get(), 1, nebula.resolvedDepth.view.GetAddressOf());
      }
      break;
    case 2: {
      FRpNebulaDraw constants{};
      // March one pixel through a unit sphere so the prewarm covers the same
      // sampling and noise paths as a visible frame.
      const auto set = [&](unsigned reg, const std::array<float, 4>& value) {
        std::copy(value.begin(), value.end(), constants.march.begin() + 4 * reg);
      };
      set(1, {0.f, 0.f, 1.f, 1.f});       // viewport
      set(2, {1.f, 1.f, 0.f, 0.f});       // inverse projection
      set(3, {1.f, 0.f, 0.f, 0.f});       // view and unit zone axes
      set(4, {0.f, 1.f, 0.f, 0.f});
      set(5, {0.f, 0.f, 1.f, 0.f});
      set(7, {1.f, 0.f, 0.f, 0.f});
      set(8, {0.f, 1.f, 0.f, 0.f});
      set(9, {0.f, 0.f, 1.f, 0.f});
      set(10, {2.f, 1.f, 1.f, 0.f});      // march cap and sample count
      set(11, {.1f, .1f, 0.f, 0.f});      // extinction
      set(13, {0.f, 0.f, 0.f, 1.f});      // base noise scale
      set(36, {1.f, 1.f, 1.f, 0.f});      // reduced target
      set(78, {1.f, 0.f, 0.f, 0.f});      // strength
      set(79, {1.f, 0.f, 16.f, 0.f});     // sample budget
      set(88, {1.f, 0.f, 2.f, 0.f});      // shell profile
      set(89, {1.f, 1.f, 0.f, 1.f});      // halo bound
      set(103, {1.f, .5f, 2.f, 1.f});     // anchored spacing and close dust
      context->UpdateSubresource(nebula.marchConstants.Get(), 0, nullptr, constants.march.data(), 0, 0);
      context->PSSetConstantBuffers(0, 1, nebula.marchConstants.GetAddressOf());
      ID3D11SamplerState* samplers[]{nebula.point.Get(), nebula.wrap.Get()};
      context->PSSetSamplers(0, 2, samplers);
      ID3D11ShaderResourceView* resources[]{mainDepth, nebula.noiseView.Get()};
      context->PSSetShaderResources(0, 2, resources);
      ID3D11RenderTargetView* outputs[]{nebula.volume.view.Get(), nebula.effectDepth.slices[0].Get(),
                                       nebula.effectOptical.slices[0].Get()};
      context->RSSetState(nebula.scissor.Get());
      context->RSSetScissorRects(1, &clip);
      draw(nebula.marchPs.Get(), 3, outputs);
      context->RSSetState(nullptr);
      break;
    }
    case 3: {
      decltype(FRpNebulaDraw::composite) constants{};
      constants[1] = constants[2] = 1;
      constants[4] = float(nebula.lowWidth);
      constants[5] = float(nebula.lowHeight);
      constants[6] = 1.f / constants[4];
      constants[7] = 1.f / constants[5];
      constants[10] = .1f;
      constants[12] = 1;
      constants[14] = 4;
      constants[15] = samples > 1 ? 2.f : 1.f;
      constants[23] = 1.f;
      context->UpdateSubresource(nebula.compositeConstants.Get(), 0, nullptr, constants.data(), 0, 0);
      context->PSSetConstantBuffers(0, 1, nebula.compositeConstants.GetAddressOf());
      ID3D11SamplerState* samplers[]{nebula.point.Get(), nebula.clamp.Get()};
      context->PSSetSamplers(0, 2, samplers);
      ID3D11ShaderResourceView* resources[]{mainDepth, nebula.volume.resource.Get(), warm.input.resource.Get(),
          samples == 1 ? warm.world.stencilResource.Get() : nullptr,
          samples > 1 ? warm.world.stencilResource.Get() : nullptr,
          samples > 1 ? warm.world.depthResource.Get() : nullptr};
      context->PSSetShaderResources(0, 6, resources);
      draw(nebula.compositePs.Get(), 1, nebula.composited.view.GetAddressOf());
      if (samples > 1) {
        context->PSSetShaderResources(0, 6, resources);
        draw(nebula.compositePs.Get(), 1, warm.world.colorView.GetAddressOf());
      }
      break;
    }
    case 4:
      if (samples > 1) {
        context->PSSetShaderResources(0, 1, nebula.composited.resource.GetAddressOf());
        draw(nebula.restoreColorPs.Get(), 1, warm.world.colorView.GetAddressOf());
      }
      break;
    }
    ++warm.step;
  } while (duringEntry && warm.step <= programCount);
  context->ClearState();
  context1->SwapDeviceContextState(previous.Get(), nullptr);
  if (warm.step > programCount) {
    warm.world = {};
    warm.input = {};
  }
}

bool DACOM_API FDirectX11::QueueNebula(const FRpNebulaDraw* draw) {
  if (!IsHdrWorld() || !draw || nebula.count >= nebula.pending.size())
    return false;
  nebula.pending[nebula.count++] = *draw;
  return true;
}

bool FDirectX11::PrepareNebulaEffectProfiles(unsigned layers, bool fadingAsteroids) {
  const auto create = [&](DXGI_FORMAT format, NebulaResources::EffectProfile& profile) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = nebula.lowWidth;
    desc.Height = nebula.lowHeight;
    desc.ArraySize = layers;
    desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = format;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    auto hr = device->CreateTexture2D(&desc, nullptr,
        profile.texture.Put(metrics, rp11::TextureEstimate(desc)));
    D3D11_SHADER_RESOURCE_VIEW_DESC resource{};
    resource.Format = format;
    resource.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
    resource.Texture2DArray.MipLevels = 1;
    resource.Texture2DArray.ArraySize = layers;
    if (SUCCEEDED(hr))
      hr = device->CreateShaderResourceView(profile.texture.Get(), &resource, profile.resource.Put(metrics));
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    view.Format = format;
    view.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
    view.Texture2DArray.ArraySize = 1;
    for (unsigned slice = 0; SUCCEEDED(hr) && slice < layers; ++slice) {
      view.Texture2DArray.FirstArraySlice = slice;
      hr = device->CreateRenderTargetView(profile.texture.Get(), &view, profile.slices[slice].Put(metrics));
    }
    return SUCCEEDED(hr);
  };
  if (nebula.profileCapacity < layers) {
    NebulaResources::EffectProfile depths, optical;
    if (!create(DXGI_FORMAT_R32G32_FLOAT, depths) ||
        !create(DXGI_FORMAT_R16G16B16A16_FLOAT, optical))
      return false;
    nebula.effectDepth = std::move(depths);
    nebula.effectOptical = std::move(optical);
    nebula.profileCapacity = layers;
  }
  if (fadingAsteroids && nebula.radianceCapacity < layers) {
    NebulaResources::EffectProfile radiance;
    if (!create(DXGI_FORMAT_R16G16B16A16_FLOAT, radiance))
      return false;
    nebula.effectRadiance = std::move(radiance);
    nebula.radianceCapacity = layers;
  }
  return true;
}

bool DACOM_API FDirectX11::BeginNebulaEffects(bool fadingAsteroids) {
  nebula.effectsPhase = IsHdrWorld();
  if (!nebula.effectsPhase || !nebula.count || !PrepareNebulaEffectProfiles(nebula.count))
    return false;
  nebula.fadingAsteroidEffects = fadingAsteroids &&
      PrepareNebulaEffectProfiles(nebula.count, true);
  nebula.effectLayers = nebula.count;
  ResolveWorldColor(false);
  CompositeNebulae();
  return true;
}

void DACOM_API FDirectX11::EndNebulaEffects() {
  nebula.effectsPhase = false;
  if (!nebula.effectLayers)
    return;
  nebula.effectLayers = 0;
  nebula.fadingAsteroidEffects = false;
  ID3D11ShaderResourceView* empty[3]{};
  context->PSSetShaderResources(10, 3, empty);
}

void DACOM_API FDirectX11::TrackNebulaAsteroids() {
  nebula.trackAsteroids = IsHdrWorld() && bool(worldTargets.stencilResource);
}

void DACOM_API FDirectX11::SetUnfoggedAsteroids(bool unfogged) {
  nebula.unfoggedAsteroids = unfogged;
}

void FDirectX11::CompositeNebulae() {
  if (nebula.count == 0)
    return;
  using WorldPass = rp11::gpu::WorldPass;
  auto* timing = gpuTiming && gpuSceneOpen ? &gpuTiming->ring : nullptr;
  ComPtr<ID3DDeviceContextState> previous;
  context1->SwapDeviceContextState(auxiliaryState.Get(), &previous);
  context->ClearState();
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context->VSSetShader(nebula.vs.Get(), nullptr, 0);
  const auto draw = [&](ID3D11RenderTargetView* output, ID3D11PixelShader* shader,
                         unsigned w, unsigned h, ID3D11ShaderResourceView** resources,
                         ID3D11RenderTargetView* effectDepth = nullptr,
                         ID3D11RenderTargetView* optical = nullptr) {
    const D3D11_VIEWPORT view{0, 0, float(w), float(h), 0, 1};
    context->RSSetViewports(1, &view);
    ID3D11RenderTargetView* targets[]{output, effectDepth, optical};
    context->OMSetRenderTargets(effectDepth ? 3 : 1, targets, nullptr);
    context->PSSetShader(shader, nullptr, 0);
    context->PSSetShaderResources(0, 3, resources);
    context->Draw(3, 0);
    ++metrics.draws;
    ++metrics.primitives;
    ID3D11ShaderResourceView* empty[3]{};
    context->PSSetShaderResources(0, 3, empty);
    context->OMSetRenderTargets(0, nullptr, nullptr);
  };
  ID3D11ShaderResourceView* depthSource = worldTargets.depthResource.Get();
  D3D11_TEXTURE2D_DESC depthDesc{};
  worldTargets.depth->GetDesc(&depthDesc);
  const bool restoreColor = nebula.effectLayers && worldTargets.color;
  // A single composite can write the final per-pixel colour straight to the MSAA samples.
  // With multiple volumes the intermediate colour is still an input to the next composite.
  const bool compositeToWorld = restoreColor && nebula.count == 1;
  if (depthDesc.SampleDesc.Count > 1) {
    ID3D11ShaderResourceView* input[]{depthSource, nullptr, nullptr};
    if (timing) timing->BeginWorldPass(WorldPass::NebulaDepth);
    draw(nebula.resolvedDepth.view.Get(), nebula.depthPs.Get(), nebula.width, nebula.height, input);
    if (timing) timing->EndWorldPass(WorldPass::NebulaDepth);
    depthSource = nebula.resolvedDepth.resource.Get();
  }

  for (unsigned index = 0; index < nebula.count; ++index) {
    if (timing && index == 1) timing->BeginWorldPass(WorldPass::NebulaAdditional);
    const auto& entry = nebula.pending[index];
    context->UpdateSubresource(nebula.marchConstants.Get(), 0, nullptr, entry.march.data(), 0, 0);
    context->PSSetConstantBuffers(0, 1, nebula.marchConstants.GetAddressOf());
    ID3D11SamplerState* samplers[]{nebula.point.Get(), nebula.wrap.Get()};
    context->PSSetSamplers(0, 2, samplers);
    ID3D11ShaderResourceView* march[]{depthSource, nebula.noiseView.Get(), nullptr};
    if (timing && index == 0) timing->BeginWorldPass(WorldPass::NebulaMarch);
    const auto& bounds = entry.bounds;
    const float clearFog[4]{0.f, 0.f, 0.f, 1.f};
    context->ClearRenderTargetView(nebula.volume.view.Get(), clearFog);
    const D3D11_RECT clip{LONG(std::floor(bounds[0]*nebula.lowWidth)),
                          LONG(std::floor(bounds[1]*nebula.lowHeight)),
                          LONG(std::ceil(bounds[2]*nebula.lowWidth)),
                          LONG(std::ceil(bounds[3]*nebula.lowHeight))};
    context->RSSetState(nebula.scissor.Get());
    context->RSSetScissorRects(1, &clip);
    ID3D11RenderTargetView* effectDepth = nullptr;
    ID3D11RenderTargetView* optical = nullptr;
    if (nebula.effectLayers) {
      effectDepth = nebula.effectDepth.slices[index].Get();
      optical = nebula.effectOptical.slices[index].Get();
      const float clear[4]{};
      context->ClearRenderTargetView(effectDepth, clear);
    }
    draw(nebula.volume.view.Get(), nebula.marchPs.Get(), nebula.lowWidth, nebula.lowHeight,
         march, effectDepth, optical);
    if (nebula.fadingAsteroidEffects) {
      // Keep the full ray's scatter for the late asteroid blend. Its depth
      // profile supplies the amount of that medium in front of each rock.
      context->CopySubresourceRegion(nebula.effectRadiance.texture.Get(), index, 0, 0, 0,
                                     nebula.volume.texture.Get(), 0, nullptr);
    }
    context->RSSetState(nullptr);
    if (timing && index == 0) {
      timing->EndWorldPass(WorldPass::NebulaMarch);
      timing->BeginWorldPass(WorldPass::NebulaComposite);
    }
    auto constants = entry.composite;
    ID3D11ShaderResourceView* asteroidInputs[3]{};
    if (nebula.trackAsteroids && constants[15] > 0.f) {
      const bool multisampled = depthDesc.SampleDesc.Count > 1;
      asteroidInputs[multisampled ? 1 : 0] = worldTargets.stencilResource.Get();
      constants[15] = multisampled ? 2.f : 1.f;
      if (multisampled)
        asteroidInputs[2] = worldTargets.depthResource.Get();
    } else {
      constants[15] = 0.f;
    }
    context->UpdateSubresource(nebula.compositeConstants.Get(), 0, nullptr, constants.data(), 0, 0);
    context->PSSetConstantBuffers(0, 1, nebula.compositeConstants.GetAddressOf());
    context->PSSetShaderResources(3, 3, asteroidInputs);
    samplers[1] = nebula.clamp.Get();
    context->PSSetSamplers(0, 2, samplers);
    ID3D11ShaderResourceView* composite[]{depthSource, nebula.volume.resource.Get(), resolvedWorld.resource.Get()};
    auto* destination = compositeToWorld ? worldTargets.colorView.Get() : nebula.composited.view.Get();
    draw(destination, nebula.compositePs.Get(), nebula.width, nebula.height, composite);
    if (timing && index == 0) timing->EndWorldPass(WorldPass::NebulaComposite);
    if (!compositeToWorld)
      std::swap(resolvedWorld, nebula.composited);
    metrics.uploadBytes += sizeof(entry);
  }
  const bool additionalVolumes = nebula.count > 1;
  nebula.count = 0;
  const bool separateRestore = restoreColor && !compositeToWorld;
  if (separateRestore) {
    // Return the fogged color to the MSAA world target. Its original depth
    // samples are retained for the effects and the final world resolve.
    if (timing && !additionalVolumes) timing->BeginWorldPass(WorldPass::NebulaAdditional);
    ID3D11ShaderResourceView* input[]{resolvedWorld.resource.Get(), nullptr, nullptr};
    draw(worldTargets.colorView.Get(), nebula.restoreColorPs.Get(), nebula.width, nebula.height, input);
  }
  if (timing && (additionalVolumes || separateRestore))
    timing->EndWorldPass(WorldPass::NebulaAdditional);
  context->ClearState();
  context1->SwapDeviceContextState(previous.Get(), nullptr);
}

void DACOM_API FDirectX11::BeginWorldPass() {
  if (!target || !depth || worldPass)
    return;
  shadowsReady = false;
  activeProbe = 0;
  nebula.count = nebula.effectLayers = 0;
  nebula.effectsPhase = false;
  nebula.fadingAsteroidEffects = false;
  nebula.trackAsteroids = nebula.unfoggedAsteroids = false;
  selectedFlashes = {};
  if (configuredSamples != requestedSamples || configuredHdr != requestedHdr) {
    // A paired capture temporarily swaps the world targets within a live frame.
    ResetWorldTargets(pairedCapture.phase == CapturePhase::Copying);
    configuredSamples = requestedSamples;
    configuredHdr = requestedHdr;
    activeHdr = requestedHdr && bool(tonePs);
    HRESULT hr = CreateWorldTargets(configuredSamples, activeHdr);
    if (FAILED(hr) && configuredSamples > 1) {
      Log("world MSAA unavailable, using single-sample rendering", hr);
      hr = CreateWorldTargets(1, activeHdr);
    }
    if (FAILED(hr)) {
      Log("world HDR resources unavailable, using the legacy color path", hr);
      activeHdr = false;
    }
  }
  activeAnisotropy = requestedAnisotropy;
  worldLegacySurface = false;
  worldPass = true;
  if (worldTargets.color || activeHdr)
    ClearBuffers(7, nullptr);
}

void FDirectX11::ResolveWorldColor(bool measure) {
  context->OMSetRenderTargets(0, nullptr, nullptr);
  if (!worldTargets.color)
    return;
  auto* timing = measure && gpuTiming && gpuSceneOpen ? &gpuTiming->ring : nullptr;
  using WorldPass = rp11::gpu::WorldPass;
  if (timing) timing->BeginWorldPass(WorldPass::Resolve);
  context->ResolveSubresource(activeHdr ? resolvedWorld.texture.Get() : target.Get(),
                              0, worldTargets.color.Get(), 0,
                              activeHdr ? DXGI_FORMAT_R16G16B16A16_FLOAT
                                        : DXGI_FORMAT_B8G8R8A8_UNORM);
  if (timing) timing->EndWorldPass(WorldPass::Resolve);
}

void DACOM_API FDirectX11::EndWorldPass() {
  if (!worldPass)
    return;
  worldPass = false;
  auto *timing = gpuTiming && gpuSceneOpen ? &gpuTiming->ring : nullptr;
  if (worldTargets.color || activeHdr) {
    ResolveWorldColor();
    if (activeHdr) {
      CompositeNebulae();
      ToneMapWorld();
    }
    ClearBuffers(6, nullptr);
  }
  if (timing) {
    timing->BeginWorldPass(rp11::gpu::WorldPass::Hud);
    hudTimingOpen = true;
  }
}

void FDirectX11::ToneMapWorld() {
  ComPtr<ID3DDeviceContextState> previous;
  context1->SwapDeviceContextState(auxiliaryState.Get(), &previous);
  context->ClearState();
  D3D11_TEXTURE2D_DESC scene{}, reduced{};
  resolvedWorld.texture->GetDesc(&scene);
  luminanceBloom.texture->GetDesc(&reduced);
  const bool updateExposure = pairedCapture.phase != CapturePhase::Copying;
  float dt = 0.f;
  if (updateExposure) {
    const uint64_t now = GetTickCount64();
    if (lastExposureMilliseconds)
      dt = std::min(0.25f, float(now - lastExposureMilliseconds) * 0.001f);
    lastExposureMilliseconds = now;
  }
  const float adaptation = 1.f - std::exp(-1.2f * dt);
  const float settings[8] = {float(scene.Width), float(scene.Height), bloomStrength, adaptation,
                             strongSunlight ? 1.f : 0.f};
  context->UpdateSubresource(postConstants.Get(), 0, nullptr, settings, 0, 0);
  metrics.uploadBytes += sizeof(settings);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context->VSSetShader(gammaVs.Get(), nullptr, 0);
  context->PSSetConstantBuffers(0, 1, postConstants.GetAddressOf());
  context->PSSetSamplers(0, 1, postSampler.GetAddressOf());
  const auto draw = [&](ID3D11RenderTargetView *dest, ID3D11PixelShader *shader,
                        unsigned width, unsigned height, ID3D11ShaderResourceView **inputs) {
    const D3D11_VIEWPORT full{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &full);
    context->OMSetRenderTargets(1, &dest, nullptr);
    context->PSSetShader(shader, nullptr, 0);
    context->PSSetShaderResources(0, 3, inputs);
    context->Draw(3, 0);
    ++metrics.draws;
    ++metrics.primitives;
    ID3D11ShaderResourceView *none[3]{};
    context->PSSetShaderResources(0, 3, none);
    context->OMSetRenderTargets(0, nullptr, nullptr);
  };
  using Pass = rp11::gpu::WorldPass;
  auto *timing = gpuTiming && gpuSceneOpen ? &gpuTiming->ring : nullptr;
  ID3D11ShaderResourceView *inputs[3]{resolvedWorld.resource.Get(), nullptr, nullptr};
  if (timing)
    timing->BeginWorldPass(Pass::Reduce);
  draw(luminanceBloom.view.Get(), reducePs.Get(), reduced.Width, reduced.Height, inputs);
  if (reduced.MipLevels > 1)
    context->GenerateMips(luminanceBloom.resource.Get());
  inputs[1] = luminanceBloom.resource.Get();
  draw(bloomResult.view.Get(), bloomPs.Get(), reduced.Width, reduced.Height, inputs);
  if (timing)
    timing->EndWorldPass(Pass::Reduce);
  if (updateExposure) {
    if (timing)
      timing->BeginWorldPass(Pass::Exposure);
    inputs[1] = luminanceBloom.resource.Get();
    inputs[2] = exposure[exposureIndex].resource.Get();
    exposureIndex ^= 1u;
    draw(exposure[exposureIndex].view.Get(), exposurePs.Get(), 1, 1, inputs);
    if (timing)
      timing->EndWorldPass(Pass::Exposure);
  }
  inputs[1] = bloomResult.resource.Get();
  inputs[2] = exposure[exposureIndex].resource.Get();
  if (timing)
    timing->BeginWorldPass(Pass::ToneMap);
  draw(targetView.Get(), tonePs.Get(), scene.Width, scene.Height, inputs);
  if (timing)
    timing->EndWorldPass(Pass::ToneMap);

  context->ClearState();
  context1->SwapDeviceContextState(previous.Get(), nullptr);
}

ID3D11RenderTargetView *FDirectX11::DrawTarget() const {
  if (shadowDepthTarget)
    return nullptr;
  if (cubeFaceTarget)
    return cubeFaceTarget;
  if (worldPass && worldTargets.color)
    return worldTargets.colorView.Get();
  return IsHdrWorld() ? resolvedWorld.view.Get() : targetView.Get();
}

ID3D11DepthStencilView *FDirectX11::DrawDepth() const {
  if (shadowDepthTarget)
    return shadowDepthTarget;
  if (cubeFaceTarget)
    return cubeFaceDepth;
  return worldPass && worldTargets.depth ? worldTargets.depthView.Get() : depthView.Get();
}

HRESULT FDirectX11::ComposeFrame(bool overlay, bool paired) {
  EndWorldPass();
  auto* destination = paired ? pairedCapture.composed.Get() : presentTarget.Get();
  auto* destinationView = paired ? pairedCapture.composedView.Get() : presentView.Get();
  if (!target || !destination || !destinationView || !auxiliaryState) {
    CancelGpuFrame();
    return E_FAIL;
  }
  if(!overlay) {
    // Screenshot/LockBuffer composition is not a presented frame. Cancel its
    // measurement rather than duplicate or truncate a live scene interval.
    if(gpuTiming)gpuTiming->ring.EndFrame(true);
    gpuSceneOpen=hudTimingOpen=false;
    gpuFrameAttempted=true;
  } else if(!gpuFrameAttempted)BeginGpuFrame(false); // recovery clear/swap
  if(gpuSceneOpen && gpuTiming) {
    // Missing EndScene: retain an invalid sample, never invent scene duration.
    gpuTiming->ring.EndFrame();gpuSceneOpen=false;
  }
  auto* timing=overlay && gpuTiming?&gpuTiming->ring:nullptr;
  if(timing)timing->BeginPass(rp11::gpu::Pass::Composition);
  ComPtr<ID3DDeviceContextState> previous;
  context1->SwapDeviceContextState(auxiliaryState.Get(), &previous);
  context->ClearState();
  D3D11_TEXTURE2D_DESC desc{};
  target->GetDesc(&desc);
  D3D11_VIEWPORT full{0, 0, float(desc.Width), float(desc.Height), 0, 1};
  if (gammaEnabled) {
    unsigned short ramp[256][4];
    for (unsigned i = 0; i < 256; ++i) {
      for (unsigned c = 0; c < 3; ++c)
        ramp[i][c] = gamma[c][i];
      ramp[i][3] = 65535;
    }
    context->UpdateSubresource(gammaTexture.Get(), 0, nullptr, ramp,
                               sizeof(ramp), 0);
    metrics.uploadBytes+=sizeof(ramp);
    context->OMSetRenderTargets(1, &destinationView, nullptr);
    context->RSSetViewports(1, &full);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(gammaVs.Get(), nullptr, 0);
    context->PSSetShader(gammaPs.Get(), nullptr, 0);
    ID3D11ShaderResourceView *resources[] = {targetResource.Get(),
                                             gammaResource.Get()};
    context->PSSetShaderResources(0, 2, resources);
    context->Draw(3, 0);++metrics.draws;++metrics.primitives;
    ID3D11ShaderResourceView *none[2]{};
    context->PSSetShaderResources(0, 2, none);
  } else
    context->CopyResource(destination, target.Get());
  if(timing)timing->EndPass(rp11::gpu::Pass::Composition,!gammaEnabled);
  if (overlay && overlayCallback) {
    context->OMSetRenderTargets(1, &destinationView, nullptr);
    context->RSSetViewports(1, &full);
    if(timing)timing->BeginPass(rp11::gpu::Pass::Overlay);
    overlayCallback(overlayUser);
    if(timing)timing->EndPass(rp11::gpu::Pass::Overlay);
  }
  // The auxiliary state must retain no swap-chain references across
  // ResizeBuffers.
  context->ClearState();
  context1->SwapDeviceContextState(previous.Get(), nullptr);
  if(timing)timing->EndFrame();
  PublishDetail(false);
  if(overlay)gpuFrameAttempted=false;
  return S_OK;
}
HRESULT FDirectX11::FinishOffscreenFrame() {
  if (swap)
    return E_INVALIDARG;
  return ComposeFrame(true);
}
HRESULT FDirectX11::ReadbackFinal(std::vector<uint8_t> &pixels) {
  return ReadSurface(presentTarget.Get(), pixels);
}
HRESULT FDirectX11::ResizeOffscreen(unsigned width, unsigned height) {
  if (swap || screenLocked)
    return E_INVALIDARG;
  HRESULT hr = CreateTargets(width, height, true);
  if (SUCCEEDED(hr)) {
    mode.Width = width;
    mode.Height = height;
  }
  return hr;
}
GENRESULT DACOM_API FDirectX11::LockBuffer(void *out) {
  if (!out || screenLocked)
    return GR_INVALID_PARMS;
  HRESULT hr = ComposeFrame(false);
  if (FAILED(hr))
    return hr;
  hr = ReadbackFinal(lockedScreen);
  if (FAILED(hr))
    return hr;
  D3D11_TEXTURE2D_DESC desc{};
  presentTarget->GetDesc(&desc);
  *static_cast<FRpTextureLock *>(out) = {
      desc.Width, desc.Height, desc.Width * 4, lockedScreen.data(), 7};
  screenLocked = true;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::UnlockBuffer() {
  if (!screenLocked)
    return GR_GENERIC;
  lockedScreen.clear();
  screenLocked = false;
  return GR_OK;
}
GENRESULT DACOM_API FDirectX11::GetRendererStats(FRpRendererStats *out) {
  if (!out)
    return GR_INVALID_PARMS;
  *out = {};
  out->drawCalls = drawCalls;
  out->retainedCpuBytes = CpuTextureBytes();
  out->shaderVariants = unsigned(programs.size());
  out->shaderCompiles = compileCount;
  out->warmupMilliseconds = warmupMs;
  out->width = mode.Width;
  out->height = mode.Height;
  for (auto texture : textures)
    for (unsigned mip = 0; mip < texture->mips; ++mip) {
      unsigned w = std::max(1u, texture->width >> mip),
               h = std::max(1u, texture->height >> mip);
      out->textureBytes += std::uint64_t(rp11::RowPitch(
                               texture->pf >= 10 ? texture->pf : 7, w)) *
                           rp11::Rows(texture->pf, h) * texture->faces;
    }
  return GR_OK;
}
static HRESULT EncodeScreenshot(const std::filesystem::path& path, bool png, unsigned width,
                                unsigned height, std::vector<uint8_t>& pixels) {
  HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  struct ComScope {
    bool initialized;
    ~ComScope() {
      if (initialized)
        CoUninitialize();
    }
  } scope{SUCCEEDED(init)};
  if (FAILED(init) && init != RPC_E_CHANGED_MODE)
    return init;
  HRESULT hr;
  ComPtr<IWICImagingFactory> factory;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;
  hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                        IID_PPV_ARGS(&factory));
  if (FAILED(hr))
    return hr;
  hr = factory->CreateStream(&stream);
  if (FAILED(hr))
    return hr;
  hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
  if (FAILED(hr))
    return hr;
  hr = factory->CreateEncoder(png ? GUID_ContainerFormatPng
                                            : GUID_ContainerFormatBmp,
                              nullptr, &encoder);
  if (FAILED(hr))
    return hr;
  hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
  if (FAILED(hr))
    return hr;
  hr = encoder->CreateNewFrame(&frame, nullptr);
  if (FAILED(hr))
    return hr;
  hr = frame->Initialize(nullptr);
  if (FAILED(hr))
    return hr;
  hr = frame->SetSize(width, height);
  if (FAILED(hr))
    return hr;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  hr = frame->SetPixelFormat(&format);
  if (FAILED(hr))
    return hr;
  ComPtr<IWICBitmap> bitmap;
  hr = factory->CreateBitmapFromMemory(
      width, height, GUID_WICPixelFormat32bppBGRA, width * 4,
      unsigned(pixels.size()), pixels.data(), &bitmap);
  if (FAILED(hr))
    return hr;
  hr = frame->WriteSource(bitmap.Get(), nullptr);
  if (FAILED(hr))
    return hr;
  hr = frame->Commit();
  if (FAILED(hr))
    return hr;
  return encoder->Commit();
}

GENRESULT DACOM_API FDirectX11::PrintScreen(void *parent, const char *fileName) {
  if (parent || !fileName || !*fileName)
    return GR_INVALID_PARMS;
  std::filesystem::path path(fileName);
  auto ext = path.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return char(std::tolower(c)); });
  if (ext != ".png" && ext != ".bmp")
    return GR_INVALID_PARMS;
  HRESULT hr = ComposeFrame(false);
  if (FAILED(hr))
    return hr;
  std::vector<uint8_t> pixels;
  hr = ReadbackFinal(pixels);
  if (FAILED(hr))
    return hr;
  D3D11_TEXTURE2D_DESC desc{};
  presentTarget->GetDesc(&desc);
  return EncodeScreenshot(path, ext == ".png", desc.Width, desc.Height, pixels);
}

HRESULT FDirectX11::PreparePairedCaptureTargets() {
  D3D11_TEXTURE2D_DESC desc{};
  presentTarget->GetDesc(&desc);
  auto& capture = pairedCapture;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET;
  desc.CPUAccessFlags = 0;
  desc.MiscFlags = 0;
  // F12 never reads or writes a flip-chain buffer. Compose both views into
  // a renderer-owned texture before submitting their staging copies.
  auto hr = device->CreateTexture2D(&desc, nullptr, capture.composed.Put(metrics, rp11::TextureEstimate(desc)));
  if (SUCCEEDED(hr))
    hr = device->CreateRenderTargetView(capture.composed.Get(), nullptr, capture.composedView.Put(metrics));
  if (FAILED(hr)) {
    ResetPairedCaptureTargets();
    return capture.targetStatus = hr;
  }
  desc.Usage = D3D11_USAGE_STAGING;
  desc.BindFlags = 0;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  for (auto& target : capture.targets) {
    const auto hr = device->CreateTexture2D(&desc, nullptr, target.Put(metrics, rp11::TextureEstimate(desc)));
    if (FAILED(hr)) {
      ResetPairedCaptureTargets();
      return capture.targetStatus = hr;
    }
  }
  try {
    for (auto& pixels : capture.pixels)
      pixels.resize(size_t(desc.Width) * desc.Height * 4);
  } catch (const std::bad_alloc&) {
    ResetPairedCaptureTargets();
    return capture.targetStatus = E_OUTOFMEMORY;
  }
  capture.width = desc.Width;
  capture.height = desc.Height;
  return capture.targetStatus = S_OK;
}

GENRESULT DACOM_API FDirectX11::BeginPairedCapture(const wchar_t *prefix) {
  auto& capture = pairedCapture;
  if (capture.phase != CapturePhase::Idle)
    return HRESULT_FROM_WIN32(ERROR_BUSY);
  if (!presentTarget || !prefix || !*prefix)
    return GR_INVALID_PARMS;
  if (FAILED(capture.targetStatus))
    return capture.targetStatus;
  capture.prefix = prefix;
  capture.phase = CapturePhase::Copying;
  capture.copied = capture.nextView = capture.nextRow = 0;
  capture.result = {};
  return S_OK;
}

GENRESULT DACOM_API FDirectX11::CopyPairedCaptureView(bool modern) {
  auto& capture = pairedCapture;
  const unsigned mask = 1u << unsigned(modern);
  if (capture.phase != CapturePhase::Copying || (capture.copied & mask))
    return GR_INVALID_PARMS;
  const auto hr = ComposeFrame(false, true);
  if (FAILED(hr)) {
    CancelPairedCapture(hr);
    return hr;
  }
  context->CopyResource(capture.targets[unsigned(modern)].Get(), capture.composed.Get());
  capture.copied |= mask;
  if (capture.copied == 3)
    capture.phase = CapturePhase::Reading;
  return S_OK;
}

void DACOM_API FDirectX11::CancelPairedCapture(GENRESULT reason) {
  auto& capture = pairedCapture;
  if (capture.phase == CapturePhase::Copying || capture.phase == CapturePhase::Reading) {
    capture.pixels = {};
    capture.result.result[0] = capture.result.result[1] = reason;
    capture.phase = CapturePhase::Finished;
  }
}

void FDirectX11::ResetPairedCaptureTargets() {
  CancelPairedCapture(HRESULT_FROM_WIN32(ERROR_CANCELLED));
  pairedCapture.composedView.Reset();
  pairedCapture.composed.Reset();
  for (auto& target : pairedCapture.targets)
    target.Reset();
  pairedCapture.width = pairedCapture.height = 0;
  pairedCapture.targetStatus = GR_GENERIC;
}

bool DACOM_API FDirectX11::PollPairedCapture(FRpPairedCaptureResult *result, bool waitForEncoder) {
  if (!result)
    return false;
  auto& capture = pairedCapture;
  if (capture.phase == CapturePhase::Reading) {
    auto& pixels = capture.pixels[capture.nextView];
    const size_t bytesPerRow = size_t(capture.width) * 4;
    auto* target = capture.targets[capture.nextView].Get();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    const auto hr = context->Map(target, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
    if (hr == DXGI_ERROR_WAS_STILL_DRAWING)
      return false;
    if (FAILED(hr)) {
      CancelPairedCapture(hr);
    } else {
      try {
        pixels.resize(bytesPerRow * capture.height);
        const auto* source = static_cast<const uint8_t*>(mapped.pData);
        // Staging memory can be slow to read. Bound the amount copied in a
        // normal flight frame and leave blocking callers free to drain it.
        constexpr size_t readbackBudget = 1024 * 1024;
        const unsigned rows = waitForEncoder ? capture.height
            : static_cast<unsigned>((std::max)(size_t(1), readbackBudget / bytesPerRow));
        const unsigned end = (std::min)(capture.height, capture.nextRow + rows);
        for (unsigned y = capture.nextRow; y < end; ++y)
          std::memcpy(pixels.data() + y * bytesPerRow, source + size_t(y) * mapped.RowPitch, bytesPerRow);
        capture.nextRow = end;
      } catch (const std::bad_alloc&) {
        context->Unmap(target, 0);
        CancelPairedCapture(E_OUTOFMEMORY);
        return PollPairedCapture(result, false);
      }
      context->Unmap(target, 0);
      if (capture.nextRow < capture.height)
        return false;
      capture.nextRow = 0;
      if (++capture.nextView == 2) {
        try {
          capture.encoder = std::async(std::launch::async,
            [prefix = capture.prefix, size = std::array{capture.width, capture.height},
             pixels = std::move(capture.pixels)]() mutable {
              // Keep compression behind the render thread if both are runnable.
              SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
              FRpPairedCaptureResult done{};
              for (unsigned i = 0; i < 2; ++i) {
                try {
                  auto file = prefix + (i ? L"-Modern.png" : L"-Classic.png");
                  done.result[i] = EncodeScreenshot(file, true, size[0], size[1], pixels[i]);
                } catch (...) {
                  done.result[i] = E_FAIL;
                }
                LARGE_INTEGER now{};
                QueryPerformanceCounter(&now);
                done.finishedQpc[i] = now.QuadPart;
              }
              return PairedCapture::Encoded{done, std::move(pixels)};
            });
          capture.phase = CapturePhase::Encoding;
        } catch (...) {
          CancelPairedCapture(E_FAIL);
        }
      }
    }
  }
  if (capture.phase == CapturePhase::Encoding) {
    if (!waitForEncoder && capture.encoder.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
      return false;
    auto encoded = capture.encoder.get();
    capture.result = encoded.result;
    const size_t currentSize = size_t(capture.width) * capture.height * 4;
    if (currentSize && encoded.pixels[0].size() == currentSize && capture.pixels[0].empty())
      capture.pixels = std::move(encoded.pixels);
    capture.phase = CapturePhase::Finished;
  }
  if (capture.phase != CapturePhase::Finished)
    return false;
  *result = capture.result;
  capture.prefix.clear();
  capture.phase = CapturePhase::Idle;
  return true;
}
