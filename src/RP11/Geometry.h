#pragma once
#include "render/IRenderPipeline.h"
#include <cstdint>
#include <vector>
namespace rp11 {
struct Layout {
  unsigned stride = 0, position = 0, normal = ~0u, diffuse = ~0u,
           specular = ~0u, tex[8]{}, dims[8]{};
  unsigned texCount = 0;
  bool transformed = false;
};
bool DescribeFvf(unsigned fvf, Layout &l);
unsigned PrimitiveCount(unsigned prim, unsigned count);
bool FanIndices(unsigned count, const uint16_t *source,
                std::vector<uint16_t> &out);
bool CopyStreams(void *destination, unsigned fvf, const FRpVertexSrcDesc &src,
                 unsigned start, unsigned count);
void Affine(float *matrix, const float *source, bool flip);
void Transpose(float *dest, const float *source);
void Identity(float *dest);
} // namespace rp11
