// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

// M13 spatial reconstruction and RP11 linear-light compositing.
#include "common.hlsli"

// s0: the INTZ scene depth (point, clamp). s1: the ray-march target (linear, clamp).
sampler2D SceneDepth : register(s0);
sampler2D Volume : register(s1);
Texture2D<float4> World : register(t2);
Texture2D<uint2> AsteroidStencil : register(t3);
Texture2DMS<uint2> AsteroidStencilMs : register(t4);
Texture2DMS<float> AsteroidDepthMs : register(t5);


float4 ProjZ : register(c0);       // projection z/w rows (RPExLinearDepth)
float4 LowSize : register(c1);     // ray-march target: width, height, 1/width, 1/height
float4 Upsample : register(c2);    // xy half a full-res texel, z relative depth threshold,
                                   // w 1 = no depth test (drawn before the opaque scene: plain
                                   // bilinear)
float4 Tonemap : register(c3);     // x exposure, yz asteroid fade start/end,
                                   // w stencil source: 0 none, 1 single sample, 2 multisample
float4 Interior : register(c4);   // x interior reconstruction, y opaque rock reach, z backdrop preservation
float4 RockVeil : register(c5);   // authored fog colour in linear light, fog distance in metres

FFullscreenVertex VSMain(float3 Position : POSITION, float2 TexCoord : TEXCOORD0)
{
    return RPExFullscreenVS(Position, TexCoord);
}

float LinearDepthAt(float2 Uv)
{
    return RPExLinearDepth(tex2Dlod(SceneDepth, float4(Uv, 0.0, 0.0)).r, ProjZ);
}

float AsteroidCoverage(int2 pixel)
{
    if (Tonemap.w < 1.5)
        return (AsteroidStencil.Load(int3(pixel, 0)).g & 0x80) != 0;
    uint width, height, samples;
    AsteroidStencilMs.GetDimensions(width, height, samples);
    uint covered = 0;
    // Only samples with geometry can carry a valid asteroid tag.
    [loop] for (uint i = 0; i < samples; ++i)
        covered += AsteroidDepthMs.Load(pixel, i) < 1.0 &&
                   (AsteroidStencilMs.Load(pixel, i).g & 0x80) != 0;
    return float(covered) / samples;
}

float4 FinishVolume(float4 fog, float4 scene, float depth, bool hasOpaqueDepth, int2 pixel)
{
    float4 unobscuredFog = fog;
    [branch] if (hasOpaqueDepth && Tonemap.w > 0.0 && depth < Tonemap.z)
    {
        float clear = AsteroidCoverage(pixel) * (1.0 - smoothstep(Tonemap.y, Tonemap.z, depth));
        if (clear > 0.0)
            fog = lerp(fog, float4(0.0, 0.0, 0.0, 1.0), clear);
    }
    if (RockVeil.w <= 0.0 && Interior.y <= 0.0 && fog.a >= 1 && all(fog.rgb == 0))
        return scene;
    float3 encoded = max(0, scene.rgb);
    float3 linearColor = lerp(encoded / 12.92, pow((encoded + 0.055) / 1.055, 2.4),
                         step(0.04045, encoded));
    float3 scattered = fog.rgb * Tonemap.x;
    float3 combined = max(0, linearColor * fog.a + scattered);
    [branch] if (Interior.z > 0.0)
    {
        // Saturated authored light already carries the zone's painted colour.
        // Reserve most of its chroma when diffuse in-scatter would wash it out.
        float peak = max(encoded.r, max(encoded.g, encoded.b));
        float low = min(encoded.r, min(encoded.g, encoded.b));
        float preserve = smoothstep(0.012, 0.13, peak) * smoothstep(0.004, 0.045, peak - low);
        // The sky's authored colour can only reach the eye through the remaining medium.
        float visible = hasOpaqueDepth ? 1.0 : fog.a;
        combined = lerp(combined, linearColor, preserve * Interior.z * visible);
    }
    float fadeStart = max(1000.0, Interior.y * 0.37);
    [branch] if (hasOpaqueDepth && RockVeil.w > 0.0 && Tonemap.w > 0.0 && depth > 0.65 * RockVeil.w)
    {
        float fade = smoothstep(0.65, 1.4, depth / RockVeil.w) * AsteroidCoverage(pixel);
        float3 localFog = unobscuredFog.rgb * Tonemap.x / max(1.0 - unobscuredFog.a, 0.16);
        // Fade toward the dark local medium using the authored colour as a floor.
        // The asteroid's depth and opaque coverage continue to block the sky.
        combined = lerp(combined, lerp(RockVeil.rgb, localFog, 0.35), fade);
    }
    else [branch] if (hasOpaqueDepth && Interior.y > 0.0 && Tonemap.w > 0.0 && depth > fadeStart)
    {
        // Far opaque rocks disappear into the local fog colour. The blend
        // uses no background texel, so stars stay occluded.
        float span = max(50.0, Interior.y * 0.76 - fadeStart);
        float t = saturate((depth - fadeStart) / span);
        float fade = t * (2.0 - t) * smoothstep(0.0, 0.12, t) * AsteroidCoverage(pixel);
        float3 farHaze = unobscuredFog.rgb * Tonemap.x / max(1.0 - unobscuredFog.a, 0.12);
        combined = lerp(combined, farHaze, fade);
    }
    float3 output = lerp(12.92 * combined, 1.055 * pow(combined, 1.0 / 2.4) - 0.055,
                         step(0.0031308, combined));
    return float4(output, scene.a);
}

float4 PSComposite(float4 pixel : SV_Position, float2 TexCoord : TEXCOORD0) : SV_Target
{
    float4 scene = World.Load(int3(pixel.xy, 0));
    // A resolved clear value means that every sample missed opaque geometry.
    // Avoid fetching the per-sample asteroid stencil across the sky.
    float deviceDepth = tex2Dlod(SceneDepth, float4(TexCoord, 0.0, 0.0)).r;
    float Depth = RPExLinearDepth(deviceDepth, ProjZ);
    bool hasOpaqueDepth = deviceDepth < 1.0;

    // The four low-resolution texels around this pixel.
    float2 Low = TexCoord * LowSize.xy - 0.5;
    float2 Base = floor(Low);
    float2 Frac = Low - Base;
    float2 Uv00 = (Base + float2(0.5, 0.5)) * LowSize.zw;
    float2 Uv10 = Uv00 + float2(LowSize.z, 0.0);
    float2 Uv01 = Uv00 + float2(0.0, LowSize.w);
    float2 Uv11 = Uv00 + LowSize.zw;

    // Their depths: the full-res texel each one was marched with (half a texel in).
    float D00 = LinearDepthAt(Uv00 + Upsample.xy);
    float D10 = LinearDepthAt(Uv10 + Upsample.xy);
    float D01 = LinearDepthAt(Uv01 + Upsample.xy);
    float D11 = LinearDepthAt(Uv11 + Upsample.xy);
    float4 Diff = abs(float4(D00, D10, D01, D11) - Depth) / max(Depth, 1.0e-3);
    float MaxDiff = max(max(Diff.x, Diff.y), max(Diff.z, Diff.w));

    if (MaxDiff < Upsample.z)
        return FinishVolume(tex2Dlod(Volume, float4(TexCoord, 0.0, 0.0)), scene, Depth, hasOpaqueDepth, int2(pixel.xy)); // smooth: bilinear

    [branch] if (Interior.x > 0.5)
    {
        float4 compatible = 1.0 - smoothstep(Upsample.z * 0.5, Upsample.z * 2.0, Diff);
        float4 box = float4((1.0 - Frac.x) * (1.0 - Frac.y), Frac.x * (1.0 - Frac.y),
                            (1.0 - Frac.x) * Frac.y, Frac.x * Frac.y);
        float4 weight = compatible * (box + 0.03);
        float sum = dot(weight, 1.0);
        [branch] if (sum > 0.001)
        {
            float4 fog00 = tex2Dlod(Volume, float4(Uv00, 0.0, 0.0));
            float4 fog10 = tex2Dlod(Volume, float4(Uv10, 0.0, 0.0));
            float4 fog01 = tex2Dlod(Volume, float4(Uv01, 0.0, 0.0));
            float4 fog11 = tex2Dlod(Volume, float4(Uv11, 0.0, 0.0));
            // Keep strongly different transmittance outliers from bleeding
            // into the reconstruction near opaque silhouettes.
            float4 transmittance = float4(fog00.a, fog10.a, fog01.a, fog11.a);
            float reference = dot(transmittance, weight) / sum;
            weight *= 1.0 - 0.75 * smoothstep(0.12, 0.45, abs(transmittance - reference));
            float4 fog = fog00 * weight.x + fog10 * weight.y + fog01 * weight.z + fog11 * weight.w;
            return FinishVolume(fog / dot(weight, 1.0), scene, Depth, hasOpaqueDepth, int2(pixel.xy));
        }
    }

    // Depth edge: the best-matching sample (read at its texel centre).
    float2 BestUv = Uv00;
    float Best = Diff.x;
    if (Diff.y < Best)
    {
        Best = Diff.y;
        BestUv = Uv10;
    }
    if (Diff.z < Best)
    {
        Best = Diff.z;
        BestUv = Uv01;
    }
    if (Diff.w < Best)
    {
        Best = Diff.w;
        BestUv = Uv11;
    }
    if (Best > max(0.2, 2 * Upsample.z))
    {
        if (Interior.y > 0.0 && Tonemap.w > 0.0 && Depth > max(1000.0, Interior.y * 0.37))
            return FinishVolume(tex2Dlod(Volume, float4(TexCoord, 0.0, 0.0)), scene, Depth, hasOpaqueDepth, int2(pixel.xy));
        return scene;
    }
    return FinishVolume(tex2Dlod(Volume, float4(BestUv, 0.0, 0.0)), scene, Depth, hasOpaqueDepth, int2(pixel.xy));
}
