// RP11 fullscreen passes used for the volumetric nebula.

Texture2DMS<float> Depth : register(t0);
float ResolveNearest(float4 position : SV_Position) : SV_Target
{
    uint width, height, samples;
    Depth.GetDimensions(width, height, samples);
    float nearest = 1;
    [loop] for (uint sample = 0; sample < samples; ++sample)
        nearest = min(nearest, Depth.Load(int2(position.xy), sample));
    return nearest;
}

Texture2D<float4> Color : register(t0);
float4 RestoreColor(float4 position : SV_Position) : SV_Target
{
    return Color.Load(int3(position.xy, 0));
}

struct Vertex { float4 position : SV_Position; float2 uv : TEXCOORD0; };
Vertex Fullscreen(uint id : SV_VertexID)
{
    Vertex result;
    result.uv = float2(((id << 1) & 2), (id & 2));
    result.position = float4(2 * result.uv.x - 1, 1 - 2 * result.uv.y, 0, 1);
    return result;
}
