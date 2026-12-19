#include <metal_stdlib>
using namespace metal;
struct InputVertex { packed_float2 xy; uint argb; };
struct VertexOutput { float4 position [[position]]; float4 color; };
vertex VertexOutput hb_scene_vertex(const device InputVertex *vertices [[buffer(0)]],
                                   uint index [[vertex_id]]) {
    InputVertex v=vertices[index];
    float4 rgba=float4((v.argb>>16)&255,(v.argb>>8)&255,v.argb&255,v.argb>>24)/255.0f;
    return { float4(float2(v.xy),0.0f,1.0f),rgba };
}
fragment float4 hb_scene_fragment(VertexOutput point [[stage_in]]) { return point.color; }
