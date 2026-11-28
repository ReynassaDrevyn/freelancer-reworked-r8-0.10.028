#include "playtest_trace.h"
#include "RP11.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <d3dcompiler.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>
namespace {
std::filesystem::path ModuleDirectory() {
  wchar_t name[32768];
  HMODULE module = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCWSTR>(&ModuleDirectory), &module);
  GetModuleFileNameW(module, name, 32768);
  return std::filesystem::path(name).parent_path();
}
void Color(float *v, unsigned c) {
  v[0] = float((c >> 16) & 255) / 255;
  v[1] = float((c >> 8) & 255) / 255;
  v[2] = float(c & 255) / 255;
  v[3] = float(c >> 24) / 255;
}
// Compiled FFP bytecode is cached beside the module, one file per variant. The file
// name carries a hash of the shader source and compile settings, so an edited
// core.hlsl or a different flag set never reuses stale bytecode.
constexpr unsigned kFfpCompileFlags = D3DCOMPILE_ENABLE_STRICTNESS;
unsigned long long Fnv1a(const std::string &text) {
  unsigned long long h = 1469598103934665603ull;
  for (unsigned char c : text) {
    h ^= c;
    h *= 1099511628211ull;
  }
  return h;
}
std::filesystem::path ShaderCachePath(Rp11ShaderKey key, const std::string &source) {
  std::ostringstream name;
  name << std::hex << key << '-'
       << Fnv1a(source + "|vs_5_0|ps_5_0|" + std::to_string(kFfpCompileFlags))
       << ".bin";
  return ModuleDirectory() / "rp11_shader_cache" / name.str();
}
// File layout: uint32 vsSize, vs bytes, uint32 psSize, ps bytes.
bool ReadShaderCache(const std::filesystem::path &path, std::vector<char> &vs,
                     std::vector<char> &ps) {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return false;
  for (std::vector<char> *blob : {&vs, &ps}) {
    uint32_t size = 0;
    if (!file.read(reinterpret_cast<char *>(&size), 4) || size == 0 ||
        size > (16u << 20))
      return false;
    blob->resize(size);
    if (!file.read(blob->data(), size))
      return false;
  }
  return file.peek() == std::char_traits<char>::eof();
}
void WriteShaderCache(const std::filesystem::path &path,
                      const std::vector<char> &vs, const std::vector<char> &ps) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::filesystem::path temp = path;
  temp += ".tmp";
  {
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    if (!file)
      return;
    for (const std::vector<char> *blob : {&vs, &ps}) {
      uint32_t size = uint32_t(blob->size());
      file.write(reinterpret_cast<const char *>(&size), 4);
      file.write(blob->data(), size);
    }
    if (!file)
      return;
  }
  std::filesystem::rename(temp, path, ec);
  if (ec)
    std::filesystem::remove(temp, ec);
}
float Float(unsigned v) {
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void Transform(float *out, const float *in, const float *m, float w) {
  for (unsigned i = 0; i < 3; ++i)
    out[i] = in[0] * m[i] + in[1] * m[4 + i] + in[2] * m[8 + i] + w * m[12 + i];
}
} // namespace
Rp11ShaderKey FDirectX11::ShaderKey(unsigned fvf) const {
  bool transformed = (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW;
  Rp11ShaderKey key = fvf;
  if (!transformed && render[D3DRS_LIGHTING] && pipeline[1])
    key |= Rp11Lighting;
  if (render[D3DRS_FOGENABLE])
    key |= Rp11Fog;
  if (!transformed && render[D3DRS_VERTEXBLEND] &&
      (fvf & D3DFVF_POSITION_MASK) >= D3DFVF_XYZB1)
    key |= Rp11Skinning;
  if (pipeline[0] && pipeline[6] > 1 &&
      stages[0][D3DTSS_COLOROP] != D3DTOP_DISABLE &&
      stages[1][D3DTSS_COLOROP] != D3DTOP_DISABLE)
    key |= Rp11Stage1;
  if (bound[0] && bound[0]->faces == 6)
    key |= Rp11Cube0;
  if (bound[1] && bound[1]->faces == 6)
    key |= Rp11Cube1;
  if (nebula.effectLayers && IsHdrWorld())
    key |= Rp11NebulaEffects;
  return key;
}
HRESULT FDirectX11::Program(Rp11ShaderKey key, Rp11Program *&out) {
  auto found = programs.find(key);
  if (found != programs.end()) {
    ++metrics.cacheHits;
    out = &found->second;
    return S_OK;
  }
  playtest::SlowScope timing("shader_program_create");
  const auto start = std::chrono::steady_clock::now();
  unsigned fvf = static_cast<unsigned>(key);
  rp11::Layout l;
  if (!rp11::DescribeFvf(fvf, l) || (key >> 39))
    return E_INVALIDARG;
  unsigned pos = fvf & D3DFVF_POSITION_MASK;
  unsigned betas = pos >= D3DFVF_XYZB1 ? (pos - D3DFVF_XYZB1) / 2 + 1 : 0;
  bool indexed = (fvf & D3DFVF_LASTBETA_UBYTE4) != 0;
  unsigned weights = betas - (indexed && betas ? 1 : 0);
  if (weights > 4 || (indexed && !betas))
    return E_INVALIDARG;
  constexpr char sourceName[] = "../DATA_EXTRA/SHADERS/ffp/core.hlsl";
  auto path = ModuleDirectory() / sourceName;
  std::string source;
  {
    playtest::FileLoadScope timing(sourceName);
    std::ifstream file(path, std::ios::binary);
    source.assign(std::istreambuf_iterator<char>(file), {});
    if (!source.empty())
      timing.Opened();
  }
  if (source.empty()) {
    Log("FFP shader source missing", E_FAIL);
    return E_FAIL;
  }
  std::vector<std::pair<std::string, std::string>> defines;
  auto define = [&](const char *name, unsigned v) {
    defines.emplace_back(name, std::to_string(v));
  };
  define("TRANSFORMED", l.transformed);
  define("HAS_NORMAL", l.normal != ~0u);
  define("HAS_DIFFUSE", l.diffuse != ~0u);
  define("HAS_SPECULAR", l.specular != ~0u);
  define("TEXCOUNT", std::min(l.texCount, 2u));
  define("WEIGHTS", weights);
  define("HAS_INDICES", indexed);
  define("LIGHTING", (key & Rp11Lighting) != 0);
  define("FOG", (key & Rp11Fog) != 0);
  define("SKINNING", (key & Rp11Skinning) != 0);
  define("STAGE1", (key & Rp11Stage1) != 0);
  define("CUBE0", (key & Rp11Cube0) != 0);
  define("CUBE1", (key & Rp11Cube1) != 0);
  define("NEBULA_EFFECTS", (key & Rp11NebulaEffects) != 0);
  std::vector<D3D_SHADER_MACRO> macros;
  for (auto &d : defines)
    macros.push_back({d.first.c_str(), d.second.c_str()});
  macros.push_back({nullptr, nullptr});
  std::vector<char> vs, ps;
  const auto cachePath = ShaderCachePath(key, source);
  const auto packaged = ModuleDirectory() / "../DATA_EXTRA/SHADERS/ffp/precompiled" /
                        cachePath.filename();
  const bool cached = ReadShaderCache(cachePath, vs, ps) ||
                      ReadShaderCache(packaged, vs, ps);
  if(!cached) {++metrics.cacheMisses; if(std::filesystem::exists(cachePath))++metrics.cacheRejected;}
  if (!cached) {
    playtest::SlowScope compileTiming("shader_compile");
    analyzer::Scope compileScope(analyzer::Id::ShaderCompile);
    ComPtr<ID3DBlob> vsBlob, psBlob, error;
    ++metrics.compiles;
    HRESULT hr = D3DCompile(source.data(), source.size(),
                            path.string().c_str(), macros.data(), nullptr,
                            "VSMain", "vs_5_0", kFfpCompileFlags, 0, &vsBlob,
                            &error);
    if (SUCCEEDED(hr)) {
      error.Reset();
      ++metrics.compiles;
      hr = D3DCompile(source.data(), source.size(), path.string().c_str(),
                      macros.data(), nullptr, "PSMain", "ps_5_0",
                      kFfpCompileFlags, 0, &psBlob, &error);
    }
    if (FAILED(hr)) {
      Log(error ? static_cast<const char *>(error->GetBufferPointer())
                : "FFP compile failed",
          hr);
      return hr;
    }
    auto bytes = [](ID3DBlob *blob) {
      const char *p = static_cast<const char *>(blob->GetBufferPointer());
      return std::vector<char>(p, p + blob->GetBufferSize());
    };
    vs = bytes(vsBlob.Get());
    ps = bytes(psBlob.Get());
    WriteShaderCache(cachePath, vs, ps);
  }
  Rp11Program program;
  HRESULT hr = device->CreateVertexShader(vs.data(), vs.size(), nullptr,
                                          program.vs.Put(metrics));
  if (SUCCEEDED(hr))
    hr = device->CreatePixelShader(ps.data(), ps.size(), nullptr, program.ps.Put(metrics));
  if (FAILED(hr) && cached) {
    ++metrics.cacheRejected;
    // Unusable cached bytecode: drop the file and compile this variant afresh.
    std::error_code ec;
    std::filesystem::remove(cachePath, ec);
    Log("FFP shader cache entry rejected", hr);
    return Program(key, out);
  }
  if (FAILED(hr))
    return hr;
  if (cached) ++metrics.cacheHits; // both cached shaders are usable
  DXGI_FORMAT floats[] = {DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_R32_FLOAT,
                          DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R32G32B32_FLOAT,
                          DXGI_FORMAT_R32G32B32A32_FLOAT};
  std::vector<D3D11_INPUT_ELEMENT_DESC> elements;
  auto add = [&](const char *semantic, unsigned index, DXGI_FORMAT fmt,
                 unsigned offset) {
    elements.push_back(
        {semantic, index, fmt, 0, offset, D3D11_INPUT_PER_VERTEX_DATA, 0});
  };
  add("POSITION", 0, floats[l.transformed ? 4 : 3], 0);
  if (weights)
    add("BLENDWEIGHT", 0, floats[weights], 12);
  if (indexed)
    add("BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 12 + weights * 4);
  if (l.normal != ~0u)
    add("NORMAL", 0, floats[3], l.normal);
  if (l.diffuse != ~0u)
    add("COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, l.diffuse);
  if (l.specular != ~0u)
    add("COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, l.specular);
  for (unsigned i = 0; i < std::min(l.texCount, 2u); ++i)
    add("TEXCOORD", i, floats[l.dims[i]], l.tex[i]);
  hr = device->CreateInputLayout(elements.data(), unsigned(elements.size()),
                                 vs.data(), vs.size(), program.layout.Put(metrics));
  if (FAILED(hr))
    return hr;
  out = &programs.emplace(key, std::move(program)).first->second;
  ++compileCount;
  double ms = std::chrono::duration<double, std::milli>(
                  std::chrono::steady_clock::now() - start)
                  .count();
  std::ostringstream message;
  message << "FFP " << (cached ? "cached" : "compile") << " key=" << std::hex
          << key << std::dec << " milliseconds=" << ms
          << (warming ? " warmup" : " first-use");
  Log(message.str().c_str());
  if (!warmupPath.empty() && recordedKeys.insert(key).second) {
    std::ofstream list(warmupPath, std::ios::app);
    if (list)
      list << std::hex << key << '\n';
    else
      Log("cannot append shader warm-up key", E_FAIL);
  }
  return S_OK;
}
HRESULT FDirectX11::Warmup() {
#ifndef RP11_COMPONENT_TEST
  if (warmupPath.empty())
    warmupPath = (ModuleDirectory() / "rp11_variants.txt").string();
#endif
  if (warmupPath.empty())
    return S_OK;
  const auto start = std::chrono::steady_clock::now();
  const auto readKeys = [&](const std::filesystem::path &path) {
    std::ifstream list(path);
    std::string line;
    while (std::getline(list, line)) {
      std::istringstream text(line);
      Rp11ShaderKey key;
      std::string trailing;
      if (!(text >> std::hex >> key) || (text >> trailing) || (key >> 39)) {
        Log("ignored malformed warm-up key");
        continue;
      }
      recordedKeys.insert(key);
    }
  };
#ifndef RP11_COMPONENT_TEST
  readKeys(ModuleDirectory() / "../DATA_EXTRA/SHADERS/ffp/prewarm.txt");
#endif
  readKeys(warmupPath);
  warming = true;
  for (auto key : recordedKeys) {
    Rp11Program *program;
    HRESULT hr = Program(key, program);
    if (FAILED(hr)) {
      warming = false;
      return hr;
    }
  }
  warming = false;
  warmupMs = std::chrono::duration<double, std::milli>(
                 std::chrono::steady_clock::now() - start)
                 .count();
  std::ostringstream message;
  message << "FFP warmup variants=" << programs.size()
          << " milliseconds=" << warmupMs;
  Log(message.str().c_str());
  return S_OK;
}
void FDirectX11::FillConstants(bool modernLighting, Rp11Constants &c) {
  std::memcpy(c.world, world, sizeof(world));
  std::memcpy(c.view, view, sizeof(view));
  std::memcpy(c.projection, projection, sizeof(projection));
  std::memcpy(c.bones, bones, sizeof(bones));
  std::memcpy(c.bones[0], world, sizeof(world));
  c.viewport[0] = viewport.TopLeftX;
  c.viewport[1] = viewport.TopLeftY;
  c.viewport[2] = viewport.Width;
  c.viewport[3] = viewport.Height;
  // Inverse transpose of the world-view linear part, computed once per draw.
  float m[9]{};
  for (unsigned r = 0; r < 3; ++r)
    for (unsigned col = 0; col < 3; ++col)
      for (unsigned k = 0; k < 3; ++k)
        m[r * 3 + col] += world[r * 4 + k] * view[k * 4 + col];
  float det = m[0] * (m[4] * m[8] - m[5] * m[7]) -
              m[1] * (m[3] * m[8] - m[5] * m[6]) +
              m[2] * (m[3] * m[7] - m[4] * m[6]);
  rp11::Identity(c.normalView);
  if (std::abs(det) > 1e-12f)
    for (unsigned r = 0; r < 3; ++r)
      for (unsigned col = 0; col < 3; ++col)
        c.normalView[r * 4 + col] = (m[((r + 1) % 3) * 3 + (col + 1) % 3] *
                                         m[((r + 2) % 3) * 3 + (col + 2) % 3] -
                                     m[((r + 1) % 3) * 3 + (col + 2) % 3] *
                                         m[((r + 2) % 3) * 3 + (col + 1) % 3]) /
                                    det;
  std::memcpy(c.diffuse, &material.Diffuse, 16);
  std::memcpy(c.ambient, &material.Ambient, 16);
  std::memcpy(c.specular, &material.Specular, 16);
  std::memcpy(c.emissive, &material.Emissive, 16);
  c.materialParams[0] = material.Power;
  c.materialParams[1] = float(render[D3DRS_LOCALVIEWER]);
  c.materialParams[2] = float(render[D3DRS_NORMALIZENORMALS]);
  c.materialParams[3] = float(render[D3DRS_COLORVERTEX]);
  c.sources[0] = render[D3DRS_DIFFUSEMATERIALSOURCE];
  c.sources[1] = render[D3DRS_AMBIENTMATERIALSOURCE];
  c.sources[2] = render[D3DRS_SPECULARMATERIALSOURCE];
  c.sources[3] = render[D3DRS_EMISSIVEMATERIALSOURCE];
  Color(c.globalAmbient, render[D3DRS_AMBIENT]);
  Color(c.fogColor, render[D3DRS_FOGCOLOR]);
  Color(c.factor, render[D3DRS_TEXTUREFACTOR]);
  c.fogParams[0] = Float(render[D3DRS_FOGSTART]);
  c.fogParams[1] = Float(render[D3DRS_FOGEND]);
  c.fogParams[2] = Float(render[D3DRS_FOGDENSITY]);
  c.fogParams[3] = float(render[D3DRS_RANGEFOGENABLE]);
  c.options[1] = render[D3DRS_SPECULARENABLE];
  c.options[2] = render[D3DRS_FOGVERTEXMODE];
  c.options[3] = render[D3DRS_FOGTABLEMODE];
  c.blend[0] = render[D3DRS_VERTEXBLEND];
  c.blend[1] = render[D3DRS_INDEXEDVERTEXBLENDENABLE];
  c.blend[2] = modernLighting;
  if (IsHdrWorld()) {
    c.planetMaterial[0] = atmosphereLayer ? 1.f : 0.f;
    c.nebulaEffectLayers = nebula.effectLayers;
    if (nebula.effectLayers) {
      c.nebulaInverseTarget[0] = 1.f / nebula.width;
      c.nebulaInverseTarget[1] = 1.f / nebula.height;
    }
    if (useGasBands && gasBandDraw && !atmosphereLayer) {
      c.planetMaterial[1] = 1.f;
      c.planetMaterial[2] = float(GetTickCount64() % 180000u) / 180000.f;
    }
  }
  if (IsHdrWorld())
    std::memcpy(c.worldEnvironment, worldEnvironment.coefficients, sizeof(c.worldEnvironment));
  for (unsigned stage = 0; stage < 2; ++stage) {
    if (UsesSrgbView(stage, modernLighting) || (bound[stage] && bound[stage]->pf == rp11::PixelBC7Srgb))
      c.blend[3] |= 1u << stage;
  }
  if (modernLighting && (systemSky.resource || shadowsReady || activeProbe))
    std::memcpy(c.worldCamera, worldCamera, sizeof(c.worldCamera));
  if (modernLighting && systemSky.resource)
    c.blend[3] |= 8u;
  if (modernLighting && strongSunlight)
    c.blend[3] |= 64u;
  if (modernLighting && asteroidPass && asteroidSurfaces)
    c.blend[3] |= 128u;
  if (modernLighting && asteroidPass && nebulaAsteroidMaterial)
    c.blend[3] |= 256u;
  if (modernLighting && shadowsReady) {
    c.blend[3] |= 16u;
    const float direction[3] = {shadowDirection[0], shadowDirection[1], shadowDirection[2]};
    for (unsigned axis = 0; axis < 3; ++axis) {
      c.shadowCenter[axis] = shadowCenter[axis] - worldCamera[axis][3];
      c.shadowDirection[axis] = direction[axis];
    }
    c.shadowRadii[3] = 1.f / sunTargets.extent;
    for (unsigned i = 0; i < 3; ++i) {
      const auto &cascade = sunCascades[i];
      c.shadowRadii[i] = cascade.radius;
      for (unsigned row = 0; row < 3; ++row) {
        const float scale = row == 0 ? .5f / cascade.radius :
                            row == 1 ? -.5f / cascade.radius : -1.f / cascade.depth;
        auto &transform = c.shadowUvDepth[i][row];
        transform[3] = row == 2 ? 0.f : .5f;
        for (unsigned axis = 0; axis < 3; ++axis) {
          transform[axis] = cascade.orientation[axis*3+row] * scale;
          transform[3] += transform[axis] *
                          (worldCamera[axis][3] - cascade.position[axis]);
        }
      }
    }
  }
  if (modernLighting && activeProbe) {
    c.blend[3] |= 32u;
    const auto &probe = localProbes.at(activeProbe);
    for (unsigned axis = 0; axis < 3; ++axis)
      c.probeCenterRadius[axis] = probe.center[axis] - worldCamera[axis][3];
    c.probeCenterRadius[3] = probe.radius;
    c.probeWeight[0] = activeProbeWeight;
  }
  if (shadowDepthTarget && render[D3DRS_ALPHABLENDENABLE])
    c.alphaTest[3] = 1;
  if (modernLighting && BoundWorldMaterial())
    c.blend[3] |= 5u; // Base is an sRGB view, and the three auxiliary maps are bound.
  c.alphaTest[0] = render[D3DRS_ALPHATESTENABLE];
  c.alphaTest[1] = render[D3DRS_ALPHAFUNC];
  c.alphaTest[2] = render[D3DRS_ALPHAREF] & 255;
  for (unsigned i = 0; i < 2; ++i) {
    auto &dst = c.stages[i];
    auto &s = stages[i];
    dst.color[0] =
        pipeline[0] && pipeline[6] > i ? s[D3DTSS_COLOROP] : D3DTOP_DISABLE;
    dst.color[1] = s[D3DTSS_COLORARG1];
    dst.color[2] = s[D3DTSS_COLORARG2];
    dst.alpha[0] =
        pipeline[0] && pipeline[6] > i ? s[D3DTSS_ALPHAOP] : D3DTOP_DISABLE;
    dst.alpha[1] = s[D3DTSS_ALPHAARG1];
    dst.alpha[2] = s[D3DTSS_ALPHAARG2];
    dst.coord[0] = s[D3DTSS_TEXCOORDINDEX];
    dst.coord[1] = s[D3DTSS_TEXTURETRANSFORMFLAGS];
    dst.coord[2] = bound[i] != nullptr;
    rp11::Transpose(c.textureMatrix[i], texMatrices[i]);
  }
  for (auto &entry : lights) {
    if (!lightEnabled[entry.first])
      continue;
    if (lightDirty.erase(entry.first) && lightSources[entry.first])
      entry.second = *lightSources[entry.first];
    auto &src = entry.second;
    auto &dst = c.lights[c.options[0]++];
    // D3D lights are in world space; view-space lighting supplies an identity
    // view.
    Transform(dst.positionType, &src.Position.x, view, 1);
    dst.positionType[3] = float(src.Type);
    Transform(dst.directionRange, &src.Direction.x, view, 0);
    dst.directionRange[3] = src.Range;
    std::memcpy(dst.diffuse, &src.Diffuse, 16);
    std::memcpy(dst.specular, &src.Specular, 16);
    std::memcpy(dst.ambient, &src.Ambient, 16);
    dst.attenuation[0] = src.Attenuation0;
    dst.attenuation[1] = src.Attenuation1;
    dst.attenuation[2] = src.Attenuation2;
    dst.attenuation[3] = src.Falloff;
    dst.spot[0] = std::cos(src.Theta * .5f);
    dst.spot[1] = std::cos(src.Phi * .5f);
  }
  if (modernLighting) {
    for (const auto* entry : selectedFlashes) {
      if (!entry || entry->left <= 0.f || c.options[0] >= std::size(c.lights))
        break;
      const auto& flash = entry->light;
      const float relative[] = {flash.position[0]-worldCamera[0][3],
                                flash.position[1]-worldCamera[1][3],
                                flash.position[2]-worldCamera[2][3]};
      auto& light = c.lights[c.options[0]++];
      for (unsigned axis=0; axis<3; ++axis) {
        light.positionType[axis] = worldCamera[0][axis]*relative[0] +
                                   worldCamera[1][axis]*relative[1] +
                                   worldCamera[2][axis]*relative[2];
        light.diffuse[axis] = flash.color[axis] * std::sqrt(entry->left / flash.seconds);
        light.specular[axis] = light.diffuse[axis] * .5f;
      }
      light.positionType[3] = 1.f;
      light.directionRange[3] = flash.range;
      light.attenuation[0] = 1.f;
      light.attenuation[2] = 6.f / (flash.range * flash.range);
    }
  }
}
