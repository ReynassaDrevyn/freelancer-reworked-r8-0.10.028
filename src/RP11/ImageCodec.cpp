#include "ImageCodec.h"
#include <algorithm>
#include <cstring>
#include <dxgiformat.h>
#include <limits>
namespace rp11 {
unsigned PixelBytes(unsigned pf) {
  static const unsigned b[] = {0, 1, 3, 2, 2, 2, 2, 4, 4};
  return pf < 9 ? b[pf] : 0;
}
unsigned BlockBytes(unsigned pf) {
  if (pf == 10)
    return 8;
  if ((pf >= 11 && pf <= 14) || pf == PixelBC5 || pf == PixelBC7 ||
      pf == PixelBC7Srgb)
    return 16;
  return 0;
}
unsigned RowPitch(unsigned pf, unsigned w) {
  const unsigned blockBytes = BlockBytes(pf);
  return blockBytes ? ((w + 3) / 4) * blockBytes : w * PixelBytes(pf);
}
unsigned Rows(unsigned pf, unsigned h) {
  return BlockBytes(pf) ? (h + 3) / 4 : h;
}
static uint16_t u16(const uint8_t *p) {
  return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
static uint32_t u32(const uint8_t *p) {
  return uint32_t(u16(p)) | (uint32_t(u16(p + 2)) << 16);
}
bool ToBgra(unsigned pf, unsigned w, unsigned h, unsigned pitch,
            const void *pixels, const uint8_t *palette,
            std::vector<uint8_t> &out) {

  if (pf >= 10 && pf <= 14) {
    if (!pixels || !w || !h || w > 16384 || h > 16384 ||
        pitch < RowPitch(pf, w))
      return false;
    out.resize(size_t(w) * h * 4);
    auto data = static_cast<const uint8_t *>(pixels);
    unsigned blockBytes = pf == 10 ? 8 : 16;
    for (unsigned by = 0; by < (h + 3) / 4; by++)
      for (unsigned bx = 0; bx < (w + 3) / 4; bx++) {
        auto block = data + size_t(by) * pitch + bx * blockBytes;
        auto color = block + (pf == 10 ? 0 : 8);
        unsigned c0 = u16(color), c1 = u16(color + 2);
        uint8_t colors[4][4]{};
        auto unpack = [](unsigned v, uint8_t *c) {
          c[0] = uint8_t((v & 31) * 255 / 31);
          c[1] = uint8_t(((v >> 5) & 63) * 255 / 63);
          c[2] = uint8_t(((v >> 11) & 31) * 255 / 31);
          c[3] = 255;
        };
        unpack(c0, colors[0]);
        unpack(c1, colors[1]);
        for (unsigned channel = 0; channel < 3; channel++) {
          if (c0 > c1 || pf != 10) {
            colors[2][channel] =
                uint8_t((2 * colors[0][channel] + colors[1][channel]) / 3);
            colors[3][channel] =
                uint8_t((colors[0][channel] + 2 * colors[1][channel]) / 3);
          } else
            colors[2][channel] = uint8_t(
                (unsigned(colors[0][channel]) + colors[1][channel]) / 2);
        }
        colors[2][3] = 255;
        colors[3][3] = (c0 > c1 || pf != 10) ? 255 : 0;
        uint64_t alphaBits = 0;
        uint8_t alpha[8]{};
        if (pf == 13 || pf == 14) {
          alpha[0] = block[0];
          alpha[1] = block[1];
          if (alpha[0] > alpha[1])
            for (unsigned a = 2; a < 8; a++)
              alpha[a] = uint8_t(((8 - a) * alpha[0] + (a - 1) * alpha[1]) / 7);
          else {
            for (unsigned a = 2; a < 6; a++)
              alpha[a] = uint8_t(((6 - a) * alpha[0] + (a - 1) * alpha[1]) / 5);
            alpha[6] = 0;
            alpha[7] = 255;
          }
          for (unsigned a = 0; a < 6; a++)
            alphaBits |= uint64_t(block[a + 2]) << (a * 8);
        }
        unsigned bits = u32(color + 4);
        for (unsigned y = 0; y < 4; y++)
          for (unsigned x = 0; x < 4; x++) {
            if (bx * 4 + x >= w || by * 4 + y >= h)
              continue;
            unsigned at = y * 4 + x;
            auto d = out.data() + (size_t(by * 4 + y) * w + bx * 4 + x) * 4;
            std::memcpy(d, colors[(bits >> (at * 2)) & 3], 4);
            if (pf == 11 || pf == 12)
              d[3] = uint8_t(((block[at / 2] >> ((at % 2) * 4)) & 15) * 17);
            else if (pf == 13 || pf == 14)
              d[3] = alpha[(alphaBits >> (at * 3)) & 7];
          }
      }
    return true;
  }
  unsigned b = PixelBytes(pf);
  if (!b || !pixels || pitch < w * b || !w || !h || w > 16384 || h > 16384 ||
      (pf == 1 && !palette))
    return false;
  out.resize(size_t(w) * h * 4);
  auto src = static_cast<const uint8_t *>(pixels);
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++) {
      const auto s = src + size_t(y) * pitch + x * b;
      auto d = out.data() + (size_t(y) * w + x) * 4;
      d[3] = 255;
      if (pf == 1) {
        auto c = palette + s[0] * 3;
        d[0] = c[2];
        d[1] = c[1];
        d[2] = c[0];
      } else if (pf == 2 || pf == 7 || pf == 8) {
        std::memcpy(d, s, 3);
        if (pf == 7)
          d[3] = s[3];
      } else {
        unsigned v = u16(s);
        if (pf == 3) {
          d[0] = (v & 31) * 255 / 31;
          d[1] = ((v >> 5) & 63) * 255 / 63;
          d[2] = ((v >> 11) & 31) * 255 / 31;
        } else if (pf == 5) {
          d[0] = (v & 15) * 17;
          d[1] = ((v >> 4) & 15) * 17;
          d[2] = ((v >> 8) & 15) * 17;
          d[3] = ((v >> 12) & 15) * 17;
        } else {
          d[0] = (v & 31) * 255 / 31;
          d[1] = ((v >> 5) & 31) * 255 / 31;
          d[2] = ((v >> 10) & 31) * 255 / 31;
          if (pf == 6)
            d[3] = (v & 32768) ? 255 : 0;
        }
      }
    }
  return true;
}
bool FromBgra(unsigned pf, unsigned w, unsigned h, const uint8_t *src,
              unsigned pitch, std::vector<uint8_t> &out) {
  unsigned b = PixelBytes(pf);
  if (!b || pf == 1 || !src || pitch < w * 4)
    return false;
  out.resize(size_t(w) * h * b);
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++) {
      auto s = src + size_t(y) * pitch + x * 4;
      auto d = out.data() + (size_t(y) * w + x) * b;
      if (pf == 2 || pf == 7 || pf == 8) {
        std::memcpy(d, s, 3);
        if (b == 4)
          d[3] = pf == 7 ? s[3] : 255;
      } else {
        unsigned v =
            pf == 3 ? ((s[2] >> 3) << 11) | ((s[1] >> 2) << 5) | (s[0] >> 3)
            : pf == 5
                ? ((s[3] >> 4) << 12) | ((s[2] >> 4) << 8) |
                      ((s[1] >> 4) << 4) | (s[0] >> 4)
                : ((pf == 6 && s[3] >= 128 ? 1 : 0) << 15) |
                      ((s[2] >> 3) << 10) | ((s[1] >> 3) << 5) | (s[0] >> 3);
        d[0] = uint8_t(v);
        d[1] = uint8_t(v >> 8);
      }
    }
  return true;
}
struct Cursor {
  const uint8_t *p;
  size_t left;
  const uint8_t *take(size_t n) {
    if (n > left)
      return nullptr;
    auto r = p;
    p += n;
    left -= n;
    return r;
  }
};
static bool dds(Cursor c, Image &im, std::string &err) {
  auto h = c.take(128);
  if (!h || u32(h + 4) != 124 || u32(h + 76) != 32) {
    err = "invalid DDS header";
    return false;
  }
  im.width = u32(h + 16);
  im.height = u32(h + 12);
  im.mips = std::max(1u, u32(h + 28));
  unsigned caps = u32(h + 112);
  im.faces = (caps & 0x200) ? 6 : 1;
  im.fileFormat = 4;
  if (!im.width || !im.height || im.width > 16384 || im.height > 16384 ||
      im.mips > 15 || (caps & 0x200000) ||
      (im.faces == 6 && ((caps & 0xfc00) != 0xfc00 || im.width != im.height))) {
    err = "unsupported DDS dimensions/faces";
    return false;
  }
  unsigned maxMips = 1;
  for (unsigned n = std::max(im.width, im.height); n > 1; n >>= 1)
    ++maxMips;
  if (im.mips > maxMips) {
    err = "invalid DDS mip count";
    return false;
  }
  unsigned flags = u32(h + 80), four = u32(h + 84), bits = u32(h + 88),
           rm = u32(h + 92), gm = u32(h + 96), bm = u32(h + 100),
           am = u32(h + 104);
  unsigned srcPf = 0;
  if (flags & 4) {
    constexpr unsigned dx10 = 'D' | ('X' << 8) | ('1' << 16) | ('0' << 24);
    if (four == dx10) {
      const auto *extended = c.take(20);
      // DDS_HEADER_DXT10: only one 2D texture or one complete cubemap.
      constexpr unsigned texture2D = 3;
      constexpr unsigned textureCube = 4;
      if (!extended || u32(extended + 4) != texture2D ||
          u32(extended + 12) != 1 ||
          bool(u32(extended + 8) & textureCube) != (im.faces == 6)) {
        err = "invalid or unsupported DDS DX10 header";
        return false;
      }
      switch (u32(extended)) {
      case DXGI_FORMAT_BC5_UNORM: srcPf = PixelBC5; break;
      case DXGI_FORMAT_BC7_UNORM: srcPf = PixelBC7; break;
      case DXGI_FORMAT_BC7_UNORM_SRGB: srcPf = PixelBC7Srgb; break;
      default: break;
      }
    } else if (four >= 0x31545844 && four <= 0x35545844 &&
               (four & 0xffffff) == 0x545844) {
      srcPf = 10 + ((four >> 24) - '1');
    }
  } else if (flags & 0x20)
    srcPf = 1;
  else if (bits == 32 && rm == 0xff0000 && gm == 0xff00 && bm == 255)
    srcPf = am ? 7 : 8;
  else if (bits == 24 && rm == 0xff0000 && gm == 0xff00 && bm == 255)
    srcPf = 2;
  else if (bits == 16 && rm == 0xf800 && gm == 0x7e0 && bm == 31)
    srcPf = 3;
  else if (bits == 16 && rm == 0x7c00 && gm == 0x3e0 && bm == 31)
    srcPf = am ? 6 : 4;
  else if (bits == 16 && rm == 0xf00 && gm == 0xf0 && bm == 15 && am == 0xf000)
    srcPf = 5;
  if (!srcPf) {
    err = "unsupported DDS format";
    return false;
  }
  std::vector<uint8_t> palette;
  if (srcPf == 1) {
    auto pal = c.take(1024);
    if (!pal) {
      err = "truncated DDS palette";
      return false;
    }
    palette.resize(768);
    for (unsigned i = 0; i < 256; i++) {
      palette[i * 3] = pal[i * 4];
      palette[i * 3 + 1] = pal[i * 4 + 1];
      palette[i * 3 + 2] = pal[i * 4 + 2];
    }
  }
  im.sourcePf = srcPf;
  im.pf = BlockBytes(srcPf) ? srcPf : 7;
  for (unsigned face = 0; face < im.faces; face++)
    for (unsigned mip = 0; mip < im.mips; mip++) {
      ImageLevel l;
      l.width = std::max(1u, im.width >> mip);
      l.height = std::max(1u, im.height >> mip);
      unsigned pitch = RowPitch(srcPf, l.width);
      if (mip == 0 && !BlockBytes(srcPf) && (u32(h + 8) & 8)) {
        unsigned specified = u32(h + 20);
        if (specified < pitch || specified > pitch + 65536) {
          err = "invalid DDS pitch";
          return false;
        }
        pitch = specified;
      }
      size_t bytes = size_t(pitch) * Rows(srcPf, l.height);
      auto data = c.take(bytes);
      if (!data) {
        err = "truncated DDS mip";
        return false;
      }
      l.pitch = RowPitch(im.pf, l.width);
      if (BlockBytes(srcPf))
        l.bytes.assign(data, data + bytes);
      else if (!ToBgra(srcPf, l.width, l.height, pitch, data,
                       palette.empty() ? nullptr : palette.data(), l.bytes))
        return false;
      im.levels.push_back(std::move(l));
    }
  return true;
}
static bool tga(Cursor c, Image &im, std::string &err) {
  auto h = c.take(18);
  if (!h) {
    err = "truncated TGA header";
    return false;
  }
  unsigned type = h[2], base = type & 7, bits = h[16], entryBits = h[7],
           first = u16(h + 3), entries = u16(h + 5);
  bool rle = (type & 8) != 0;
  im.width = u16(h + 12);
  im.height = u16(h + 14);
  im.mips = 1;
  im.pf = 7;
  im.fileFormat = 2;
  if (!im.width || !im.height || im.width > 16384 || im.height > 16384 ||
      !(type == 1 || type == 2 || type == 3 || type == 9 || type == 10 ||
        type == 11) ||
      ((h[17] & 0xc0) != 0) || !c.take(h[0])) {
    err = "unsupported TGA header";
    return false;
  }
  std::vector<uint8_t> pal;
  if (h[1]) {
    if (h[1] != 1 || (entryBits != 24 && entryBits != 32 && entryBits != 16) ||
        entries > 256 || first + entries > 256) {
      err = "unsupported TGA palette";
      return false;
    }
    unsigned stride = (entryBits + 7) / 8;
    auto b = c.take(size_t(entries) * stride);
    if (!b) {
      err = "truncated TGA palette";
      return false;
    }
    pal.resize(1024);
    for (unsigned i = 0; i < entries; i++) {
      auto d = pal.data() + (i + first) * 4;
      auto s = b + i * stride;
      if (stride == 2) {
        unsigned v = u16(s);
        d[0] = (v & 31) * 255 / 31;
        d[1] = ((v >> 5) & 31) * 255 / 31;
        d[2] = ((v >> 10) & 31) * 255 / 31;
        d[3] = (v & 32768) ? 255 : 0;
      } else {
        std::memcpy(d, s, 3);
        d[3] = stride == 4 ? s[3] : 255;
      }
    }
  }
  if ((base == 1 && (bits != 8 || pal.empty())) ||
      (base == 2 && bits != 16 && bits != 24 && bits != 32) ||
      (base == 3 && bits != 8)) {
    err = "unsupported TGA pixel depth";
    return false;
  }
  ImageLevel l;
  l.width = im.width;
  l.height = im.height;
  l.pitch = im.width * 4;
  l.bytes.resize(size_t(l.pitch) * im.height);
  size_t count = size_t(im.width) * im.height, at = 0;
  unsigned stride = (bits + 7) / 8;
  while (at < count) {
    unsigned run = 1;
    bool repeat = false;
    if (rle) {
      auto packet = c.take(1);
      if (!packet)
        return false;
      run = (*packet & 127) + 1;
      repeat = (*packet & 128) != 0;
    }
    if (run > count - at) {
      err = "TGA packet overrun";
      return false;
    }
    auto block = c.take(size_t(repeat ? 1 : run) * stride);
    if (!block) {
      err = "truncated TGA pixels";
      return false;
    }
    for (unsigned i = 0; i < run; i++, at++) {
      auto s = block + (repeat ? 0 : i) * stride;
      unsigned x = unsigned(at % im.width), y = unsigned(at / im.width);
      if (!(h[17] & 32))
        y = im.height - 1 - y;
      if (h[17] & 16)
        x = im.width - 1 - x;
      auto d = l.bytes.data() + size_t(y) * l.pitch + x * 4;
      if (base == 1) {
        if (s[0] < first || s[0] >= first + entries)
          return false;
        std::memcpy(d, pal.data() + s[0] * 4, 4);
      } else if (base == 3) {
        d[0] = d[1] = d[2] = s[0];
        d[3] = 255;
      } else if (bits == 16) {
        unsigned v = u16(s);
        d[0] = (v & 31) * 255 / 31;
        d[1] = ((v >> 5) & 31) * 255 / 31;
        d[2] = ((v >> 10) & 31) * 255 / 31;
        d[3] = (h[17] & 15) ? ((v & 32768) ? 255 : 0) : 255;
      } else {
        std::memcpy(d, s, 3);
        d[3] = bits == 32 ? s[3] : 255;
      }
    }
  }
  im.levels.push_back(std::move(l));
  return true;
}
bool DecodeImage(const void *data, size_t size, Image &out,
                 std::string &error) {
  out = {};
  error.clear();
  if (!data || size < 4) {
    error = "empty image";
    return false;
  }
  Image temp;
  Cursor c{static_cast<const uint8_t *>(data), size};
  bool ok = u32(c.p) == 0x20534444 ? dds(c, temp, error) : tga(c, temp, error);
  if (ok)
    out = std::move(temp);
  else if (error.empty())
    error = "malformed image";
  return ok;
}
} // namespace rp11
