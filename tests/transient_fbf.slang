[[vk::input_attachment_index(1)]] SubpassInput<float4> g_transient;
[[vk::input_attachment_index(2)]] SubpassInput<float4> g_persistent;

struct GbufOut
{
    float4 t1 : SV_Target1;
    float4 t2 : SV_Target2;
};

[shader("vertex")]
float4 vertexMain(uint vertex_index : SV_VertexID) : SV_Position
{
    return float4(float2((vertex_index << 1) & 2, vertex_index & 2) * 2.0f - 1.0f, 0.0f, 1.0f);
}

[shader("fragment")]
GbufOut gbufMain()
{
    GbufOut output;
    output.t1 = float4(0.25f, 0.5f, 0.75f, 1.0f);
    output.t2 = float4(0.5f, 0.25f, 0.125f, 1.0f);
    return output;
}

[shader("fragment")]
float4 lightMain() : SV_Target0
{
    const float4 t1 = g_transient.SubpassLoad();
    const float4 t2 = g_persistent.SubpassLoad();
    return float4(t1.rgb + t2.rgb, 1.0f);
}
