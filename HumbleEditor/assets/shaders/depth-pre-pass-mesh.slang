// Common definitions

import common;

struct Camera
{
    float4x4 ViewProjection;
};

struct Object
{
    float4x4 Model;
    float4x4 InverseModel;
    float4 Color;
};

[[vk::binding(0, 0)]]
ConstantBuffer<Camera> u_Camera;

[DynamicOffset]
[[vk::binding(0, 3)]]
ConstantBuffer<Object> u_Object;

// Vertex Shader

struct VSInput
{
    [[vk::location(0)]] float3 a_Position;
    [[vk::location(1)]] float3 a_Normal;
    [[vk::location(2)]] float2 a_TextureCoord;
};

[shader("vertex")]
float4 mainVS(VSInput input) : SV_Position
{
    float4 worldPos = mul(u_Object.Model, float4(input.a_Position, 1.0));
    return mul(u_Camera.ViewProjection, worldPos);
}

// Fragment / Pixel Shader

[shader("fragment")]
void mainPS()
{
}