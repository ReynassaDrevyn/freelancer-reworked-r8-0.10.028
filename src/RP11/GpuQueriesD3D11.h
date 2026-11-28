#pragma once
#include "GpuQueries.h"
#include <d3d11.h>
#include <wrl/client.h>

namespace rp11::gpu {
class D3D11Driver final : public Driver {
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    std::array<Microsoft::WRL::ComPtr<ID3D11Query>,QueryLimit> queries;
public:
    D3D11Driver(ID3D11Device* device, ID3D11DeviceContext* context) : device(device),context(context) {}
    bool Create(unsigned index, bool disjoint) override;
    void ReleaseAll() override;
    void Begin(unsigned index) override;
    void End(unsigned index) override;
    Read Get(unsigned index, bool disjoint, uint64_t& value, bool& invalid) override;
};
// RP11's render thread owns this sink and the query backend together.
class AnalyzerSink final : public Sink {
public:
    bool Active(const analyzer::CaptureContext& c) override {
        analyzer::CaptureContext now{};
        return FlAnalyzerCaptureContext(&now,sizeof(now)) && now.epoch==c.epoch && now.mode==c.mode;
    }
    void Duration(const analyzer::CaptureContext& c, uint64_t generation,
                  analyzer::Id id, uint64_t ns, uint32_t flags) override {
        FlAnalyzerGpuDuration(&c,generation,static_cast<uint32_t>(id),ns,flags);
    }
    void Status(const analyzer::GpuStatus& s) override { FlAnalyzerGpuStatus(&s,sizeof(s)); }
};
} // namespace rp11::gpu
