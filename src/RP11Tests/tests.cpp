#include "../RP11/RP11.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
static void TestLog(int, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  vfprintf(stderr, fmt, args);
  va_end(args);
}
static unsigned checks = 0;
void require(bool ok, const char *msg) {
  ++checks;
  if (!ok)
    throw std::runtime_error(msg);
}
void good(GENRESULT hr, const char *msg) {
  if (hr < 0) {
    std::cerr << "HRESULT: " << std::hex << hr << std::dec << "\n";
  }
  require(hr >= 0, msg);
}
struct Vertex {
  float x, y, z, rhw;
  uint32_t color, specular;
  float u, v;
};
std::vector<uint8_t> pixels(FDirectX11 &r) {
  std::vector<uint8_t> p;
  good(r.Readback(p), "readback");
  return p;
}
void solid(FDirectX11 &r, uint32_t color, unsigned prim = 6) {
  Vertex v[] = {{-.5f, -.5f, .5f, 1, color, 0, 0, 0},
                {15.5f, -.5f, .5f, 1, color, 0, 1, 0},
                {15.5f, 15.5f, .5f, 1, color, 0, 1, 1},
                {-.5f, 15.5f, .5f, 1, color, 0, 0, 1}};
  good(r.DrawPrimitive(prim, 0x1c4, v, 4, nullptr), "screen quad");
}
void reset(FDirectX11 &r) {
  good(r.ResetRenderStatesToDefaults(), "reset");
  good(r.SetRenderState(D3DRS_ZENABLE, 0), "depth off");
  good(r.SetTextureStageTexture(0, nullptr), "unbind");
  r.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_DISABLE);
  r.SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
  good(r.SetPipelineState(8, 0xff000000), "clear color");
  good(r.ClearBuffers(3, nullptr), "clear");
}
void put32(std::vector<uint8_t> &v, size_t at, uint32_t n) {
  std::memcpy(v.data() + at, &n, 4);
}
void codecTests() {
  rp11::Layout l;
  require(rp11::DescribeFvf(0x142, l) && l.stride == 24 && l.diffuse == 12 &&
              l.tex[0] == 16,
          "FVF 142");
  require(rp11::DescribeFvf(0x1c4, l) && l.stride == 32 && l.transformed,
          "FVF 1c4");
  require(rp11::DescribeFvf(0x112, l) && l.stride == 32 && l.normal == 12,
          "FVF 112");
  require(!rp11::DescribeFvf(0, l), "invalid FVF");
  std::vector<uint16_t> fan;
  uint16_t ix[] = {4, 3, 2, 1};
  require(rp11::FanIndices(4, ix, fan) &&
              fan == std::vector<uint16_t>({4, 3, 2, 4, 2, 1}),
          "indexed fan winding");
  for (unsigned pf = 2; pf <= 8; pf++) {
    std::vector<uint8_t> raw, bgra;
    uint8_t source[] = {255, 0, 0,   255, 0,   255, 0,   255,
                        0,   0, 255, 255, 255, 255, 255, 0};
    require(rp11::FromBgra(pf, 2, 2, source, 8, raw), "encode legacy format");
    require(rp11::ToBgra(pf, 2, 2, rp11::RowPitch(pf, 2), raw.data(), nullptr,
                         bgra),
            "decode legacy format");
    require(bgra[0] == 255 && bgra[5] == 255 && bgra[10] == 255,
            "legacy channels");
  }
  std::vector<uint8_t> tga(18 + 12);
  tga[2] = 2;
  tga[12] = 2;
  tga[14] = 2;
  tga[16] = 24;
  tga[17] = 32;
  uint8_t tex[] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255};
  std::memcpy(tga.data() + 18, tex, 12);
  rp11::Image im;
  std::string error;
  require(rp11::DecodeImage(tga.data(), tga.size(), im, error) &&
              im.width == 2 && im.levels[0].bytes[0] == 255,
          "TGA top origin");
  tga[17] = 0;
  require(rp11::DecodeImage(tga.data(), tga.size(), im, error) &&
              im.levels[0].bytes[2] == 255,
          "TGA bottom origin");
  require(!rp11::DecodeImage(tga.data(), 19, im, error), "TGA truncation");
  tga.resize(22);
  tga[2] = 10;
  tga[17] = 32;
  tga[18] = 131;
  tga[19] = 7;
  tga[20] = 8;
  tga[21] = 9;
  require(rp11::DecodeImage(tga.data(), tga.size(), im, error) &&
              im.levels[0].bytes[12] == 7,
          "TGA RLE");
  tga[18] = 255;
  require(!rp11::DecodeImage(tga.data(), tga.size(), im, error),
          "TGA RLE overrun");
  std::vector<uint8_t> dds(136);
  put32(dds, 0, 0x20534444);
  put32(dds, 4, 124);
  put32(dds, 8, 0x81007);
  put32(dds, 12, 4);
  put32(dds, 16, 4);
  put32(dds, 20, 8);
  put32(dds, 28, 1);
  put32(dds, 76, 32);
  put32(dds, 80, 4);
  put32(dds, 84, 0x31545844);
  put32(dds, 108, 0x1000);
  require(rp11::DecodeImage(dds.data(), dds.size(), im, error) && im.pf == 10 &&
              im.levels[0].bytes.size() == 8,
          "DDS BC1");
  require(!rp11::DecodeImage(dds.data(), 135, im, error), "DDS truncation");
  std::vector<uint8_t> decoded;
  dds[128] = 0;
  dds[129] = 0xf8;
  require(rp11::ToBgra(10, 4, 4, 8, dds.data() + 128, nullptr, decoded) &&
              decoded[2] == 255,
          "BC1 decompression");
  put32(dds, 112, 0xfe00);
  dds.resize(128 + 6 * 8);
  require(rp11::DecodeImage(dds.data(), dds.size(), im, error) &&
              im.faces == 6 && im.levels.size() == 6,
          "DDS cubemap faces");
  put32(dds, 112, 0x600);
  require(!rp11::DecodeImage(dds.data(), dds.size(), im, error),
          "partial cubemap rejected");
  float m[16], a[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  rp11::Affine(m, a, true);
  require(m[0] == 1 && m[4] == 2 && m[2] == -7 && m[14] == -12,
          "DA transform transpose and Z flip");
  float positions[][3] = {{1, 2, 3}, {4, 5, 6}};
  unsigned colors[] = {0xff00ff00, 0xffff0000};
  unsigned long order[] = {1, 0};
  FRpVertexSrcDesc streams{};
  streams.Flags = 6;
  streams.SrcFvf = 0x42;
  streams.Position = {reinterpret_cast<const uint8_t *>(positions), 12, 12,
                      order, 2};
  streams.Diffuse = {reinterpret_cast<const uint8_t *>(colors), 4, 4, order, 2};
  struct ColoredPosition {
    float x, y, z;
    unsigned color;
  } converted[2]{};
  require(rp11::CopyStreams(converted, 0x42, streams, 0, 2),
          "indexed independent streams");
  require(converted[0].x == 4 && converted[0].color == 0xffff0000 &&
              converted[1].x == 1,
          "indexed streams preserve independent color data");
}
void modernDdsTests(FDirectX11 &renderer) {
  constexpr unsigned header = 148;
  constexpr unsigned mipBytes[] = {64, 16, 16, 16};
  for (const auto &format : {
           std::pair{DXGI_FORMAT_BC5_UNORM, rp11::PixelBC5},
           std::pair{DXGI_FORMAT_BC7_UNORM, rp11::PixelBC7},
           std::pair{DXGI_FORMAT_BC7_UNORM_SRGB, rp11::PixelBC7Srgb}}) {
    std::vector<uint8_t> dds(header + 112);
    std::memcpy(dds.data(), "DDS ", 4);
    put32(dds, 4, 124);
    put32(dds, 12, 8);
    put32(dds, 16, 8);
    put32(dds, 28, 4);
    put32(dds, 76, 32);
    put32(dds, 80, 4);
    std::memcpy(dds.data() + 84, "DX10", 4);
    put32(dds, 128, format.first);
    put32(dds, 132, D3D11_RESOURCE_DIMENSION_TEXTURE2D);
    put32(dds, 140, 1);
    for (size_t i = header; i < dds.size(); ++i)
      dds[i] = static_cast<uint8_t>(i);
    rp11::Image image;
    std::string error;
    require(!rp11::DecodeImage(dds.data(), header - 1, image, error),
            "DX10 header truncation rejected");
    require(!rp11::DecodeImage(dds.data(), dds.size() - 1, image, error),
            "DX10 last mip truncation rejected");
    put32(dds, 140, 2);
    require(!rp11::DecodeImage(dds.data(), dds.size(), image, error),
            "DX10 arrays rejected");
    put32(dds, 140, 1);
    require(rp11::DecodeImage(dds.data(), dds.size(), image, error) &&
                image.pf == format.second && image.levels.size() == 4,
            "DX10 block format and mip count");
    void *handle = nullptr;
    good(renderer.LoadMemory(static_cast<unsigned>(dds.size()), dds.data(),
                             &handle), "DX10 DDS upload");
    size_t offset = header;
    for (unsigned mip = 0; mip < 4; ++mip) {
      FRpTextureLock lock{};
      good(renderer.LockTexture(handle, mip, &lock), "DX10 mip readback");
      require(lock.Format == format.second &&
                  std::memcmp(lock.Pixels, dds.data() + offset, mipBytes[mip]) == 0,
              "DX10 mip bytes survive upload");
      good(renderer.UnlockTexture(handle, mip), "DX10 mip unlock");
      offset += mipBytes[mip];
    }
    good(renderer.DestroyTexture(handle), "DX10 texture release");
  }
}
void gpuTests() {
  FDirectX11 r;
  good(r.CreateHeadless(16, 16), "WARP headless device");
  modernDdsTests(r);
  reset(r);
  r.SetWorldQuality(4, 16);
  r.BeginWorldPass();
  solid(r, 0xff00ff00);
  ID3D11RenderTargetView *rawView = nullptr;
  r.GetNativeContext()->OMGetRenderTargets(1, &rawView, nullptr);
  require(rawView != nullptr, "world target bound");
  ComPtr<ID3D11RenderTargetView> worldView;
  worldView.Attach(rawView);
  D3D11_RENDER_TARGET_VIEW_DESC viewDesc{};
  worldView->GetDesc(&viewDesc);
  require(viewDesc.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2DMS,
          "world target multisampled");
  r.EndWorldPass();
  r.EndWorldPass();
  require(pixels(r)[1] == 255, "world color resolved before HUD");
  solid(r, 0xffff0000);
  rawView = nullptr;
  r.GetNativeContext()->OMGetRenderTargets(1, &rawView, nullptr);
  require(rawView != nullptr, "HUD target bound");
  ComPtr<ID3D11RenderTargetView> hudView;
  hudView.Attach(rawView);
  hudView->GetDesc(&viewDesc);
  require(viewDesc.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D,
          "HUD target single sampled");
  require(pixels(r)[2] == 255, "HUD color after resolve");
  for (const unsigned samples : {1u, 4u}) {
    reset(r);
    r.SetWorldColor(true, 0.15f);
    r.SetWorldQuality(samples, 16);
    r.BeginWorldPass();
    solid(r, 0xff400000);
    r.EndWorldPass();
    const auto mapped = pixels(r);
    require(mapped[2] >= 63 && mapped[2] <= 65 && mapped[1] == 0 && mapped[0] == 0,
            "legacy midtone is preserved in the Modern world target");
    solid(r, 0xff008000);
    require(pixels(r)[1] == 128, "HDR leaves subsequent HUD color exact");
  }
  r.SetWorldColor(false, 0);
  r.SetWorldQuality(1, 1);
  r.BeginWorldPass();
  r.EndWorldPass();
  // Production TextureLibrary requests classes, not concrete pixel formats.
  for (unsigned requested : {15u, 16u, 19u, 20u, 21u}) {
    unsigned selected = requested, inputFormat = 7;
    void *texture = nullptr;
    good(r.CreateTexture(1, 1, &selected, 1, 0, &texture), "DA format class");
    require(selected == 7 && texture, "class resolves to BGRA8");
    uint32_t pixel = 0x80402010;
    good(r.SetTextureLevelData(texture, 0, 1, 1, 4, &inputFormat, &pixel,
                               nullptr, nullptr), "class texture upload");
    FRpTextureLock lock{};
    good(r.LockTexture(texture, 0, &lock), "class texture readback");
    require(lock.Format == 7 && *static_cast<uint32_t *>(lock.Pixels) == pixel,
            "class preserves color and alpha");
    good(r.UnlockTexture(texture, 0), "class texture unlock");
    good(r.DestroyTexture(texture), "class texture release");
  }
  float translate[] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0};
  float rotate[] = {0, -1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0};
  float composed[12];
  r.SetWorld(translate);
  r.SetView(rotate);
  good(r.GetModelview(composed), "get composed transform");
  require(composed[9] == 0 && composed[10] == 1 && composed[1] == -1,
          "modelview is DA View times World");
  float identity[] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
  r.SetModelview(identity);
  float projection[16];
  r.SetPerspective(45, 2, 1, 100);
  r.GetProjection(projection);
  require(std::abs(projection[0] - .5f) < .0001f &&
              std::abs(projection[5] - 1.f) < .0001f,
          "legacy half-angle perspective");
  r.SetOrtho(-1, 1, -1, 1, 0, 2);
  r.GetProjection(projection);
  require(projection[10] == 1, "legacy orthographic depth");
  reset(r);
  solid(r, 0xffff0000);
  auto p = pixels(r);
  require(p[2] == 255 && p[0] == 0 && p[(16 * 16 - 1) * 4 + 2] == 255,
          "pixel-centre full quad/red channels");
  RECT leftHalf{0, 0, 8, 16};
  r.SetPipelineState(8, 0xff00ff00);
  good(r.ClearBuffers(1, &leftHalf), "rectangular color clear");
  p = pixels(r);
  require(p[1] == 255 && p[8 * 4 + 2] == 255,
          "clear preserves pixels outside rectangle");
  // Clear only left depth to zero; geometry at .5 then fails on that half.
  r.SetPipelineState(9, 0);
  good(r.ClearBuffers(2, &leftHalf), "rectangular depth clear");
  r.SetRenderState(D3DRS_ZENABLE, 1);
  r.SetRenderState(D3DRS_ZFUNC, D3DCMP_LESS);
  solid(r, 0xff0000ff);
  p = pixels(r);
  require(p[1] == 255 && p[8 * 4] == 255,
          "rectangular depth preserves outside depth and color");
  r.SetPipelineState(9, 0x3f800000);
  r.SetPipelineState(10, 0);
  good(r.ClearBuffers(4, nullptr), "clear stencil baseline");
  r.SetPipelineState(10, 7);
  good(r.ClearBuffers(4, &leftHalf), "rectangular stencil clear");
  r.SetRenderState(D3DRS_ZENABLE, 0);
  r.SetRenderState(D3DRS_STENCILENABLE, 1);
  r.SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
  r.SetRenderState(D3DRS_STENCILREF, 7);
  solid(r, 0xffff0000);
  p = pixels(r);
  require(p[2] == 255 && p[8 * 4] == 255,
          "rectangular stencil limits subsequent draw");
  reset(r);
  r.SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
  r.SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
  r.SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
  solid(r, 0x80ff0000);
  p = pixels(r);
  require(p[2] >= 127 && p[2] <= 129, "source-alpha blend");
  reset(r);
  r.SetRenderState(D3DRS_ALPHATESTENABLE, 1);
  r.SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
  r.SetRenderState(D3DRS_ALPHAREF, 200);
  solid(r, 0x80ff0000);
  p = pixels(r);
  require(p[2] == 0, "alpha rejection");
  solid(r, 0xffff0000);
  p = pixels(r);
  require(p[2] == 255, "alpha acceptance");
  unsigned pf = 6;
  void *atlas = nullptr;
  good(r.CreateTexture(2, 2, &pf, 1, 0, &atlas), "create 1555 atlas");
  uint16_t initial[] = {0xfc00, 0x83e0, 0x801f, 0xffff};
  good(r.SetTextureLevelData(atlas, 0, 2, 2, 4, &pf, initial, nullptr, nullptr),
       "seed atlas");
  require(r.CpuTextureBytes() == 0, "unlocked texture has no CPU copy");
  FRpTextureLock lock{};
  good(r.LockTexture(atlas, 0, &lock), "read existing atlas");
  require(lock.Format == 6 && lock.Pitch == 4 &&
              static_cast<uint16_t *>(lock.Pixels)[0] == 0xfc00 &&
              static_cast<uint16_t *>(lock.Pixels)[1] == 0x83e0,
          "first lock retains uploaded glyphs");
  static_cast<uint16_t *>(lock.Pixels)[3] = 0x801f;
  good(r.UnlockTexture(atlas, 0), "atlas update");
  good(r.LockTexture(atlas, 0, &lock), "second atlas lock");
  require(static_cast<uint16_t *>(lock.Pixels)[0] == 0xfc00 &&
              static_cast<uint16_t *>(lock.Pixels)[3] == 0x801f,
          "partial update preserves earlier glyphs");
  good(r.UnlockTexture(atlas, 0), "second unlock");
  require(r.CpuTextureBytes() == 8, "one retained shadow");
  reset(r);
  good(r.SetTextureStageTexture(0, atlas), "bind atlas");
  r.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  r.SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
  solid(r, 0xffffffff);
  p = pixels(r);
  const unsigned midRed = p[(4 * 16 + 7) * 4 + 2];
  require(midRed > 40 && midRed < 215, "default magnification blends adjacent texels");
  r.SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
  solid(r, 0xffffffff);
  p = pixels(r);
  require(p[2] == 255 && p[(15 * 16 + 15) * 4] == 255, "point filter samples atlas colors");
  good(r.DestroyTexture(atlas), "destroy atlas");
  require(r.CpuTextureBytes() == 0, "shadow released");
  // P8 conversion uses the last palette argument, exactly like RP8.
  pf = 7;
  void *indexed = nullptr;
  good(r.CreateTexture(1, 1, &pf, 1, 0, &indexed), "palette destination");
  uint8_t colorIndex = 2, palette[768]{};
  palette[6] = 255;
  unsigned srcPf = 1;
  good(r.SetTextureLevelData(indexed, 0, 1, 1, 1, &srcPf, &colorIndex, nullptr,
                             palette),
       "P8 upload");
  good(r.LockTexture(indexed, 0, &lock), "palette readback");
  require(static_cast<uint8_t *>(lock.Pixels)[2] == 255, "palette RGB order");
  r.UnlockTexture(indexed, 0);
  r.DestroyTexture(indexed);
  reset(r);
  unsigned *vb = nullptr;
  good(r.CreateVb(0x1c4, 4, &vb, 0x200), "create VB");
  unsigned offset = 0;
  void *data;
  good(r.LockVb(vb, &offset, &data, 4), "lock VB");
  Vertex quad[] = {{-.5f, -.5f, .5f, 1, 0xff00ff00, 0, 0, 0},
                   {15.5f, -.5f, .5f, 1, 0xff00ff00, 0, 1, 0},
                   {15.5f, 15.5f, .5f, 1, 0xff00ff00, 0, 1, 1},
                   {-.5f, 15.5f, .5f, 1, 0xff00ff00, 0, 0, 1}};
  std::memcpy(data, quad, sizeof(quad));
  r.UnlockVb(vb);
  uint16_t indices[] = {0, 1, 2, 0, 2, 3};
  good(r.DrawIndexedPrimitiveVb(4, vb, offset, 4, indices, 6, 0),
       "indexed VB draw");
  p = pixels(r);
  require(p[1] == 255 && p[2] == 0, "VB pixels");
  offset = 0;
  good(r.LockVb(vb, &offset, &data, 4), "VB wrap");
  require(offset == 0, "dynamic VB wraps");
  r.UnlockVb(vb);
  void *h = vb;
  r.DestroyVb(&h);
  // Selected stream/index path.
  unsigned *ib = nullptr;
  good(r.CreateVb(0x1c4, 4, &vb, 0), "static VB");
  offset = 0;
  good(r.LockVb(vb, &offset, &data, 4), "static VB lock");
  std::memcpy(data, quad, sizeof(quad));
  r.UnlockVb(vb);
  good(r.CreateIb(6, &ib, 0), "create IB");
  offset = 0;
  good(r.CopyIndices(ib, &offset, indices, 6), "copy indices");
  r.SelectVb(vb);
  r.SelectIb(ib, 0, 0, 0);
  good(r.DrawIndexedPrimitive(4, 0, 4, 0, 6), "selected indexed draw");
  uint16_t tail[] = {1, 2, 3};
  offset = 0;
  good(r.CopyIndices(ib, &offset, tail, 3), "nonzero minimum indices");
  good(r.DrawIndexedPrimitive(4, 1, 3, 0, 3), "nonzero minimum vertex range");
  require(r.DrawIndexedPrimitive(4, 2, 2, 0, 3) < 0,
          "reject index outside declared range");
  h = ib;
  r.DestroyIb(&h);
  h = vb;
  r.DestroyVb(&h);
  // Match Win3D's immediate-mode path: Copy/Select with the current-pool
  // sentinel.
  void *current = reinterpret_cast<void *>(~uintptr_t(0));
  FRpVertexSrcDesc desc{};
  desc.Flags = 2;
  desc.SrcFvf = 0x1c4;
  desc.SrcCount = 4;
  desc.Position = {reinterpret_cast<const uint8_t *>(quad), 16, sizeof(Vertex),
                   nullptr, 4};
  unsigned pooledOffset = 0, indexOffset = 0;
  good(r.CopyVertices(current, &pooledOffset, &desc, 0, 4),
       "immediate pooled vertex copy");
  good(r.CopyIndices(current, &indexOffset, indices, 6),
       "immediate scratch index copy");
  good(r.SelectVb(current), "select current pooled VB");
  good(r.SelectIb(current, pooledOffset, 0, 0), "select current scratch IB");
  good(r.DrawIndexedPrimitive(4, 0, 4, indexOffset, 6), "immediate menu draw");
  p = pixels(r);
  require(p[1] == 255, "immediate menu pixels");
  // Match the screen-quad manager path: locking selects the stream implicitly.
  for (unsigned repeat = 0; repeat < 3; ++repeat) {
    reset(r);
    require(r.SelectVb(nullptr) < 0, "clearing the stream reports no selected VB");
    FVertexMemoryLock memory{};
    good(r.LockVertexMemory(0x1c4, 4, &memory), "screen-quad manager lock");
    std::memcpy(memory.Vertices, quad, sizeof(quad));
    good(r.UnlockVertexMemory(&memory), "screen-quad manager unlock");
    indexOffset = 0;
    good(r.CopyIndices(current, &indexOffset, indices, 6), "screen-quad indices");
    good(r.SelectIb(current, memory.Listing.BaseVertex, 0, 0), "screen-quad base vertex");
    good(r.DrawIndexedPrimitive(4, 0, 4, indexOffset, 6), "manager implicitly selects VB");
    p = pixels(r);
    require(p[1] == 255, "screen-quad manager draw reaches pixels");
  }
  unsigned *pooled = nullptr, *again = nullptr;
  good(r.CreateVb(0x1c4, 4, &pooled, 1), "create pooled VB");
  good(r.CreateVb(0x1c4, 4, &again, 1), "reuse pooled VB");
  require(pooled == again, "FVF pool shares allocation");
  offset = 0;
  good(r.LockVb(pooled, &offset, &data, 4), "lock pooled VB");
  unsigned relativeOffset = 0;
  good(r.CopyVertices(pooled, &relativeOffset, &desc, 0, 4),
       "copy within locked VB");
  require(std::memcmp(data, quad, sizeof(quad)) == 0, "locked copy bytes");
  good(r.UnlockVb(pooled), "caller retains lock ownership");
  good(r.VbMgrReleaseAll(), "release pools");
  // Compile and execute the remaining untransformed menu/material layouts.
  for (unsigned f : {0x42u, 0x112u, 0x142u, 0x212u, 0x252u}) {
    rp11::Layout layout;
    require(rp11::DescribeFvf(f, layout), "layout");
    std::vector<uint8_t> v(size_t(layout.stride) * 3);
    float points[][3] = {{-1, -1, 0}, {0, 1, 0}, {1, -1, 0}};
    for (unsigned i = 0; i < 3; i++) {
      std::memcpy(v.data() + size_t(i) * layout.stride, points[i], 12);
      if (layout.diffuse != ~0u)
        std::memset(v.data() + size_t(i) * layout.stride + layout.diffuse, 255,
                    4);
    }
    good(r.DrawPrimitive(4, f, v.data(), 3, nullptr), "FVF variant draw");
  }
  // Cross the upload ring capacity repeatedly; earlier allocations must not be
  // overwritten in flight.
  reset(r);
  for (unsigned i = 0; i < 10000; i++)
    solid(r, i == 9999 ? 0xff0000ff : 0xffff0000);
  p = pixels(r);
  require(p[0] == 255 && p[2] == 0, "ring wrap final pixels");
  good(r.ShutdownPipeline(), "shutdown");
  require(r.CpuTextureBytes() == 0, "shutdown released shadows");
}
void advancedTests();
void captureGraphicsPanels(const std::filesystem::path &, bool software, const std::filesystem::path &);
int main(int argc, char **argv) {
  try {
    FDUMP = &TestLog;
    codecTests();
    gpuTests();
    advancedTests();
    if ((argc == 3 || argc == 4) && (std::strcmp(argv[1], "--graphics-capture") == 0 ||
                      std::strcmp(argv[1], "--graphics-capture-hw") == 0)) {
      captureGraphicsPanels(argv[2], std::strcmp(argv[1], "--graphics-capture") == 0,
                            argc == 4 ? std::filesystem::path(argv[3]) : std::filesystem::path{});
    } else if (argc > 1) {
      unsigned n = 0;
      for (auto &e : std::filesystem::directory_iterator(argv[1])) {
        if (!e.is_regular_file())
          continue;
        std::ifstream f(e.path(), std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), {});
        rp11::Image im;
        std::string error;
        if (!rp11::DecodeImage(data.data(), data.size(), im, error))
          throw std::runtime_error(e.path().string() + ": " + error);
        ++n;
      }
      std::cout << "Image corpus: " << n << " decoded\n";
    }
    std::cout << "PASS: " << checks
              << " checks; WARP offscreen only, no window/game/capture.\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
  }
}
