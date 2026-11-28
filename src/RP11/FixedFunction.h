#pragma once
#include <cstdint>
// CPU/HLSL constant-buffer contract: all records are multiples of float4.
struct Rp11StageConstants {
  unsigned color[4], alpha[4], coord[4];
};
struct Rp11LightConstants {
  float positionType[4], directionRange[4], diffuse[4], specular[4], ambient[4];
  float attenuation[4], spot[4];
};
struct Rp11Constants {
  float world[16], view[16], projection[16], normalView[16];
  float bones[256][16], textureMatrix[2][16];
  float viewport[4], diffuse[4], ambient[4], specular[4], emissive[4];
  float materialParams[4], globalAmbient[4], fogColor[4], fogParams[4],
      factor[4];
  unsigned sources[4], options[4], blend[4], alphaTest[4];
  float worldEnvironment[4][4], worldCamera[3][4];
  float shadowUvDepth[3][3][4], shadowCenter[4], shadowDirection[4], shadowRadii[4];
  float probeCenterRadius[4], probeWeight[4];
  float planetMaterial[4];
  Rp11StageConstants stages[2];
  Rp11LightConstants lights[64];
  unsigned nebulaEffectLayers, nebulaPadding;
  float nebulaInverseTarget[2];
  float nebulaAsteroidFade[8][4], nebulaAsteroidVeil[8][4];
};
static_assert(sizeof(Rp11Constants) % 16 == 0 && sizeof(Rp11Constants) <= 65536,
              "D3D11 constant buffer contract");
using Rp11ShaderKey = std::uint64_t;
constexpr Rp11ShaderKey Rp11Lighting = 1ull << 32, Rp11Fog = 1ull << 33,
                        Rp11Skinning = 1ull << 34, Rp11Stage1 = 1ull << 35,
                        Rp11Cube0 = 1ull << 36, Rp11Cube1 = 1ull << 37,
                        Rp11NebulaEffects = 1ull << 38;
