#pragma once
#include "analyzer_detail.h"
#include <wrl/client.h>
#include <utility>
#include <d3d11.h>
#include <algorithm>
namespace rp11 {
inline uint64_t TextureEstimate(const D3D11_TEXTURE2D_DESC& d) {
    uint64_t bytes=0;
    for(unsigned m=0;m<d.MipLevels;++m){
        uint64_t w=(std::max)(1u,d.Width>>m),h=(std::max)(1u,d.Height>>m);
        if(d.Format==DXGI_FORMAT_BC1_UNORM || d.Format==DXGI_FORMAT_BC1_TYPELESS)bytes+=((w+3)/4)*((h+3)/4)*8;
        else if(d.Format==DXGI_FORMAT_BC2_UNORM || d.Format==DXGI_FORMAT_BC3_UNORM ||
                d.Format==DXGI_FORMAT_BC2_TYPELESS || d.Format==DXGI_FORMAT_BC3_TYPELESS ||
                d.Format==DXGI_FORMAT_BC5_UNORM || d.Format==DXGI_FORMAT_BC7_UNORM ||
                d.Format==DXGI_FORMAT_BC7_UNORM_SRGB)bytes+=((w+3)/4)*((h+3)/4)*16;
        else if(d.Format==DXGI_FORMAT_R16G16B16A16_FLOAT || d.Format==DXGI_FORMAT_R32G32_FLOAT)bytes+=w*h*8;
        else if(d.Format==DXGI_FORMAT_R16_FLOAT)bytes+=w*h*2;
        else bytes+=w*h*4; // BGRA8 and D24S8.
    }
    return bytes*d.ArraySize*d.SampleDesc.Count;
}
// Counts this owner's reference, not the device's eventual physical destruction.
// Output's full-expression lifetime observes partial successes on every path.
template<class T> class OwnedResource {
    Microsoft::WRL::ComPtr<T> value;
    analyzer::RenderTotals* totals=nullptr;
    uint64_t bytes=0;
public:
    OwnedResource()=default;
    OwnedResource(const OwnedResource&)=delete;
    OwnedResource& operator=(const OwnedResource&)=delete;
    OwnedResource(OwnedResource&& other) noexcept { *this=std::move(other); }
    OwnedResource& operator=(OwnedResource&& other) noexcept {
        if(this!=&other){Reset();value=std::move(other.value);totals=other.totals;bytes=other.bytes;other.totals=nullptr;other.bytes=0;}
        return *this;
    }
    ~OwnedResource(){Reset();}
    void Reset(){if(value && totals){++totals->released;--totals->live;totals->estimatedBytes-=bytes;}value.Reset();totals=nullptr;bytes=0;}
    uint64_t EstimatedBytes() const{return value ? bytes : 0;}
    T* Get() const{return value.Get();}
    T* operator->() const{return value.Get();}
    explicit operator bool() const{return value.Get()!=nullptr;}
    T* const* GetAddressOf() const{return value.GetAddressOf();}
    struct Output {
        OwnedResource& owner;
        Output(OwnedResource& o,analyzer::RenderTotals* t,uint64_t b):owner(o){o.Reset();o.totals=t;o.bytes=b;}
        Output(const Output&)=delete;
        operator T**(){return owner.value.GetAddressOf();}
        void** VoidAddress(){return reinterpret_cast<void**>(owner.value.GetAddressOf());}
        ~Output(){if(owner.value && owner.totals){++owner.totals->created;++owner.totals->live;owner.totals->estimatedBytes+=owner.bytes;}}
    };
    // Swap-chain-owned memory is borrowed, not an RP11-created payload.
    Output PutBorrowed(){return Output(*this,nullptr,0);}
    Output Put(analyzer::RenderTotals& t,uint64_t estimate=0){return Output(*this,&t,estimate);}
};
}
