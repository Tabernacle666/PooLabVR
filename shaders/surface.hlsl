cbuffer Stereo:register(b0){row_major float4x4 vp[2];};
struct Point {float3 position,color;};
StructuredBuffer<Point> points:register(t0);
struct Projected {float4 position:SV_Position;float3 color:COLOR;};
Projected SurfaceVS(uint id:SV_VertexID,uint eye:SV_ViewID){
    Projected result;
    Point p=points[id];
    result.position=mul(float4(p.position,1),vp[eye]);
    result.color=p.color;
    return result;
}
float4 SurfacePS(Projected v):SV_Target{return float4(v.color,1);}
