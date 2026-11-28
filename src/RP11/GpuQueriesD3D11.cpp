#include "GpuQueriesD3D11.h"
namespace rp11::gpu {
bool D3D11Driver::Create(unsigned index, bool disjoint) {
    if(!device || !context || index>=queries.size() || queries[index])return false;
    D3D11_QUERY_DESC desc{disjoint?D3D11_QUERY_TIMESTAMP_DISJOINT:D3D11_QUERY_TIMESTAMP,0};
    return SUCCEEDED(device->CreateQuery(&desc,&queries[index]));
}
void D3D11Driver::ReleaseAll() { for(auto& q:queries)q.Reset(); }
void D3D11Driver::Begin(unsigned index) { context->Begin(queries[index].Get()); }
void D3D11Driver::End(unsigned index) { context->End(queries[index].Get()); }
Read D3D11Driver::Get(unsigned index, bool disjoint, uint64_t& value, bool& invalid) {
    HRESULT hr;
    if(disjoint) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT data{};
        hr=context->GetData(queries[index].Get(),&data,sizeof(data),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        value=data.Frequency;invalid=data.Disjoint!=FALSE;
    } else {
        hr=context->GetData(queries[index].Get(),&value,sizeof(value),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        invalid=false;
    }
    return hr==S_OK?Read::Ready:hr==S_FALSE?Read::Pending:Read::Error;
}
} // namespace rp11::gpu
