#include "../RP11/RP11.h"
#include "../freelancer/Client/dev/OverlayModel.h"
#include "../thirdparty/imgui/backends/imgui_impl_dx11.h"
#include "../thirdparty/imgui/imgui.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <wincodec.h>
extern void require(bool, const char *);
extern void good(GENRESULT, const char *);
extern void reset(FDirectX11 &);
extern void solid(FDirectX11 &, uint32_t, unsigned);
extern std::vector<uint8_t> pixels(FDirectX11 &);
namespace {
unsigned bits(float f) {
  unsigned u;
  std::memcpy(&u, &f, 4);
  return u;
}
const float Identity[] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
struct LitVertex {
  float x, y, z, nx, ny, nz;
  unsigned color;
  float u, v;
};
void quad(FDirectX11 &r, unsigned color=~0u) {
  LitVertex v[] = {{-1, 1, -.5f, 0, 0, -1, color, 0, 0},
                   {1, 1, -.5f, 0, 0, -1, color, 1, 0},
                   {1, -1, -.5f, 0, 0, -1, color, 1, 1},
                   {-1, -1, -.5f, 0, 0, -1, color, 0, 1}};
  good(r.DrawPrimitive(6, 0x152, v, 4, nullptr), "lit quad");
}
void basic(FDirectX11 &r) {
  reset(r);
  r.SetRenderState(D3DRS_LIGHTING, 0);
  r.SetRenderState(D3DRS_FOGENABLE, 0);
  r.SetTextureStageTexture(1, nullptr);
  r.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  r.SetPipelineState(0, 1);
  r.SetPipelineState(6, 2);
  r.SetPipelineState(1, 1);
  r.SetModelview(Identity);
  float projection[16];
  rp11::Identity(projection);
  r.SetProjection(projection);
}
std::array<unsigned, 3> center(FDirectX11 &r) {
  auto p = pixels(r);
  size_t i = (8 * 16 + 8) * 4;
  return {p[i + 2], p[i + 1], p[i]};
}
void *texture(FDirectX11 &r, unsigned color) {
  unsigned pf = 7;
  void *h = nullptr;
  good(r.CreateTexture(1, 1, &pf, 1, 0, &h), "create stage texture");
  good(r.SetTextureLevelData(h, 0, 1, 1, 4, &pf, &color, nullptr, nullptr),
       "upload stage texture");
  return h;
}
void testDrawTrace(FDirectX11& r) {
  basic(r);
  auto* base = texture(r, 0xff305080);
  auto* carry = texture(r, 0xff401020);
  auto* emissive = texture(r, 0xffa0b0d0);
  static FPlaytestDrawState trace;
  FRpDrawMaterial facegroup{};
  facegroup.stages[1].colorOp = D3DTOP_ADD;
  facegroup.stages[1].textureBound = true;
  facegroup.stages[1].role = ERpDrawStageRole::Emissive;
  r.SetDrawTraceFrame(&trace);
  r.SetTextureStageTexture(0, base);
  r.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  r.SetTextureStageTexture(1, carry);
  r.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
  r.SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR);
  r.SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
  r.SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
  r.SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
  r.SetRenderState(D3DRS_ZENABLE, 0);
  r.SetDrawTraceMaterial("preceding-reflection", 20, nullptr);
  quad(r);

  // Force a stale stage for the first marked submit, then bind the intended
  // texture and stage for the second. Only the second changes the GPU state.
  r.SetDrawTraceMaterial("controlled-window", 21, &facegroup);
  quad(r);
  r.SetTextureStageTexture(1, emissive);
  r.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_ADD);
  r.SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 0);
  r.SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
  r.SetRenderState(D3DRS_ZENABLE, 1);
  r.SetRenderState(D3DRS_ZWRITEENABLE, 1);
  r.SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
  quad(r);
  r.SetDrawTraceFrame(nullptr);
  quad(r);

  require(trace.drawnCount == 2 && facegroup.drawCount == 2 && facegroup.firstDraw == 0,
          "trace retains both submitted draws of the selected facegroup only");
  const auto& stale = trace.drawn[0];
  const auto& corrected = trace.drawn[1];
  require(stale.preceding.index == 1 && stale.call.index == 2 && corrected.call.index == 3,
          "trace includes the immediately preceding draw and its index");
  require(std::strcmp(stale.preceding.material, "preceding-reflection") == 0 &&
              std::strcmp(stale.call.material, "controlled-window") == 0,
          "trace distinguishes the preceding and current materials");
  require(stale.call.stage1 && corrected.call.stage1 && stale.preceding.stage1 &&
              (stale.call.shaderKey & Rp11Stage1) && (corrected.call.shaderKey & Rp11Stage1),
          "trace uses the shader variant of each submitted draw");
  require(stale.preceding.stages[1].color[0] == D3DTOP_MODULATE2X &&
              stale.call.stages[1].color[0] == D3DTOP_MODULATE2X &&
              corrected.call.stages[1].color[0] == D3DTOP_ADD,
          "trace distinguishes carried-over stage 1 from the fresh ADD state");
  require(stale.preceding.stages[1].texCoord == D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR &&
              stale.call.stages[1].texCoord == stale.preceding.stages[1].texCoord &&
              corrected.call.stages[1].texCoord == 0,
          "trace captures effective coordinate selection");
  const auto& staleView = stale.call.stages[1];
  const auto& correctedView = corrected.call.stages[1];
  require(staleView.viewBound && correctedView.viewBound && staleView.textureId &&
              staleView.textureId == stale.preceding.stages[1].textureId &&
              correctedView.textureId && correctedView.textureId != staleView.textureId &&
              correctedView.viewFormat != DXGI_FORMAT_UNKNOWN,
          "trace reads the actual texture views supplied to the shader");
  require(stale.call.blend && stale.call.srcBlend == D3D11_BLEND_ONE &&
              stale.call.destBlend == D3D11_BLEND_ONE && !stale.call.depth &&
              !corrected.call.blend && corrected.call.depth && corrected.call.depthWrite &&
              corrected.call.depthFunc == D3D11_COMPARISON_LESS_EQUAL,
          "trace captures applied blend and depth state");

  std::cout << "DRAWN carry-over: #" << stale.preceding.index << ' ' << stale.preceding.material
            << " stage1 op " << stale.preceding.stages[1].color[0] << " view " << staleView.textureId
            << " -> #" << stale.call.index << ' ' << stale.call.material
            << " stage1 op " << stale.call.stages[1].color[0] << " view " << staleView.textureId
            << " -> #" << corrected.call.index << " stage1 op " << corrected.call.stages[1].color[0]
            << " view " << correctedView.textureId << "\n";
  r.DestroyTexture(emissive);
  r.DestroyTexture(carry);
  r.DestroyTexture(base);
}
void hostileOverlay(void *user) {
  auto r = static_cast<FDirectX11 *>(user);
  r->GetNativeContext()->IASetPrimitiveTopology(
      D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
  r->GetNativeContext()->PSSetShader(nullptr, nullptr, 0);
}
void imguiOverlay(void *) {
  ImGui_ImplDX11_NewFrame();
  auto &io = ImGui::GetIO();
  io.DisplaySize = ImVec2(16, 16);
  io.DeltaTime = 1.f / 60;
  ImGui::NewFrame();
  ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2(16, 16),
                                                IM_COL32(0, 255, 0, 255));
  ImGui::Render();
  ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}
std::vector<uint8_t> exportPixels(const wchar_t *file, unsigned width, unsigned height) {
  HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  struct ComScope {
    bool initialized;
    ~ComScope() {
      if (initialized)
        CoUninitialize();
    }
  } scope{SUCCEEDED(init)};
  ComPtr<IWICImagingFactory> f;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  good(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                        IID_PPV_ARGS(&f)),
       "WIC factory");
  good(f->CreateDecoderFromFilename(file, nullptr, GENERIC_READ,
                                    WICDecodeMetadataCacheOnLoad, &decoder),
       "decode generated export");
  good(decoder->GetFrame(0, &frame), "export frame");
  UINT w, h;
  frame->GetSize(&w, &h);
  require(w == width && h == height, "export dimensions");
  ComPtr<IWICFormatConverter> convert;
  good(f->CreateFormatConverter(&convert), "export converter");
  good(convert->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
                           WICBitmapDitherTypeNone, nullptr, 0,
                           WICBitmapPaletteTypeCustom),
       "convert export");
  std::vector<uint8_t> data(size_t(w) * h * 4);
  good(convert->CopyPixels(nullptr, w * 4, unsigned(data.size()), data.data()),
       "export pixels");
  return data;
}
void checkExport(const wchar_t *file, unsigned width, unsigned height) {
  const auto data = exportPixels(file, width, height);
  require(data[2] >= 126 && data[2] <= 130, "export gamma pixels");
}
void *loadFixtureTexture(FDirectX11 &r, const std::filesystem::path &path) {
  std::ifstream stream(path, std::ios::binary);
  const std::vector<char> bytes((std::istreambuf_iterator<char>(stream)), {});
  require(!bytes.empty(), "fixture texture exists");
  void *handle=nullptr;
  good(r.LoadMemory(static_cast<unsigned>(bytes.size()), bytes.data(), &handle), "load retail fixture texture");
  return handle;
}
double meanLuma(const std::vector<uint8_t> &pixels) {
  double sum=0;
  for (size_t i=0;i<pixels.size();i+=4)
    sum+=0.2126*pixels[i+2]+0.7152*pixels[i+1]+0.0722*pixels[i];
  return sum/(pixels.size()/4);
}
void captureCloudLayer(FDirectX11 &r, const std::filesystem::path &reference,
                       const std::filesystem::path &out) {
  auto *cloud=loadFixtureTexture(r,reference/"cloud.dds");
  std::vector<uint8_t> classic;
  for (bool modern : {false,true}) {
    basic(r);
    r.SetWorldColor(modern,0.045f);
    r.SetWorldQuality(1,1);
    r.BeginWorldPass();
    r.SetPipelineState(8,0xff315b86);
    good(r.ClearBuffers(3,nullptr),"planet base color");
    r.SetTextureStageTexture(0,cloud);
    r.SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    r.SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_MODULATE);
    r.SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    r.SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE);
    r.SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
    r.SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
    r.SetRenderState(D3DRS_ALPHABLENDENABLE,1);
    quad(r,0x80ffffff);
    r.EndWorldPass();
    auto data=pixels(r);
    if (!modern) classic=data;
    else {
      double difference=0;
      for(size_t i=0;i<data.size();i+=4)
        for(unsigned c=0;c<3;++c)
          difference+=std::abs(int(data[i+c])-int(classic[i+c]));
      difference/=(3.0*data.size()/4.0);
      std::cout << "Cloud mean absolute RGB channel difference: " << difference << " / 255\n";
      require(difference < 2.0,"blended planet color remains close to Classic");
    }
    const auto filename=out/(modern?"cloud-modern.png":"cloud-classic.png");
    good(r.PrintScreen(nullptr,filename.string().c_str()),"save blended planet fixture");
  }
  r.DestroyTexture(cloud);
}

struct CaptureFixtureResult {
  FRpPairedCaptureResult files;
  double requestMs = 0, submissionMs = 0, gpuMs = 0, maxPollMs = 0, totalMs = 0;
};

void drawEffects(FDirectX11& r, bool modern, bool dim = false) {
  basic(r);
  r.SetWorldQuality(modern ? 4u : 1u, modern ? 16u : 1u);
  r.SetWorldColor(modern,0.045f);
  good(r.BeginScene(), "begin additive test frame");
  r.BeginWorldPass();
  r.SetPipelineState(8, 0xff101020);
  good(r.ClearBuffers(3, nullptr), "clear additive test frame");
  r.SetTextureStageTexture(0,nullptr);
  r.SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG2);
  r.SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE);
  r.SetRenderState(D3DRS_ZENABLE,0);
  r.SetRenderState(D3DRS_ALPHABLENDENABLE,1);
  r.SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);
  r.SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE);
  // A bright core and a colored surround exercise headroom and bloom together.
  good(r.SetViewportRect(640,360,1280,720),"additive sprite viewport");
  quad(r,0xff492340);
  if (!dim) {
    good(r.SetViewportRect(960,540,640,360),"additive overlap viewport");
    for(unsigned i=0;i<5;++i) quad(r,0xffda589f);
  }
  good(r.SetViewportRect(0,0,2560,1440),"restore full viewport");
  r.EndWorldPass();
  good(r.EndScene(),"end additive test frame");
}

double elapsedMs(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
}

CaptureFixtureResult runPairedCapture(FDirectX11& r, const std::filesystem::path& prefix,
                                      bool compareSync) {
  auto* device = r.GetNativeDevice();
  auto* context = r.GetNativeContext();
  ComPtr<ID3D11Query> clock, begin, end;
  D3D11_QUERY_DESC query{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
  good(device->CreateQuery(&query,&clock),"pair GPU disjoint query");
  query.Query = D3D11_QUERY_TIMESTAMP;
  good(device->CreateQuery(&query,&begin),"pair GPU start query");
  good(device->CreateQuery(&query,&end),"pair GPU finish query");

  CaptureFixtureResult result{};
  const auto start = std::chrono::steady_clock::now();
  good(r.BeginPairedCapture(prefix.c_str()),"begin paired capture");
  result.requestMs = elapsedMs(start);
  context->Begin(clock.Get());
  context->End(begin.Get());
  for (bool modern : {false,true}) {
    drawEffects(r,modern);
    good(r.CopyPairedCaptureView(modern),"enqueue paired capture view");
    if (compareSync) {
      const auto path=prefix.wstring()+(modern?L"-sync-Modern.png":L"-sync-Classic.png");
      good(r.PrintScreen(nullptr,std::filesystem::path(path).string().c_str()),"sync PNG reference");
    }
  }
  context->End(end.Get());
  context->End(clock.Get());
  context->Flush(); // The fixture has no swap chain. Present submits the queue during play.
  result.submissionMs = elapsedMs(start);
  require(r.BeginPairedCapture(prefix.c_str())==HRESULT_FROM_WIN32(ERROR_BUSY),"busy capture rejected");
  for (;;) {
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
    const auto pollStart=std::chrono::steady_clock::now();
    const bool finished=r.PollPairedCapture(&result.files,false);
    result.maxPollMs=(std::max)(result.maxPollMs,elapsedMs(pollStart));
    if (finished) break;
    require(elapsedMs(start)<8000,"paired capture completes");
  }
  result.totalMs=elapsedMs(start);
  good(result.files.result[0],"Classic async PNG status");
  good(result.files.result[1],"Modern async PNG status");
  require(result.files.finishedQpc[0] && result.files.finishedQpc[1]>=result.files.finishedQpc[0],
          "PNG results carry completion times");
  D3D11_QUERY_DATA_TIMESTAMP_DISJOINT timestamps{};
  uint64_t beginTick=0,endTick=0;
  if (context->GetData(clock.Get(),&timestamps,sizeof(timestamps),D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK &&
      !timestamps.Disjoint && timestamps.Frequency &&
      context->GetData(begin.Get(),&beginTick,sizeof(beginTick),D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK &&
      context->GetData(end.Get(),&endTick,sizeof(endTick),D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK) {
    result.gpuMs=double(endTick-beginTick)*1000/timestamps.Frequency;
  }
  return result;
}

void testEffectsAndCapture(FDirectX11& r,const std::filesystem::path& out,bool software) {
  // Warm resources and measure parity independently of synchronous WIC cost.
  require(r.PairedCaptureStagingReady(),"staging exists before first capture");
  const auto first=runPairedCapture(r,out/"pair-first",false);
  const auto parity=out/"pair-parity";
  runPairedCapture(r,parity,true);
  for (const auto* suffix : {L"-Classic.png",L"-Modern.png"}) {
    const auto async=parity.wstring()+suffix;
    const auto sync=parity.wstring()+L"-sync"+suffix;
    require(exportPixels(async.c_str(),2560,1440)==exportPixels(sync.c_str(),2560,1440),
            "async and synchronous PNG pixels match");
  }

  for (bool modern : {false,true}) {
    drawEffects(r,modern);
    const auto image=pixels(r);
    size_t white=0,total=0;
    for (unsigned y=590;y<850;++y)
      for (unsigned x=1000;x<1550;++x) {
        const size_t i=(size_t(y)*2560+x)*4;
        white+=image[i]==255 && image[i+1]==255 && image[i+2]==255;
        ++total;
      }
    const double percent=100.0*white/total;
    std::cout << (modern?"Modern":"Classic") << " additive core white " << percent << "%\n";
    require(percent>=98,"bright additive pile-up reaches display white");
    drawEffects(r,modern,true);
    const auto path=out/(modern?"below-white-modern.png":"below-white-classic.png");
    good(r.PrintScreen(nullptr,path.string().c_str()),"save below-white additive fixture");
  }

  // Warm the actual HDR adaptation away from the default. A Classic draw
  // between the last live Modern frame and its F12 copy must preserve it.
  for (unsigned i=0; i<6; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    drawEffects(r,true,true);
  }
  const auto live = out/"exposure-live.png";
  drawEffects(r,true);
  good(r.PrintScreen(nullptr,live.string().c_str()),"capture adapted live Modern reference");
  const auto exposurePair = out/"pair-exposure";
  runPairedCapture(r,exposurePair,false);
  const auto captured = exposurePair.wstring()+L"-Modern.png";
  require(exportPixels(live.c_str(),2560,1440)==exportPixels(captured.c_str(),2560,1440),
          "comparison Modern image uses the displayed live exposure");

  const auto timing=runPairedCapture(r,out/"pair-timing",false);
  std::cout << "Paired capture request first " << first.requestMs << " ms, repeated "
            << timing.requestMs << " ms; first submission " << first.submissionMs << " ms\n";
  std::cout << "Paired capture CPU submission " << timing.submissionMs
            << " ms, GPU " << timing.gpuMs
            << " ms, max later CPU poll " << timing.maxPollMs
            << " ms, wait to both PNGs " << timing.totalMs << " ms\n";
  if (!software)
    require(timing.submissionMs<25 && timing.maxPollMs<25,"hardware capture CPU work stays below hitch threshold");
  good(r.BeginPairedCapture((out/"pair-cancel").c_str()),"start capture before resize");
  good(r.ResizeOffscreen(1280,720),"resize cancels unfinished readbacks");
  require(r.PairedCaptureStagingReady(),"resize prepares staging for the new size");
  FRpPairedCaptureResult cancelled{};
  require(r.PollPairedCapture(&cancelled,false) && FAILED(cancelled.result[0]) && FAILED(cancelled.result[1]),
          "resize reports file cancellation");
}
} // namespace
void captureGraphicsPanels(const std::filesystem::path &out, bool software,
                           const std::filesystem::path &reference) {
  std::filesystem::create_directories(out);
  FDirectX11 r;
  const auto directory = std::filesystem::absolute(out).wstring();
  require(SetEnvironmentVariableW(L"FL_PLAYTEST_DIR", directory.c_str()) != FALSE,
          "set fixture analyzer directory");
  {
    std::ofstream marker(out / "managed.txt");
    marker << "Freelancer native diagnostics v1\n";
    require(bool(marker), "write fixture analyzer marker");
  }
  require(FlAnalyzerInitialize(2), "initialize fixture analyzer");
  struct CaptureGuard { ~CaptureGuard() { FlAnalyzerShutdown(); } } captureGuard;
  r.SetWarmupPath("DATA_EXTRA/SHADERS/ffp/prewarm.txt");
  good(r.CreateHeadless(2560, 1440, software), "1440p material fixture device");
  ComPtr<IDXGIDevice> device;
  ComPtr<IDXGIAdapter> adapter;
  DXGI_ADAPTER_DESC info{};
  good(r.GetNativeDevice()->QueryInterface(IID_PPV_ARGS(&device)), "fixture DXGI device");
  good(device->GetAdapter(&adapter), "fixture DXGI adapter");
  good(adapter->GetDesc(&info), "fixture adapter description");
  std::wcout << L"Adapter: " << info.Description << L"\n";
  const char *names[] = {"bw_panel_256.tga", "l_fighter.tga", "dock_lod_128.tga", "sabre-unmapped"};
  const char *labels[] = {"sabre", "patriot", "ring-retail", "sabre-unmapped"};
  for (unsigned material = 0; material < std::size(names); ++material) {
    auto *handle = reference.empty() ? texture(r, 0xff6c6c6c) :
        loadFixtureTexture(r,reference/(std::string(material==3?"sabre":labels[material])+".dds"));
    r.RegisterWorldTexture(handle, names[material]);
    FRpMaterial surface{};
    surface.Diffuse = surface.Ambient = {1, 1, 1, 1};
    surface.Power = 20;
    FRpLight light{};
    light.Type = D3DLIGHT_DIRECTIONAL;
    light.Diffuse = light.Specular = {1, 1, 1, 1};
    light.Direction = {-0.6f, 0.3f, 0.7f};
    good(r.AddLight(&light), "fixture light");
    good(r.SetLightEnable(&light, 1), "enable fixture light");
    std::vector<uint8_t> classic;
    for (unsigned variant = 0; variant < 3; ++variant) {
      const bool modern = variant != 0;
      const unsigned samples = variant == 2 ? 4 : 1;
      basic(r);
      r.SetRenderState(D3DRS_LIGHTING, 1);
      r.SetRenderState(D3DRS_AMBIENT, 0xff404040);
      r.SetTextureStageTexture(0, handle);
      r.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
      r.SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
      r.SetMaterial(&surface);
      r.SetWorldColor(modern, 0.045f);
      r.SetWorldQuality(samples, modern ? 16 : 1);
      r.BeginWorldPass();
      quad(r);
      ID3D11ShaderResourceView *raw = nullptr;
      r.GetNativeContext()->PSGetShaderResources(2, 1, &raw);
      ComPtr<ID3D11ShaderResourceView> mapView;
      mapView.Attach(raw);
      if (modern && material < 2) {
        require(mapView != nullptr, "modern normal map bound");
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        mapView->GetDesc(&view);
        require(view.Format == DXGI_FORMAT_BC5_UNORM, "registered normal map uses BC5");
      } else {
        require(mapView == nullptr, "unmapped and Classic draws use the retail atlas");
      }
      r.EndWorldPass();
      auto data = pixels(r);
      if (!modern)
        classic = data;
      else {
        require(data != classic, "modern material changes lit panel output");
        if (!reference.empty()) {
          const double baseline=meanLuma(classic), candidate=meanLuma(data);
          std::cout << labels[material] << " " << samples << "x mean luma "
                    << baseline << " -> " << candidate << " / 255\n";
          require(baseline > 0 && std::abs(candidate / baseline - 1) <= 0.15,
                  "Modern textured hull mean luma within 15 percent of Classic");
        }
      }
      const char *mode = !modern ? "classic" : samples > 1 ? "modern-4x" : "modern";
      const auto image = out / (std::string(labels[material]) + "-" + mode + ".png");
      good(r.PrintScreen(nullptr, image.string().c_str()), "material capture");
      if (material != 0)
        continue;

      require(FlAnalyzerStart(1, 60), "start material fixture capture");
      std::array<double, 16> submitted{};
      for (double &elapsed : submitted) {
        const auto start = std::chrono::steady_clock::now();
        {
          analyzer::Scope frame(analyzer::Id::Frame);
          good(r.BeginScene(), "begin timed panel");
          r.BeginWorldPass();
          quad(r);
          r.EndWorldPass();
          good(r.EndScene(), "end timed panel");
          good(r.FinishOffscreenFrame(), "compose timed panel");
        }
        elapsed = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now()-start).count();
        // Complete the GPU work outside the CPU submission measurement so
        // the later frames can collect the timestamp queries.
        pixels(r);
      }
      analyzer::DetailSnapshot detail{};
      require(FlAnalyzerDetailSnapshot(&detail, sizeof(detail)), "read material capture counters");
      FlAnalyzerStop();
      require(FlAnalyzerExport(), "export material fixture capture");
      const auto slot = out / (variant % 2 == 0 ? "analyzer-0" : "analyzer-1");
      for (const char *extension : {".json", ".bin"})
        std::filesystem::copy_file(slot.string()+extension,
                                   out / (std::string(mode)+extension),
                                   std::filesystem::copy_options::overwrite_existing);
      std::sort(submitted.begin(), submitted.end());
      std::cout << mode << " CPU submission p50=" << (submitted[7]+submitted[8])*0.5
                << " ms, max=" << submitted.back()
                << " ms; draws=" << detail.renderer.totals.draws-detail.renderer.baseline.draws
                << "; estimated texture/buffer bytes=" << detail.renderer.totals.estimatedBytes
                << "; completed GPU batches=" << detail.base.renderer.completed << "\n";
    }
    r.RemoveLight(&light);
    r.DestroyTexture(handle);
  }
  if (!reference.empty())
    captureCloudLayer(r, reference, out);
  std::cout << "Captured twelve 2560x1440 lit-panel images\n";
  testEffectsAndCapture(r,out,software);
}

void advancedTests() {
  std::filesystem::create_directories("build/renderer-completion");
  FDirectX11 r;
  good(r.CreateHeadless(16, 16), "advanced offscreen device");
  testDrawTrace(r);
  basic(r);
  IRenderPipelineNative *native = nullptr;
  good(r.QueryInterface(RpNativeInterface, reinterpret_cast<void **>(&native)),
       "native interface query");
  require(native->GetNativeDevice() == r.GetNativeDevice() &&
              native->GetNativeContext() == r.GetNativeContext(),
          "native pointers match renderer");
  native->Release();
  for (unsigned id : {4u, 8u, 9u, 10u, 11u, 12u, 13u}) {
    unsigned long ability = 0;
    good(r.QueryDeviceAbility(id, &ability), "render capability query");
    require(ability == 1, "implemented render capability enabled");
  }
  unsigned short ramp[256], copied[256];
  for (unsigned i = 0; i < 256; ++i)
    ramp[i] = static_cast<unsigned short>(i * 128);
  good(r.SetGammaRamp(7, ramp), "gamma mask sets all channels");
  for (unsigned channel : {1u, 2u, 4u}) {
    good(r.GetGammaRamp(channel, copied), "get gamma channel");
    require(std::memcmp(ramp, copied, sizeof(ramp)) == 0,
            "gamma mask channel content");
  }
  require(r.SetGammaRamp(8, ramp) < 0, "invalid gamma mask rejected");
  r.SetGammaFunction(7, 1, 0, 1, 0);
  FRpMaterial material{};
  material.Diffuse = {1, 1, 1, 1};
  material.Ambient = {1, 1, 1, 1};
  material.Specular = {1, 1, 1, 1};
  material.Power = 8;
  r.SetMaterial(&material);
  r.SetRenderState(D3DRS_COLORVERTEX, 0);
  r.SetRenderState(D3DRS_LIGHTING, 1);
  FRpLight light{};
  light.Type = D3DLIGHT_DIRECTIONAL;
  light.Diffuse = {1, 0, 0, 1};
  light.Direction = {0, 0, -1};
  good(r.AddLight(&light), "add caller-owned light");
  quad(r);
  require(center(r)[0] == 0, "new lights disabled");
  r.SetLightEnable(&light, 1);
  quad(r);
  require(center(r)[0] > 250 && center(r)[1] == 0, "directional diffuse");
  light.Diffuse = {0, 1, 0, 1};
  good(r.UpdateLight(&light), "refresh caller light");
  quad(r);
  require(center(r)[1] > 250 && center(r)[0] == 0, "live light update");
  light.Type = D3DLIGHT_POINT;
  light.Position = {0, 0, 2};
  light.Range = 10;
  light.Attenuation0 = 1;
  r.UpdateLight(&light);
  quad(r);
  require(center(r)[1] > 140, "point attenuation");
  light.Range = .1f;
  r.UpdateLight(&light);
  quad(r);
  require(center(r)[1] == 0, "point range rejection");
  light.Type = D3DLIGHT_SPOT;
  light.Range = 10;
  light.Theta = 1.2f;
  light.Phi = 2.0f;
  light.Falloff = 1;
  r.UpdateLight(&light);
  quad(r);
  require(center(r)[1] > 100, "spot cone");
  light.Direction = {0, 0, 1};
  r.UpdateLight(&light);
  quad(r);
  require(center(r)[1] == 0, "spot outside cone");
  r.RemoveLight(&light);
  // Registration is not the per-draw active-light limit (RP9 grows its pool).
  FRpLight registered[65]{};
  for (auto &entry : registered) {
    entry.Type = D3DLIGHT_DIRECTIONAL;
    entry.Direction = {0, 0, -1};
    good(r.AddLight(&entry), "register inactive scene light");
  }
  for (unsigned i = 0; i < 64; ++i)
    good(r.SetLightEnable(&registered[i], 1),
         "enable light within active budget");
  require(r.SetLightEnable(&registered[64], 1) < 0,
          "reject active-light budget overflow");
  quad(r);
  good(r.SetLightEnable(&registered[0], 0), "disable pooled light");
  good(r.SetLightEnable(&registered[64], 1), "reuse active light budget");
  for (auto &entry : registered)
    r.RemoveLight(&entry);
  material.Emissive = {.25f, 0, 0, 1};
  r.SetMaterial(&material);
  quad(r);
  require(center(r)[0] >= 63 && center(r)[0] <= 65, "material emission");
  basic(r);
  r.SetRenderState(D3DRS_FOGENABLE, 1);
  r.SetRenderState(D3DRS_FOGVERTEXMODE, D3DFOG_LINEAR);
  r.SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_NONE);
  r.SetRenderState(D3DRS_FOGSTART, bits(0));
  r.SetRenderState(D3DRS_FOGEND, bits(1));
  r.SetRenderState(D3DRS_FOGCOLOR, 0xff0000ff);
  quad(r);
  auto color = center(r);
  require(color[0] >= 126 && color[0] <= 129 && color[2] == 255,
          "linear vertex fog");
  r.SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_EXP);
  r.SetRenderState(D3DRS_FOGDENSITY, bits(2));
  quad(r);
  color = center(r);
  require(color[0] >= 92 && color[0] <= 95, "exponential table fog");
  basic(r);
  void *red = texture(r, 0xff800000), *green = texture(r, 0xff008000);
  r.SetTextureStageTexture(0, red);
  r.SetTextureStageTexture(1, green);
  r.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  r.SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  r.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_ADD);
  r.SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  r.SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
  quad(r);
  color = center(r);
  require(color[0] == 128 && color[1] == 128 && color[2] == 0,
          "second stage current plus texture");
  r.SetPipelineState(6, 1);
  quad(r);
  color = center(r);
  require(color[0] == 128 && color[1] == 0, "stage-count slot limits stages");
  r.SetPipelineState(6, 2);
  r.SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
  quad(r);
  require(center(r)[0] == 0 && center(r)[1] == 0, "second stage modulate2x");
  r.DestroyTexture(red);
  r.DestroyTexture(green);
  // Column-vector texture transform supplied by the material API.
  basic(r);
  unsigned pf = 7;
  void *stripe = nullptr;
  r.CreateTexture(2, 1, &pf, 1, 0, &stripe);
  unsigned texels[] = {0xffff0000, 0xff00ff00};
  r.SetTextureLevelData(stripe, 0, 2, 1, 8, &pf, texels, nullptr, nullptr);
  r.SetTextureStageTexture(0, stripe);
  r.SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  r.SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  float texMatrix[16];
  rp11::Identity(texMatrix);
  texMatrix[0] = 0;
  texMatrix[3] = .75f;
  r.SetTextureStageTransform(0, texMatrix);
  r.SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, 2);
  quad(r);
  require(center(r)[1] == 255, "texture transform transposed correctly");
  texMatrix[3] = 1.5f;
  texMatrix[11] = 2;
  r.SetTextureStageTransform(0, texMatrix);
  r.SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, 3 | 256);
  quad(r);
  require(center(r)[1] == 255, "projected texture coordinates");
  r.DestroyTexture(stripe);
  r.SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, 0);
  // Six complete DDS cube faces; the same memory decoder/upload path as
  // LoadCubemap.
  std::vector<uint8_t> cube(128 + 24);
  auto put = [&](size_t at, unsigned value) {
    std::memcpy(cube.data() + at, &value, 4);
  };
  put(0, 0x20534444);
  put(4, 124);
  put(8, 0x100f);
  put(12, 1);
  put(16, 1);
  put(20, 4);
  put(28, 1);
  put(76, 32);
  put(80, 0x41);
  put(88, 32);
  put(92, 0xff0000);
  put(96, 0xff00);
  put(100, 0xff);
  put(104, 0xff000000);
  put(108, 0x1008);
  put(112, 0xfe00);
  unsigned faceColors[] = {0xffff0000, 0xff00ff00, 0xff0000ff,
                           0xffffff00, 0xffff00ff, 0xff00ffff};
  std::memcpy(cube.data() + 128, faceColors, 24);
  void *cubemap = nullptr;
  good(r.LoadMemory(unsigned(cube.size()), cube.data(), &cubemap),
       "DDS cube GPU upload");
  // Sample the individual 1x1 faces without interpolating across cube seams.
  r.SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
  r.SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
  r.SetTextureStageTexture(0, cubemap);
  r.SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0x20000);
  quad(r);
  color = center(r);
  require(color[0] == 255 && color[2] == 255 && color[1] == 0,
          "camera position cube texgen");
  r.SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0x30000);
  quad(r);
  color = center(r);
  require(color[1] == 255 && color[2] == 255 && color[0] == 0,
          "reflection cube texgen");
  r.DestroyTexture(cubemap);
  r.SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
  basic(r);
  r.SetRenderState(D3DRS_ZENABLE, 1);
  r.SetRenderState(D3DRS_ZWRITEENABLE, 1);
  r.SetRenderState(D3DRS_ZFUNC, D3DCMP_LESS);
  solid(r, 0xff00ff00, 6);
  solid(r, 0xffff0000, 6);
  require(center(r)[1] == 255, "equal depth rejected");
  r.SetRenderState(D3DRS_ZBIAS, 1);
  solid(r, 0xffff0000, 6);
  require(center(r)[0] == 255, "legacy depth bias pulls geometry forward");
  // Three explicit weights plus packed palette indices, as the indexed FVF
  // contract specifies.
  basic(r);
  struct Skin {
    float p[3], w[3];
    uint8_t indices[4];
    unsigned color;
  };
  Skin verts[] = {{{-1, 1, .5f}, {1, 0, 0}, {1, 0, 0, 0}, 0xffff0000},
                  {{1, 1, .5f}, {1, 0, 0}, {1, 0, 0, 0}, 0xffff0000},
                  {{1, -1, .5f}, {1, 0, 0}, {1, 0, 0, 0}, 0xffff0000},
                  {{-1, -1, .5f}, {1, 0, 0}, {1, 0, 0, 0}, 0xffff0000}};
  good(r.SetWorldN(1, Identity), "palette upload");
  r.SetRenderState(D3DRS_VERTEXBLEND, 3);
  r.SetRenderState(D3DRS_INDEXEDVERTEXBLENDENABLE, 1);
  good(r.DrawPrimitive(6, 0x104c, verts, 4, nullptr), "indexed skin draw");
  require(center(r)[0] == 255, "skinning palette identity");
  float moved[12];
  std::memcpy(moved, Identity, sizeof(moved));
  moved[9] = 4;
  r.SetWorldN(1, moved);
  r.ClearBuffers(1, nullptr);
  good(r.DrawPrimitive(6, 0x104c, verts, 4, nullptr), "translated bone draw");
  require(center(r)[0] == 0, "bone translation moves geometry");
  basic(r);
  solid(r, 0xff400000, 6);
  r.SetGammaFunction(7, 2, 0, 1, 0);
  r.SetGammaEnable(1);
  D3D11_PRIMITIVE_TOPOLOGY before, after;
  r.GetNativeContext()->IAGetPrimitiveTopology(&before);
  r.SetOverlayCallback(hostileOverlay, &r);
  good(r.FinishOffscreenFrame(), "gamma and overlay composition");
  r.GetNativeContext()->IAGetPrimitiveTopology(&after);
  require(before == after, "native overlay state restored");
  std::vector<uint8_t> final;
  good(r.ReadbackFinal(final), "final readback");
  require(final[2] >= 126 && final[2] <= 130, "gamma final pass");
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  ImGui::GetIO().LogFilename = nullptr;
  require(ImGui_ImplDX11_Init(r.GetNativeDevice(), r.GetNativeContext()),
          "ImGui DX11 initialize without window");
  r.SetOverlayCallback(imguiOverlay, nullptr);
  good(r.FinishOffscreenFrame(), "ImGui offscreen frame");
  good(r.ReadbackFinal(final), "ImGui pixel readback");
  require(final[1] == 255 && final[2] == 0,
          "actual ImGui backend draws over composed scene");
  r.SetOverlayCallback(hostileOverlay, &r);
  ImGui_ImplDX11_Shutdown();
  ImGui::DestroyContext();
  good(r.PrintScreen(nullptr, "build/renderer-completion/synthetic.png"),
       "synthetic PNG export");
  good(r.PrintScreen(nullptr, "build/renderer-completion/synthetic.bmp"),
       "synthetic BMP export");
  checkExport(L"build/renderer-completion/synthetic.png", 16, 16);
  checkExport(L"build/renderer-completion/synthetic.bmp", 16, 16);
  FRpTextureLock screen{};
  good(r.LockBuffer(&screen), "screen readback lock");
  require(screen.Width == 16 && screen.Pixels, "screen lock record");
  require(r.LockBuffer(&screen) < 0, "reject double screen lock");
  good(r.UnlockBuffer(), "screen unlock");
  good(r.ResizeOffscreen(32, 24), "offscreen resize");
  FRpRendererStats stats{};
  good(r.GetRendererStats(&stats), "native stats");
  require(stats.width == 32 && stats.height == 24 && stats.shaderVariants >= 5,
          "stats dimensions and variants");
  r.SetOverlayCallback(nullptr, nullptr);
  r.ShutdownPipeline();
  require(r.CpuTextureBytes() == 0, "advanced teardown");
  // Persist only observed keys. A missing supported key must compile once, then
  // be reused and warmed next time.
  std::string warmup = "build/renderer-completion/test-variants.txt";
  std::filesystem::remove(warmup);
  {
    FDirectX11 first;
    first.SetWarmupPath(warmup);
    good(first.CreateHeadless(16, 16), "warmup first device");
    basic(first);
    solid(first, ~0u, 6);
    unsigned n = first.CompileCount();
    solid(first, ~0u, 6);
    require(n == 1 && first.CompileCount() == n, "compile-on-miss once");
  }
  {
    FDirectX11 second;
    second.SetWarmupPath(warmup);
    good(second.CreateHeadless(16, 16), "warmup second device");
    require(second.CompileCount() == 1, "observed key warmed");
    basic(second);
    solid(second, ~0u, 6);
    require(second.CompileCount() == 1, "warm key no compile");
    quad(second);
    require(second.CompileCount() == 2, "unlisted key compiled");
    quad(second);
    require(second.CompileCount() == 2, "unlisted key reused");
  }
  {
    FDirectX11 third;
    third.SetWarmupPath(warmup);
    good(third.CreateHeadless(16, 16), "warmup third device");
    require(third.CompileCount() == 2, "miss persisted for subsequent startup");
  }
  require(dev::ParseCommand("timescale 0.5").kind ==
              dev::CommandKind::Timescale,
          "parse timescale");
  require(dev::ParseCommand("timescale 99").kind == dev::CommandKind::Invalid,
          "reject unsafe timescale");
  require(dev::ParseCommand("screenshot extra").kind ==
              dev::CommandKind::Invalid,
          "reject command extra arguments");
  require(dev::CaptureMessage(true, WM_KEYDOWN, 'W', 0) &&
              !dev::CaptureMessage(false, WM_KEYDOWN, 'W', 0),
          "overlay keyboard gate");
  require(!dev::CaptureMessage(true, WM_SYSKEYDOWN, VK_TAB, 0) &&
              !dev::CaptureMessage(true, WM_SYSKEYDOWN, VK_F4, 0),
          "OS shortcuts preserved");
  require(!dev::CaptureMessage(true, WM_ACTIVATEAPP, 0, 0) &&
              dev::CaptureMessage(true, WM_MOUSEWHEEL, 0, 0),
          "focus messages pass and mouse captured");
  std::cout
      << "Advanced renderer checks passed: "
         "lighting/fog/stages/skinning/gamma/export/resize/state/warmup.\n";
}
