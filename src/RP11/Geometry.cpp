#include "Geometry.h"
#include <algorithm>
#include <cstring>
namespace rp11 {
bool DescribeFvf(unsigned f, Layout &l) {
  l = {};
  unsigned pos = f & D3DFVF_POSITION_MASK;
  l.transformed = pos == D3DFVF_XYZRHW;
  if (pos == D3DFVF_XYZ)
    l.stride = 12;
  else if (l.transformed)
    l.stride = 16;
  else if (pos >= D3DFVF_XYZB1 && pos <= D3DFVF_XYZB5)
    l.stride = 12 + 4 * ((pos - D3DFVF_XYZB1) / 2 + 1);
  else
    return false;
  if (f & D3DFVF_NORMAL) {
    l.normal = l.stride;
    l.stride += 12;
  }
  if (f & D3DFVF_PSIZE)
    l.stride += 4;
  if (f & D3DFVF_DIFFUSE) {
    l.diffuse = l.stride;
    l.stride += 4;
  }
  if (f & D3DFVF_SPECULAR) {
    l.specular = l.stride;
    l.stride += 4;
  }
  l.texCount = (f & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
  if (l.texCount > 8)
    return false;
  static const unsigned dims[] = {2, 3, 4, 1};
  for (unsigned i = 0; i < l.texCount; i++) {
    l.tex[i] = l.stride;
    l.dims[i] = dims[(f >> (16 + i * 2)) & 3];
    l.stride += 4 * l.dims[i];
  }
  return true;
}
unsigned PrimitiveCount(unsigned p, unsigned n) {
  switch (p) {
  case 1:
    return n;
  case 2:
    return n / 2;
  case 3:
    return n > 1 ? n - 1 : 0;
  case 4:
    return n / 3;
  case 5:
  case 6:
    return n > 2 ? n - 2 : 0;
  default:
    return 0;
  }
}
bool FanIndices(unsigned count, const uint16_t *source,
                std::vector<uint16_t> &out) {
  if (count < 3 || count > 65536)
    return false;
  out.resize(size_t(count - 2) * 3);
  for (unsigned i = 1; i + 1 < count; i++) {
    out[(i - 1) * 3] = source ? source[0] : 0;
    out[(i - 1) * 3 + 1] = source ? source[i] : uint16_t(i);
    out[(i - 1) * 3 + 2] = source ? source[i + 1] : uint16_t(i + 1);
  }
  return true;
}
static const uint8_t *stream(const FRpVertexStream &s, unsigned index,
                             bool indexed) {
  if (!s.Base)
    return nullptr;
  if (indexed && s.IndexArray)
    index = s.IndexArray[index];
  return s.Base + size_t(s.Stride) * index;
}
bool CopyStreams(void *dest, unsigned f, const FRpVertexSrcDesc &s,
                 unsigned start, unsigned count) {
  Layout dst, src;
  if (!dest || !DescribeFvf(f, dst) || !DescribeFvf(s.SrcFvf, src))
    return false;
  if (start > ~0u - count)
    return false;
  if ((s.Flags & 6) == 6 && s.SrcFvf != f)
    return true; // legacy selector 6 is a no-op.
  auto out = static_cast<uint8_t *>(dest);
  bool indexed = (s.Flags & 4) != 0;
  for (unsigned i = start; i < start + count; i++) {
    auto d = out + size_t(i) * dst.stride;
    auto pos = stream(s.Position, i, indexed);
    if (!pos)
      return false;
    if ((s.Flags & 6) == 2 && s.SrcFvf == f) {
      std::memcpy(d, pos, dst.stride);
      continue;
    }
    std::memset(d, 0, dst.stride);
    std::memcpy(d, pos,
                std::min(dst.transformed ? 16u : 12u,
                         s.Position.ByteSize ? s.Position.ByteSize : 12u));
    if (dst.transformed && !src.transformed) {
      float one = 1;
      std::memcpy(d + 12, &one, 4);
    }
    if (dst.normal != ~0u) {
      auto a = stream(s.Normal, i, indexed);
      if (a)
        std::memcpy(d + dst.normal, a, 12);
    }
    if (dst.diffuse != ~0u) {
      auto a = stream(s.Diffuse, i, indexed);
      if (a)
        std::memcpy(d + dst.diffuse, a, 4);
      else
        std::memset(d + dst.diffuse, 255, 4);
    }
    for (unsigned t = 0; t < std::min(2u, dst.texCount); t++) {
      auto a = stream(s.Tex[t], i, indexed);
      if (a)
        std::memcpy(d + dst.tex[t], a,
                    std::min(dst.dims[t] * 4,
                             s.Tex[t].ByteSize ? s.Tex[t].ByteSize : 8u));
    }
  }
  return true;
}
void Identity(float *m) {
  std::memset(m, 0, 16 * sizeof(float));
  m[0] = m[5] = m[10] = m[15] = 1;
}
void Affine(float *m, const float *s, bool flip) {
  Identity(m);
  for (unsigned row = 0; row < 3; row++)
    for (unsigned col = 0; col < 3; col++)
      m[col * 4 + row] = s[row * 3 + col] * (flip && row == 2 ? -1.f : 1.f);
  for (unsigned i = 0; i < 3; i++)
    m[12 + i] = s[9 + i] * (flip && i == 2 ? -1.f : 1.f);
}
void Transpose(float *d, const float *s) {
  float temp[16];
  for (unsigned r = 0; r < 4; r++)
    for (unsigned c = 0; c < 4; c++)
      temp[r * 4 + c] = s[c * 4 + r];
  std::memcpy(d, temp, sizeof(temp));
}
} // namespace rp11
