struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Vertex vsMain(uint id : SV_VertexID) {
    Vertex v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}

Texture2D picture : register(t0);
SamplerState filtering : register(s0);
float4 psMain(Vertex v) : SV_Target {
    return picture.Sample(filtering, v.uv);
}
