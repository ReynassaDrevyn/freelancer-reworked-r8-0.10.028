#include "RmlRenderer.h"

#include <d3dcompiler.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <memory>
#include <vector>

namespace player_ui {
using Microsoft::WRL::ComPtr;
namespace {
constexpr char source[] = R"(
cbuffer Draw : register(b0) { float4x4 transform; float2 offset; float2 extent; }
Texture2D image : register(t0);
SamplerState linearSampler : register(s0);
struct Vertex {
    float4 position : SV_POSITION;
    float4 colour : COLOR;
    float2 uv : TEXCOORD;
};
Vertex VertexMain(float2 xy : POSITION, float4 colour : COLOR, float2 uv : TEXCOORD)
{
    Vertex output;
    float4 p = mul(transform, float4(xy + offset, 0, 1));
    output.position = float4(p.x * 2 / extent.x - p.w, p.w - p.y * 2 / extent.y, p.z, p.w);
    output.colour = colour;
    output.uv = uv;
    return output;
}
float4 PixelMain(Vertex input) : SV_TARGET { return image.Sample(linearSampler, input.uv) * input.colour; }
)";

struct Mesh {
    ComPtr<ID3D11Buffer> vertices, indices;
    UINT count = 0;
};

struct Uniforms {
    float transform[16];
    Rml::Vector2f offset, extent;
};

bool Compile(const char* entry, const char* profile, ComPtr<ID3DBlob>& blob)
{
    return SUCCEEDED(D3DCompile(source, sizeof(source) - 1, "RmlUi RP11", nullptr, nullptr,
                                entry, profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &blob, nullptr));
}
}

bool Renderer::Initialize(ID3D11Device* newDevice, ID3D11DeviceContext* newContext)
{
    if (!newDevice || !newContext)
        return false;
    device = newDevice;
    context = newContext;
    ComPtr<ID3DBlob> vs, ps;
    if (!Compile("VertexMain", "vs_4_0", vs) || !Compile("PixelMain", "ps_4_0", ps))
        return false;
    if (FAILED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertexShader)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixelShader)))
        return false;
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Rml::Vertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(Rml::Vertex, colour), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Rml::Vertex, tex_coord), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    D3D11_BUFFER_DESC buffer{sizeof(Uniforms), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    if (FAILED(device->CreateInputLayout(elements, 3, vs->GetBufferPointer(), vs->GetBufferSize(), &inputLayout)) ||
        FAILED(device->CreateBuffer(&buffer, nullptr, &constants)))
        return false;
    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampling.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.ScissorEnable = TRUE;
    raster.DepthClipEnable = TRUE;
    D3D11_BLEND_DESC alpha{};
    alpha.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
        D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    if (FAILED(device->CreateSamplerState(&sampling, &sampler)) ||
        FAILED(device->CreateRasterizerState(&raster, &rasterizer)) ||
        FAILED(device->CreateBlendState(&alpha, &blend)))
        return false;
    const Rml::byte rgba[] = {255, 255, 255, 255};
    white.Attach(reinterpret_cast<ID3D11ShaderResourceView*>(GenerateTexture({rgba, 4}, {1, 1})));
    return white != nullptr;
}

void Renderer::Begin(int width, int height)
{
    draws = 0;
    matrix = Rml::Matrix4f::Identity();
    scissorEnabled = false;
    full = {0, 0, width, height};
    scissor = full;
    context->RSSetScissorRects(1, &full);
    context->RSSetState(rasterizer.Get());
    context->OMSetBlendState(blend.Get(), nullptr, ~0u);
    context->IASetInputLayout(inputLayout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertexShader.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
    context->PSSetShader(pixelShader.Get(), nullptr, 0);
    context->PSSetSamplers(0, 1, sampler.GetAddressOf());
}

Rml::CompiledGeometryHandle Renderer::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                       Rml::Span<const int> indices)
{
    if (vertices.empty() || indices.empty() || vertices.size() > UINT_MAX / sizeof(Rml::Vertex) ||
        indices.size() > UINT_MAX / sizeof(int))
        return 0;
    auto mesh = std::make_unique<Mesh>();
    mesh->count = static_cast<UINT>(indices.size());
    D3D11_BUFFER_DESC vb{static_cast<UINT>(vertices.size() * sizeof(Rml::Vertex)),
                         D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
    D3D11_BUFFER_DESC ib{mesh->count * UINT(sizeof(int)), D3D11_USAGE_IMMUTABLE,
                         D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA verticesData{vertices.data(), 0, 0};
    D3D11_SUBRESOURCE_DATA indicesData{indices.data(), 0, 0};
    if (FAILED(device->CreateBuffer(&vb, &verticesData, &mesh->vertices)) ||
        FAILED(device->CreateBuffer(&ib, &indicesData, &mesh->indices)))
        return 0;
    return reinterpret_cast<Rml::CompiledGeometryHandle>(mesh.release());
}

void Renderer::RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f offset, Rml::TextureHandle texture)
{
    const auto& mesh = *reinterpret_cast<const Mesh*>(handle);
    Uniforms uniforms{};
    memcpy(uniforms.transform, matrix.data(), sizeof(uniforms.transform));
    uniforms.offset = offset;
    uniforms.extent = {static_cast<float>(full.right), static_cast<float>(full.bottom)};
    context->UpdateSubresource(constants.Get(), 0, nullptr, &uniforms, 0, 0);
    ID3D11ShaderResourceView* image = texture ? reinterpret_cast<ID3D11ShaderResourceView*>(texture) : white.Get();
    context->PSSetShaderResources(0, 1, &image);
    constexpr UINT stride = sizeof(Rml::Vertex), base = 0;
    context->IASetVertexBuffers(0, 1, mesh.vertices.GetAddressOf(), &stride, &base);
    context->IASetIndexBuffer(mesh.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
    context->DrawIndexed(mesh.count, 0, 0);
    ++draws;
}

void Renderer::ReleaseGeometry(Rml::CompiledGeometryHandle handle)
{
    delete reinterpret_cast<Mesh*>(handle);
}

Rml::TextureHandle Renderer::LoadTexture(Rml::Vector2i& dimensions, const Rml::String& filename)
{
    // The retail logo and our interface textures are uncompressed true-colour TGA.
    std::ifstream file(filename, std::ios::binary);
    unsigned char header[18]{};
    if (!file.read(reinterpret_cast<char*>(header), sizeof(header)) ||
        header[1] != 0 || header[2] != 2 || (header[16] != 32 && header[16] != 24))
        return 0;
    const int width = header[12] + (header[13] << 8);
    const int height = header[14] + (header[15] << 8);
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192)
        return 0;
    const size_t depth = header[16] / 8;
    std::vector<Rml::byte> row(width * depth), pixels(size_t(width) * height * 4);
    file.seekg(header[0], std::ios::cur);
    for (int y = 0; y < height; ++y)
    {
        if (!file.read(reinterpret_cast<char*>(row.data()), row.size()))
            return 0;
        const int outY = header[17] & 32 ? y : height - y - 1;
        for (int x = 0; x < width; ++x)
        {
            const auto* bgr = row.data() + x * depth;
            const unsigned alpha = depth == 4 ? bgr[3] : 255;
            auto* rgba = pixels.data() + (size_t(outY) * width + x) * 4;
            for (int channel = 0; channel < 3; ++channel)
                rgba[channel] = static_cast<Rml::byte>((bgr[2 - channel] * alpha + 127) / 255);
            rgba[3] = static_cast<Rml::byte>(alpha);
        }
    }
    dimensions = {width, height};
    return GenerateTexture({pixels.data(), pixels.size()}, dimensions);
}

Rml::TextureHandle Renderer::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i dimensions)
{
    if (dimensions.x <= 0 || dimensions.y <= 0 || dimensions.x > 16384 || dimensions.y > 16384 ||
        source.size() != size_t(dimensions.x) * dimensions.y * 4)
        return 0;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = dimensions.x;
    desc.Height = dimensions.y;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{source.data(), static_cast<UINT>(dimensions.x * 4), 0};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateTexture2D(&desc, &data, &texture)) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &view)))
        return 0;
    return reinterpret_cast<Rml::TextureHandle>(view.Detach());
}

void Renderer::ReleaseTexture(Rml::TextureHandle handle)
{
    reinterpret_cast<ID3D11ShaderResourceView*>(handle)->Release();
}

void Renderer::EnableScissorRegion(bool enable)
{
    scissorEnabled = enable;
    context->RSSetScissorRects(1, enable ? &scissor : &full);
}

void Renderer::SetScissorRegion(Rml::Rectanglei rectangle)
{
    scissor = {rectangle.Left(), rectangle.Top(), rectangle.Right(), rectangle.Bottom()};
    if (scissorEnabled)
        context->RSSetScissorRects(1, &scissor);
}

void Renderer::SetTransform(const Rml::Matrix4f* transform)
{
    matrix = transform ? *transform : Rml::Matrix4f::Identity();
}
}
