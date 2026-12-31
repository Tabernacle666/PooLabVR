// Raw copy of the presented left eye. The bytes are already sRGB encoded.
// One thread packs two rows of four pixels and their two NV12 chroma pairs.
// All writes are aligned, including at the replicated right/bottom edges.
ByteAddressBuffer eye : register(t0);
RWByteAddressBuffer nv12 : register(u0);
cbuffer Image : register(b0) {
    uint pitch, sourceWidth, sourceHeight, width, height, scale, bgra;
};
float3 readPixel(uint2 pixel) {
    uint2 start=pixel*scale;
    float3 total=0;
    for(uint y=0;y<scale;y++)for(uint x=0;x<scale;x++){
        uint2 at=min(start+uint2(x,y),uint2(sourceWidth-1,sourceHeight-1));
        uint v=eye.Load(at.y*pitch+4*at.x);
        total+=float3(v&255,(v>>8)&255,(v>>16)&255);
    }
    return (bgra?total.bgr:total)/(255.*scale*scale);
}
// ITU-R BT.709 non-linear RGB to limited-range Y'CbCr.
float luma(float3 rgb){return dot(rgb,float3(.2126,.7152,.0722));}
uint packY(float3 rgb){return uint(round(16+219*luma(rgb)));}
uint packUV(float3 rgb){
    float2 uv=(rgb.br-luma(rgb))/(2*(1-float2(.0722,.2126)));
    uint2 codes=uint2(round(128+224*uv));
    return codes.x|(codes.y<<8);
}
[numthreads(8,8,1)]
void LaraVideoNV12(uint3 tid:SV_DispatchThreadID){
    uint2 p=tid.xy*uint2(4,2);
    if(p.x>=width||p.y>=height)return;
    uint top=0,bottom=0,uv=0;
    [unroll]for(uint pair=0;pair<2;pair++){
        uint2 q=p+uint2(pair*2,0);
        float3 a=readPixel(q),b=readPixel(q+uint2(1,0));
        float3 c=readPixel(q+uint2(0,1)),d=readPixel(q+uint2(1,1));
        top|=(packY(a)|(packY(b)<<8))<<(16*pair);
        bottom|=(packY(c)|(packY(d)<<8))<<(16*pair);
        uv|=packUV((a+b+c+d)*.25)<<(16*pair);
    }
    uint offset=p.y*width+p.x;
    nv12.Store(offset,top);
    nv12.Store(offset+width,bottom);
    nv12.Store(width*height+tid.y*width+p.x,uv);
}
