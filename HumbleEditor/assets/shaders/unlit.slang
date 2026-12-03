// Common definitions

import common;

struct Camera
{
    float4x4 ViewProjection;
};

struct Object
{
    float4x4 Model;
    float4 Color;
};

struct Material
{
    float4 Color;
};

[[vk::binding(0, 0)]]
ConstantBuffer<Camera> u_Camera;

[[vk::binding(0, 2)]]
Sampler2D u_AlbedoMap;

[[vk::binding(1, 2)]]
ConstantBuffer<Material> u_Material;

[DynamicOffset]
[[vk::binding(0, 3)]]
ConstantBuffer<Object> u_Object;

// Vertex Shader

struct VSInput
{
    [[vk::location(0)]] float3 a_Position;
    [[vk::location(1)]] float2 a_TextureCoord;
};

struct VSOutput
{
    float4 position : SV_Position;

    [[vk::location(0)]] float4 v_Color;
    [[vk::location(1)]] float2 v_TextureCoord;
};

[shader("vertex")]
VSOutput mainVS(VSInput input)
{
    VSOutput output;

    output.v_Color = u_Material.Color * u_Object.Color;
    output.v_TextureCoord = input.a_TextureCoord;

    // GLSL-style multiplication order preserved
    float4 worldPos = mul(u_Object.Model, float4(input.a_Position, 1.0));
    output.position = mul(u_Camera.ViewProjection, worldPos);

    return output;
}

// Fragment / Pixel Shader

struct PSInput
{
    [[vk::location(0)]] float4 v_Color;
    [[vk::location(1)]] float2 v_TextureCoord;
};

[shader("fragment")]
float4 mainPS(PSInput input) : SV_Target0
{
    float4 color = u_AlbedoMap.Sample(input.v_TextureCoord);
    return color * input.v_Color;
}