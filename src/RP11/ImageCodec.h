#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace rp11 {
// Internal pixel formats for DDS DX10 assets. Keep them separate from DA
// texture format classes, which are supplied by the legacy TextureLibrary.
inline constexpr unsigned PixelBC5 = 0x100;
inline constexpr unsigned PixelBC7 = 0x101;
inline constexpr unsigned PixelBC7Srgb = 0x102;
unsigned BlockBytes(unsigned pf);
struct ImageLevel {
  unsigned width = 0, height = 0, pitch = 0;
  std::vector<uint8_t> bytes;
};
struct Image {
  unsigned width = 0, height = 0, mips = 0, faces = 1, pf = 7, sourcePf = 7,
           fileFormat = 0;
  std::vector<ImageLevel> levels;
};
unsigned PixelBytes(unsigned pf);
unsigned RowPitch(unsigned pf, unsigned width);
unsigned Rows(unsigned pf, unsigned height);
bool ToBgra(unsigned pf, unsigned w, unsigned h, unsigned pitch,
            const void *pixels, const uint8_t *rgbPalette,
            std::vector<uint8_t> &out);
bool FromBgra(unsigned pf, unsigned w, unsigned h, const uint8_t *bgra,
              unsigned pitch, std::vector<uint8_t> &out);
bool DecodeImage(const void *data, size_t size, Image &out, std::string &error);
} // namespace rp11
