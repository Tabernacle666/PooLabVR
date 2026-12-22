#include "../src/core/GpuInstanceVisual.h"

cbuffer OrbitFrame : register(b0) {
    row_major float4x4 viewProjection[4];
    float4 localEye[4];
    float4 metrics;
    float4 needleDirections;
    uint4 controls;
    uint4 features;
    float4 knobCenters;
    float4 knobDirections;
    float4 travelAndContext;
    float4 marks;
    float4 pointer;
    uint4 buildingText[6];
    uint4 graphicsText[4];
    float4 jointWire[8];
    uint4 shellMeta,shellContext;
    uint4 shellRows[8];
    uint4 shellInfo[4],shellRight[4];
    float4 shellHistory[80];
    float4 shellTelemetry;
    float4 shellGpuHistory[80];
    float4 shellSky;
    float4 shellVehiclePoints[3],shellVehicleGraph[40],shellVehicleState;
    row_major float4x4 organicModel;
    float4 organicParams,organicOptics;
    float4 gpuTiming;
    uint4 urbanMeta;
    uint4 urbanText[5];
    uint4 urbanPixels[288];
};
cbuffer OrbitDraw : register(b1) {
    uint vertexDescriptor;
    uint indexDescriptor;
    uint plateDescriptor;
    uint firstIndex;
    uint reserved;
};

struct VertexData {
    float3 position;
    float3 normal;
    float2 uv;
    float4 colorRoughness;
    float4 emissionMetallic;
    uint surface;
    uint part;
    float4 opticalPolicy;
};

struct OrbitFragment {
    float4 position : SV_Position;
    float3 local : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    nointerpolation float4 colorRoughness : TEXCOORD3;
    nointerpolation float4 emissionMetallic : TEXCOORD4;
    nointerpolation uint surface : TEXCOORD5;
    nointerpolation float4 opticalPolicy : TEXCOORD8;
    nointerpolation uint view : TEXCOORD6;
    nointerpolation uint part : TEXCOORD7;
};

static const uint SelectPart=1u,AdjustPart=2u,ColorPart=3u,SetPart=4u,AuxPart=10u;
static const uint FogFeature=1u,DlssFeature=2u,PatternFeature=3u,OpacityFeature=4u;
static const uint DeformationFeature=5u,GlitterFeature=6u,WidthFeature=7u;
static const uint StrengthFeature=8u,WaveSpeedFeature=9u,DurationFeature=10u;
static const uint ReflectionsFeature=11u,AntialiasingFeature=12u,PeripheralFeature=13u,SolarVisibilityFeature=14u;
static const uint ForestFogFeature=15u,ForestDewFeature=16u,ForestInsectsFeature=17u,ForestFogToneFeature=18u,ForestFogContrastFeature=19u,ForestBarkSpecularFeature=20u;
static const uint WeatherRadiusFeature=21u,WeatherIntensityFeature=22u,WeatherRainFeature=23u,WeatherSnowFeature=24u;
static const uint ForestFogAltitudeFeature=25u,MoonTintFeature=26u;

float2 Rotate(float2 p,float2 direction){
    return float2(p.x*direction.x-p.y*direction.y,p.x*direction.y+p.y*direction.x);
}

OrbitFragment PhosphorOrbitVertex(uint vertexId : SV_VertexID, uint view : SV_ViewID) {
    StructuredBuffer<VertexData> vertices = ResourceDescriptorHeap[vertexDescriptor];
    StructuredBuffer<uint> indices = ResourceDescriptorHeap[indexDescriptor];
    const VertexData vertex = vertices[indices[firstIndex + vertexId]];
    float3 local=vertex.position,normal=vertex.normal;
    if(vertex.part==SelectPart||vertex.part==AdjustPart){
        const bool select=vertex.part==SelectPart;
        const float2 center=select?knobCenters.xy:knobCenters.zw;
        const float2 direction=select?knobDirections.xy:knobDirections.zw;
        local.xy=center+Rotate(local.xy-center,direction);
        normal.xy=Rotate(normal.xy,direction);
    }else if(vertex.part==ColorPart){
        local.z+=travelAndContext.x;
    }else if(vertex.part==SetPart){
        local.z+=travelAndContext.y;
    }else if(vertex.part==AuxPart){
        local.z+=(shellContext.z&2u)!=0u?.07f:0.f;
    }
    OrbitFragment result;
    result.position = mul(float4(local,1),viewProjection[view]);
    result.local = local;
    result.normal = normal;
    result.uv = vertex.uv;
    result.colorRoughness = vertex.colorRoughness;
    result.emissionMetallic = vertex.emissionMetallic;
    result.surface = vertex.surface;
    result.opticalPolicy = vertex.opticalPolicy;
    result.view = view;
    result.part = vertex.part;
    return result;
}

#include "phosphor_glyphs.hlsli"
#include "organic_tube_v18_2.hlsli"

uint4 FeatureLabel(uint feature){
    switch(feature){
    case FogFeature:return uint4(0x20474f46u,0x534e4544u,0x00595449u,0x00000000u); // FOG DENSITY
    case DlssFeature:return uint4(0x53534c44u,0x41435320u,0x0000454cu,0x00000000u); // DLSS SCALE
    case PatternFeature:return uint4(0x49544f4du,0x50532046u,0x00444545u,0x00000000u); // MOTIF SPEED
    case OpacityFeature:return uint4(0x4341504fu,0x00595449u,0x00000000u,0x00000000u); // OPACITY
    case DeformationFeature:return uint4(0x4f464544u,0x54414d52u,0x004e4f49u,0x00000000u); // DEFORMATION
    case GlitterFeature:return uint4(0x204e5553u,0x54494c47u,0x00524554u,0x00000000u); // SUN GLITTER
    case WidthFeature:return uint4(0x54494c47u,0x20524554u,0x54444957u,0x00000048u); // GLITTER WIDTH
    case StrengthFeature:return uint4(0x45564157u,0x52545320u,0x54474e45u,0x00000048u); // WAVE STRENGTH
    case WaveSpeedFeature:return uint4(0x45564157u,0x45505320u,0x00004445u,0x00000000u); // WAVE SPEED
    case DurationFeature:return uint4(0x45564157u,0x4d414420u,0x474e4950u,0x00000000u); // WAVE DAMPING
    case ReflectionsFeature:return uint4(0x4c464552u,0x20535445u,0x53204544u,0x454e4543u);
    case AntialiasingFeature:return uint4(0x49544e41u,0x4e455243u,0x47414c45u,0x00000045u);
    case PeripheralFeature:return uint4(0x52424d4fu,0x20454741u,0x49524550u,0x00004850u);
    case SolarVisibilityFeature:return uint4(0x52424d4fu,0x53205345u,0x49454c4fu,0x0000004cu); // OMBRES SOLEIL
    case ForestFogFeature:return uint4(0x4d555242u,0x4f462045u,0x00544552u,0x00000000u);
    case ForestDewFeature:return uint4(0x45534f52u,0x00000045u,0x00000000u,0x00000000u);
    case ForestInsectsFeature:return uint4(0x5243494du,0x5541464fu,0x0000454eu,0x00000000u);
    case ForestFogToneFeature:return uint4(0x53495247u,0x55524220u,0x0000454du,0x00000000u);
    case ForestFogContrastFeature:return uint4(0x544e4f43u,0x54534152u,0x52422045u,0x00454d55u);
    case ForestBarkSpecularFeature:return uint4(0x4b524142u,0x45505320u,0x414c5543u,0x00000052u); // BARK SPECULAR
    case WeatherRadiusFeature:return uint4(0x4554454du,0x4152204fu,0x004e4f59u,0x00000000u);
    case WeatherIntensityFeature:return uint4(0x4554454du,0x4e49204fu,0x534e4554u,0x00455449u);
    case WeatherRainFeature:return uint4(0x49554c50u,0x00000045u,0x00000000u,0x00000000u);
    case WeatherSnowFeature:return uint4(0x4749454eu,0x00000045u,0x00000000u,0x00000000u);
    case ForestFogAltitudeFeature:return uint4(0x4d555242u,0x4c412045u,0x55544954u,0x00004544u);
    case MoonTintFeature:return uint4(0x454e554cu,0x49455420u,0x0045544eu,0x00000000u);
    default:return 0u;
    }
}

float Number(float2 p,float2 origin,float value,float size,uint decimals,bool percent){
    const float2 q=(p-origin)/size;
    if(any(q<0.f)||q.x>=48.f||q.y>=7.f)return 0.f;
    const uint column=uint(q.x)/6u;
    const float2 pixel=float2(q.x-float(column*6u),q.y);
    if(!isfinite(value)||value<-999.f)return Ink(column==0u?45u:32u,pixel);
    const uint scale=decimals==2u?100u:decimals==1u?10u:1u;
    const uint packed=uint(round(min(abs(value),9999.f)*scale));
    const uint integer=packed/scale;
    const uint digits=integer>=1000u?4u:integer>=100u?3u:integer>=10u?2u:1u;
    const uint sign=value<0.f?1u:0u;
    if(sign&&column==0u)return Ink(45u,pixel);
    const uint index=column-sign;
    if(index<digits){
        const uint place=digits-index-1u;
        const uint divisor=place==3u?1000u:place==2u?100u:place==1u?10u:1u;
        return Ink(48u+(integer/divisor)%10u,pixel);
    }
    if(decimals&&index==digits)return Ink(46u,pixel);
    if(decimals&&index<=digits+decimals){
        const uint divisor=index==digits+decimals?1u:10u;
        return Ink(48u+(packed/divisor)%10u,pixel);
    }
    return Ink(percent&&index==digits+(decimals?decimals+1u:0u)?37u:32u,pixel);
}

float Line(float distance,float width){
    return 1.f-smoothstep(width-.7f,width+.7f,abs(distance));
}

float Box(float2 p,float2 minimum,float2 maximum){
    const float2 d=max(minimum-p,p-maximum);
    return max(d.x,d.y);
}

static const float Pi=3.14159265f;
float Angle(float value){
    return Pi+Pi*log2(1.f+.08f*clamp(value,0.f,1000.f))/log2(81.f);
}

float Needle(float2 p,float2 d,float length){
    const float along=dot(p,d);
    const float across=dot(p,float2(-d.y,d.x));
    return Line(across,lerp(4.5f,1.1f,saturate(along/length)))*
           smoothstep(-6.f,-3.f,along)*(1.f-smoothstep(length-2.f,length,along));
}

static const float2 ScreenSize=float2(600.f,306.f);
static const float2 DialPivot=float2(328.f,154.f);

float2 StaticPlate(float2 p){
    float2 intensity=0.f;

    if(p.y<224.f){
        intensity.x+=.31f*(Line(p.x-181.f,.37f)+Line(p.x-476.f,.37f));
        if(p.x<181.f){
            intensity.x+=.84f*Word(p,float2(18,14),uint4(0x54414546u,0x53455255u,0x00000000u,0x00000000u),1.62f);
        }else if(p.x>=478.f){
            intensity.x+=.65f*Word(p,float2(493,25),uint4(0x00535046u,0u,0u,0u),1.67f);
            if(p.x<584.f)intensity.x+=.36f*Line(p.y-72.f,.37f);
        }else{
            const float2 d=p-DialPivot;
            const float r=length(d);
            if(d.y<=10.f&&r>=68.f&&r<=151.f){
                const float u=1.f-atan2(max(-d.y,0.f),d.x)/Pi;
                const float tickDistance=abs(frac(u*(41.f+16.f*u)+.5f)-.5f);
                intensity.x+=(Line(r-101.f,.71f)*.48f+
                         (1.f-smoothstep(.12f,.30f,tickDistance))*smoothstep(94.f,95.f,r)*
                         (1.f-smoothstep(100.f,101.f,r))*.74f)*step(d.y,1.f);
                static const float labels[9]={0.f,10.f,25.f,50.f,100.f,200.f,400.f,700.f,1000.f};
                [unroll]for(uint j=0;j<9u;j++){
                    const float a=Angle(labels[j]);
                    const float2 direction=float2(cos(a),sin(a));
                    const float2 target=DialPivot+direction*119.f;
                    const float2 mark=DialPivot+direction*97.f;
                    const float2 e=p-mark;
                    const uint digits=j==0u?1u:j<4u?2u:j<8u?3u:4u;
                    intensity.x+=.86f*Number(p,target-float2(3.3f*float(digits+1),4.f),
                                                    labels[j],1.1f,0u,true);
                    intensity.x+=.71f*Line(dot(e,float2(-direction.y,direction.x)),.7f)*
                          (1.f-smoothstep(5.f,6.f,abs(dot(e,direction))));
                }
            }
            intensity.x+=.67f*Word(p,float2(219,178),uint4(0x444e4552u,0x00005245u,0x00000000u,0x00000000u),1.43f);
            intensity.y+=.74f*Word(p,float2(358,178),uint4(0x44414548u,0x4d4f4f52u,0x00000000u,0x00000000u),1.43f);
        }
    }

    const float band=Box(p,float2(10,233),float2(588,281));
    intensity.x+=(.030f*step(band,0.f)+.43f*Line(band,.49f));
    return intensity;
}

[numthreads(8,8,1)]
void PhosphorOrbitPlate(uint3 id : SV_DispatchThreadID){
    RWTexture2D<float2> plate=ResourceDescriptorHeap[plateDescriptor];
    uint width,height;
    plate.GetDimensions(width,height);
    if(id.x>=width||id.y>=height)return;
    const float2 uv=(float2(id.xy)+.5f)/float2(width,height);
    plate[id.xy]=StaticPlate(uv*ScreenSize);
}

float FeatureRows(float2 p){
    if(p.y>=205.f&&features.y>=PatternFeature&&features.y<=DurationFeature)
        return .54f*Word(p,float2(18,205),uint4(0x424d454du,0x454e4152u,0x00000000u,0x00000000u),1.42f);
    if(p.y<31.f||p.y>=199.f)return 0.f;
    const uint row=uint((p.y-31.f)/21.f);
    const uint feature=row<6u?(features.x>>(5u*row))&31u:((features.w>>8u)>>(5u*(row-6u)))&31u;
    if(!feature)return 0.f;
    const float y=21.f*float(row);
    const bool selected=feature==features.y;
    const float border=Box(p,float2(9,32+y),float2(171,51+y));
    return (selected?.085f*step(border,0.f)+.56f*Line(border,.47f):0.f)+
           (selected?.97f:.72f)*Word(p,float2(18,38+y),FeatureLabel(feature),1.42f);
}

float ContextReadings(float2 p){
    if(features.y==DlssFeature){
        return .65f*(Word(p,float2(486,85),uint4(0x45544e49u,0x00454e52u,0x00000000u,0x00000000u),1.54f)+
                     Word(p,float2(486,145),uint4(0x54524f53u,0x00004549u,0x00000000u,0x00000000u),1.54f))+
               .97f*(Word(p,float2(486,104),graphicsText[2],1.62f)+
                     Word(p,float2(486,164),graphicsText[3],1.62f));
    }
    if(features.z!=FogFeature)return 0.f;
    const uint4 top=uint4(0x45522054u,0x20312046u,0x0000004du,0x00000000u);
    const uint4 bottom=uint4(0x45522054u,0x20352046u,0x0000004du,0x00000000u);
    return .65f*(Word(p,float2(493,85),top,1.67f)+Word(p,float2(493,145),bottom,1.67f))+
           .97f*(Number(p,float2(493,104),travelAndContext.z,2.23f,0u,true)+
                 Number(p,float2(493,164),travelAndContext.w,2.23f,0u,true))+
           (p.x<584.f?.36f*Line(p.y-132.f,.37f):0.f);
}

float BandMark(float2 p,float mark,float y,float height,float width){
    const float x=lerp(181.f,473.f,mark);
    return Line(p.x-x,width)*Line(p.y-y,height);
}

float3 RadioBand(float2 p,float3 phosphor,float3 amber){
    const uint feature=features.y;
    if(feature==DlssFeature||(feature>=ReflectionsFeature&&feature<=SolarVisibilityFeature)){
        const float titles=Word(p,float2(194,238),uint4(0x414d4544u,0x0045444eu,0x00000000u,0x00000000u),1.3f)+
            Word(p,float2(390,238),uint4(0x4c505041u,0x45555149u,0x00000000u,0x00000000u),1.3f);
        return phosphor*(.85f*Word(p,float2(20,250),FeatureLabel(feature),1.62f)+.55f*titles+
            Word(p,float2(390,255),graphicsText[1],1.56f))+
            amber*Word(p,float2(194,255),graphicsText[0],1.56f);
    }
    const bool exterior=feature>=ForestFogFeature&&feature<=MoonTintFeature;
    const bool percent=(exterior&&feature!=WeatherRadiusFeature&&feature!=ForestFogAltitudeFeature)||feature==DlssFeature||feature==OpacityFeature||
        feature==GlitterFeature||feature==StrengthFeature;
    const bool speed=feature==PatternFeature||feature==WaveSpeedFeature;
    const uint decimals=feature==ForestFogAltitudeFeature?1u:feature==FogFeature||feature==DurationFeature||speed?2u:0u;
    const uint4 unit=(feature==WeatherRadiusFeature||feature==ForestFogAltitudeFeature)?uint4(0x4du,0u,0u,0u):speed?uint4(0x00000058u,0x00000000u,0x00000000u,0x00000000u):
        feature==DeformationFeature?uint4(0x00005850u,0x00000000u,0x00000000u,0x00000000u):
        feature==WidthFeature?uint4(0x00474544u,0x00000000u,0x00000000u,0x00000000u):
        feature==DurationFeature?uint4(0x00000053u,0x00000000u,0x00000000u,0x00000000u):0u;
    const float text=Word(p,float2(20,250),FeatureLabel(feature),1.62f)+
        Number(p,float2(507,248),marks.w,2.02f,decimals,percent)+
        Word(p,float2(570,251),unit,1.2f);
    float3 color=phosphor*.84f*text;
    if(exterior&&(feature<=ForestInsectsFeature||feature==WeatherRainFeature||feature==WeatherSnowFeature||feature==MoonTintFeature))color+=phosphor*Word(p,float2(507,265),graphicsText[0],1.2f);
    if(p.x>=180.f&&p.x<=474.f){
        color+=phosphor*.38f*Line(p.y-257.f,.51f);
        if((features.w&1u)!=0u)color+=phosphor*.20f*Line(p.y-257.f,2.7f)*
            Line(frac((p.x-181.f)/29.2f+.5f)*29.2f-14.6f,.49f);
    }
    if((features.w&1u)!=0u)color+=phosphor*.44f*BandMark(p,0.f,257.f,5.f,.75f);
    color+=phosphor*.44f*BandMark(p,1.f,257.f,5.f,.75f);
    color+=float3(.36f,.75f,1.f)*BandMark(p,marks.y,248.f,3.5f,1.15f);
    if(marks.z>=0.f)color+=amber*BandMark(p,marks.z,267.f,3.5f,1.15f);
    color+=float3(.69f,1.f,.62f)*BandMark(p,marks.x,257.f,6.1f,1.85f);
    return color;
}

float JointSegment(float2 p,float2 a,float2 b){
    const float2 d=b-a;
    return 1.f-smoothstep(.45f,1.45f,length(p-a-d*saturate(dot(p-a,d)/max(.001f,dot(d,d)))));
}
float2 JointCorner(uint corner,bool second){
    const float4 vertex=jointWire[corner];
    return second?vertex.zw:vertex.xy;
}
float JointMesh(float2 p,bool second){
    static const uint2 edges[18]={
        uint2(0,1),uint2(0,2),uint2(0,4),uint2(1,3),uint2(1,5),uint2(2,3),
        uint2(2,6),uint2(3,7),uint2(4,5),uint2(4,6),uint2(5,7),uint2(6,7),
        uint2(0,3),uint2(4,7),uint2(0,6),uint2(1,7),uint2(2,7),uint2(0,5)
    };
    float intensity=0.f;
    [unroll] for(uint i=0;i<18;++i)
        intensity=max(intensity,JointSegment(p,JointCorner(edges[i].x,second),JointCorner(edges[i].y,second)));
    return intensity;
}

bool ShellDial(){return shellContext.y==7u&&shellMeta.z==0u;}
float ShellRows(float2 p){
    if(p.y<31.f||p.y>=199.f)return 0.f;
    const uint row=uint((p.y-31.f)/21.f);
    const float y=21.f*float(row);
    const bool selected=row==shellMeta.y;
    const float border=Box(p,float2(9,32+y),float2(171,51+y));
    return (selected?.085f*step(border,0.f)+.56f*Line(border,.47f):0.f)+
        (selected?.97f:.72f)*Word(p,float2(18,38+y),shellRows[row],1.42f);
}
float DemoSegment(float2 p,float2 a,float2 b){
    const float2 d=b-a;
    return 1.f-smoothstep(.5f,1.6f,length(p-a-d*saturate(dot(p-a,d)/max(.001f,dot(d,d)))));
}
float3 ShellPanel(float2 p,float3 green,float3 amber){
    float3 c=green*(Word(p,float2(193,14),shellInfo[0],1.75f)+
        .75f*Word(p,float2(193,190),shellInfo[1],1.50f)+.65f*Word(p,float2(193,207),shellInfo[2],1.38f));
    c+=amber*Ink(65u+min(shellMeta.z,25u),(p-float2(457,14))/1.8f);
    const uint kind=shellContext.y;
    const uint feature=(shellContext.z&4u)!=0u?shellContext.z>>8u:0u;
    const bool flora=shellContext.x==6u;
    const bool graph=kind==1u||(flora?shellMeta.z==1u:shellMeta.z==2u);
    const float2 d=p-float2(328,112);
    if(shellContext.x==8u&&(shellContext.z&256u)!=0u){
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            float x=(p.x-202.f)*39.f/252.f;uint j=min((uint)x,38u);
            float2 v=lerp(shellVehicleGraph[j].xy,shellVehicleGraph[j+1u].xy,saturate(x-j));
            c+=green*.22f*Line(p.y-109.f,.7f);
            c+=green*Line(p.y-(109.f-61.f*v.x),1.1f);
            c+=amber*.55f*(Line(p.y-(109.f-61.f*v.y),.65f)+Line(p.y-(109.f+61.f*v.y),.65f));
        }
    }else if(shellContext.x==7u&&(shellContext.w&16u)!=0u){
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            float x=(p.x-202.f)*39.f/252.f;uint j=min((uint)x,38u);
            float2 v=lerp(shellVehicleGraph[j].xy,shellVehicleGraph[j+1u].xy,saturate(x-j));
            c+=green*.15f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(p.x-302.8f,.6f));
            c+=green*Line(p.y-(175.f-132.f*saturate(v.x)),1.2f);
            c+=amber*Line(p.y-(175.f-132.f*saturate(v.y)),1.2f);
        }
        c+=green*Number(p,float2(202,178),40.f,1.05f,0u,false);
        c+=green*Number(p,float2(291,178),112.f,1.05f,0u,false);
        c+=green*Number(p,float2(411,178),10000.f,1.05f,0u,false);
        c+=green*Word(p,float2(202,34),uint4(0x455a4953u,0x4du,0u,0u),1.05f);
        c+=amber*Word(p,float2(354,34),uint4(0x4e554f43u,0x54u,0u,0u),1.05f);
    }else if(shellContext.x==7u&&(shellContext.w&4u)!=0u){
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            const float altitude=120.f*saturate((p.x-202.f)/252.f);
            float radius=shellVehicleGraph[3].y;
            [unroll]for(uint k=0u;k<3u;++k){
                const float2 a=shellVehicleGraph[k].xy,b=shellVehicleGraph[k+1u].xy;
                if(altitude>=a.x&&altitude<=b.x)radius=lerp(a.y,b.y,saturate((altitude-a.x)/max(1.f,b.x-a.x)));
            }
            const float y=radius<=140.f?.4f*(radius-10.f)/130.f:.4f+.6f*log(radius/140.f)/log(10000.f/140.f);
            c+=green*.17f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(frac((p.x-202.f)/63.f)*63.f,.6f));
            c+=green*Line(p.y-(175.f-132.f*y),1.2f);
            const uint field=min(shellMeta.z,5u);
            const uint selected=field==0u?0u:field<=2u?1u:field<=4u?2u:3u;
            [unroll]for(uint k=0u;k<4u;++k){
                const float2 pt=shellVehicleGraph[k].xy;
                const float n=pt.y<=140.f?.4f*(pt.y-10.f)/130.f:.4f+.6f*log(pt.y/140.f)/log(10000.f/140.f);
                const float2 xy=float2(202.f+252.f*pt.x/120.f,175.f-132.f*n);
                c+=(k==selected?amber:green)*Line(length(p-xy)-4.f,1.f);
            }
            c+=amber*.5f*Line(p.x-(202.f+252.f*saturate(shellVehicleState.x/120.f)),.7f);
        }
        c+=green*Number(p,float2(202,178),0.f,1.15f,0u,false);
        c+=green*Number(p,float2(414,178),120.f,1.15f,0u,false);
        c+=amber*Word(p,float2(202,34),uint4(0x2058414du,0x4d4b3031u,0u,0u),1.15f);
    }else if(shellContext.x==6u&&shellMeta.z==0u){
        const float target=metrics.w>0.f?1000.f/metrics.w:72.f;
        const float maximum=max(90.f,target*1.25f);
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            const float j=(p.x-202.f)*(79.f/252.f);
            const uint index=min((uint)j,78u);
            const float a=shellGpuHistory[index].w,b=shellGpuHistory[index+1u].w;
            c+=green*.15f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(frac((p.x-202.f)/42.f)*42.f,.6f));
            c+=amber*.5f*Line(p.y-(175.f-132.f*saturate(target/maximum)),.7f);
            if((shellContext.z&8u)!=0u&&a>=0.f&&b>=0.f){
                const float fps=lerp(a,b,saturate(j-index));
                c+=green*Line(p.y-(175.f-132.f*saturate(fps/maximum)),1.3f);
                if(shellHistory[min((uint)round(j),79u)].z>.5f)c+=float3(.3f,.5f,.7f)*.3f;
            }
        }
        c+=green*.8f*Word(p,float2(206,34),uint4(0x20535046u,0x5330322fu,0u,0u),1.25f);
        if((shellContext.z&8u)!=0u)c+=amber*Number(p,float2(292,34),shellGpuHistory[79].w,1.25f,1u,false);
        c+=amber*.7f*Number(p,float2(206,178),target,1.15f,0u,false);
        c+=green*.8f*Number(p,float2(375,178),maximum,1.15f,0u,false);
    }else if(flora&&shellMeta.z==2u){
        const float4 curve=shellVehiclePoints[0];
        const float reach=max(20.f,curve.x);
        const float pivot=clamp(curve.y,1.f,reach-1.f)/reach;
        const float level=saturate(curve.z),slope=saturate(curve.w);
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            const float x=(p.x-202.f)/252.f;
            const float t=saturate((x-pivot)/(1.f-pivot));
            const float w=x<=pivot?lerp(1.f,level,x/pivot):
                level*lerp(1.f-t,1.f-log(1.f+9.f*t)/log(10.f),slope);
            c+=green*.15f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(frac((p.x-202.f)/63.f)*63.f,.6f));
            c+=green*Line(p.y-(175.f-132.f*saturate(w)),1.2f);
            const float2 curvePivot=float2(202.f+252.f*pivot,175.f-132.f*level);
            c+=amber*(.35f*Line(p.x-curvePivot.x,.6f)+Line(length(p-curvePivot)-4.f,1.f));
        }
        c+=green*.8f*Number(p,float2(206,34),100.f,1.2f,0u,false);
        c+=amber*Number(p,float2(297,34),curve.y,1.2f,0u,false);
        c+=amber*Number(p,float2(365,34),100.f*level,1.2f,0u,false);
        c+=green*.8f*Number(p,float2(206,178),0.f,1.2f,0u,false);
        c+=green*.8f*Number(p,float2(375,178),reach,1.2f,0u,false);
    }else if((flora?shellMeta.z==3u:shellMeta.z==1u)&&kind!=7u){
        c+=green*.5f*Line(p.y-100.f,.55f)*step(208.f,p.x)*step(p.x,448.f);
        c+=green*Word(p,float2(211,66),shellInfo[1],1.75f);
        c+=amber*Word(p,float2(211,116),shellInfo[2],1.45f);
        c+=green*.7f*Word(p,float2(211,143),shellInfo[3],1.8f);
    }else if(shellMeta.z==0u&&feature==DlssFeature){
        const float scale=saturate(marks.w*.01f);
        const float2 halfSize=float2(92,61);
        c+=green*.45f*Line(Box(p, float2(328,110)-halfSize,float2(328,110)+halfSize),.7f);
        c+=green*.25f*step(Box(p,float2(328,110)-halfSize*scale,float2(328,110)+halfSize*scale),0.f);
        c+=green*Line(Box(p,float2(328,110)-halfSize*scale,float2(328,110)+halfSize*scale),1.2f);
        c+=amber*Number(p,float2(299,103),100.f*scale*scale,1.7f,0u,true);
    }else if(shellMeta.z==0u&&feature==FogFeature){
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            const float t=(p.x-202.f)/252.f;
            c+=green*.16f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(frac((p.x-202.f)/42.f)*42.f,.6f));
            c+=green*Line(p.y-(175.f-132.f*exp(-max(marks.w,0.f)*t*10.f)),1.3f);
        }
    }else if(shellMeta.z==0u&&feature==ForestFogAltitudeFeature){
        const float h=160.f-90.f*marks.x;
        if(p.x>=205.f&&p.x<=451.f){
            c+=green*.7f*Line(p.y-161.f,1.2f);
            const float treeX=frac((p.x-205.f)/61.f)*61.f-30.f;
            c+=green*.55f*step(abs(treeX),max(0.f,(p.y-58.f)*.29f))*step(58.f,p.y)*step(p.y,145.f);
            c+=green*.20f*exp(-pow((p.y-h)/12.f,2.f));
            c+=amber*.65f*Line(p.y-h,.75f);
        }
    }else if(shellMeta.z==0u&&feature==MoonTintFeature){
        const float disk=step(length(d),53.f);
        c+=disk*lerp(float3(.55f,.54f,.50f),float3(.51f,.72f,.91f),marks.x)*.88f;
        c+=green*.5f*Line(length(d)-53.f,1.f);
    }else if(shellMeta.z==0u&&feature==AntialiasingFeature){
        if(p.x>=212.f&&p.x<=444.f&&p.y>=43.f&&p.y<=175.f){
            const float stair=166.f-12.f*floor((p.x-212.f)/22.f);
            const float smooth=166.f-(p.x-212.f)*.54f;
            c+=green*.22f*(Line(frac((p.x-212.f)/22.f)*22.f,.55f)+Line(frac((p.y-43.f)/12.f)*12.f,.55f));
            c+=green*Line(p.y-lerp(stair,smooth,marks.x),2.f);
        }
    }else if(shellMeta.z==0u&&feature==WidthFeature){
        const float2 pivot=float2(328,170);
        const float a=marks.w*Pi/180.f;
        const float2 e=float2(107.f*sin(a),-107.f*cos(a));
        c+=amber*(DemoSegment(p,pivot,pivot+e)+DemoSegment(p,pivot,pivot+float2(-e.x,e.y)));
        c+=green*.6f*DemoSegment(p,pivot,pivot+float2(0,-110));
    }else if(shellMeta.z==0u&&(shellContext.z&64u)!=0u&&shellSky.x>=0.f){
        const float2 center=float2(328,112);
        const float phase=(shellSky.x-12.f)*Pi/12.f;
        const float2 sun=center+float2(sin(phase)*72.f,-cos(phase)*72.f);
        const float2 moon=center-(sun-center);
        c+=green*.35f*Line(length(p-center)-72.f,.7f);
        c+=green*.65f*DemoSegment(p,center-float2(105,0),center+float2(105,0));
        c+=amber*(Line(length(p-sun)-9.f,1.f)+.5f*shellSky.z*step(length(p-sun),8.f));
        c+=float3(.55f,.73f,1.f)*(Line(length(p-moon)-7.f,1.f)+.5f*shellSky.w*step(length(p-moon),6.f));
        c+=green*Number(p,float2(290,106),shellSky.x,1.6f,2u,false);
    }else if((shellContext.z&128u)!=0u&&(shellContext.w&8u)!=0u){
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            const float x=saturate((p.x-202.f)/252.f)*39.f;
            const uint j=min((uint)x,38u);
            const float torque=lerp(shellVehicleGraph[j].y,shellVehicleGraph[j+1u].y,saturate(x-j));
            c+=green*.18f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(frac((p.x-202.f)/42.f)*42.f,.6f));
            c+=green*Line(p.y-(175.f-132.f*saturate(torque/150.f)),1.4f);
            [unroll]for(uint k=0;k<6u;++k){
                const float2 pt=shellVehicleGraph[k].zw;
                const float2 xy=float2(202.f+252.f*pt.x/8000.f,175.f-132.f*saturate(pt.y/150.f));
                c+=(k==(uint)shellVehicleState.y?amber:green)*Line(length(p-xy)-4.f,1.f);
            }
            if(shellVehicleState.w>0.f)c+=amber*.55f*Line(p.x-(202.f+252.f*saturate(shellVehicleState.x/8000.f)),.7f);
        }
        c+=green*.7f*Number(p,float2(205,178),8000.f,1.1f,0u,false);
        c+=green*.7f*Number(p,float2(395,178),150.f,1.1f,0u,false);
    }else if((shellContext.z&128u)!=0u){
        const bool volume=(shellContext.w&2u)!=0u;
        if(volume||shellMeta.z!=0u){
            if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
                const float x=saturate((p.x-202.f)/252.f)*39.f;
                const uint j=min((uint)x,38u);
                const float4 a=shellVehicleGraph[j],b=shellVehicleGraph[j+1u];
                const float4 v=lerp(a,b,saturate(x-j));
                c+=green*.18f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(frac((p.x-202.f)/42.f)*42.f,.6f));
                if(volume||(a.x>=0.f&&b.x>=0.f)){
                    const float y=175.f-132.f*saturate(volume?v.y/500.f:v.x/7800.f);
                    c+=green*Line(p.y-y,1.4f);
                }
                if(volume){
                    [unroll]for(uint k=0u;k<3u;++k){
                        const float2 xy=float2(202.f+252.f*shellVehiclePoints[k].x/7800.f,175.f-132.f*shellVehiclePoints[k].y/500.f);
                        c+=amber*(Line(length(p-xy)-4.f,.8f)+.55f*step(length(p-xy),2.f));
                    }
                    if(shellVehicleState.w>0.f)c+=amber*.55f*Line(p.x-(202.f+252.f*saturate(shellVehicleState.x/7800.f)),.7f);
                }
            }
            c+=amber*.8f*Word(p,float2(206,34),volume?uint4(0x4e494147u,0x5052202fu,0x4du,0u):uint4(0x204d5052u,0x2056494cu,0x53303145u,0u),1.15f);
        }else{
            const float r=54.f;
            c+=green*(Line(length(d)-r,1.f)+.4f*Line(length(d)-r-8.f,.7f));
            c+=amber*Number(p,float2(295,101),shellVehicleState.x,2.f,0u,false);
        }
    }else if(graph||kind==7u||(kind==6u&&feature==WeatherIntensityFeature)){
        const bool weather=kind==6u&&!graph;
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            const float t=(p.x-202.f)/252.f;
            const float j=t*79.f;
            const uint index=min((uint)j,78u);
            const bool gpuGraph=(shellContext.z&16u)!=0u;
            const bool splitGpu=(shellContext.z&32u)!=0u;
            const float4 a=gpuGraph?shellGpuHistory[index]:shellHistory[index];
            const float4 b=gpuGraph?shellGpuHistory[index+1u]:shellHistory[index+1u];
            const float4 v=lerp(a,b,saturate(j-index));
            const float maximum=weather?200.f:56.f;
            c+=green*.18f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(frac((p.x-202.f)/42.f)*42.f,.6f));
            if((shellContext.z&8u)!=0u){
                if(weather){
                    if(a.w>=0.f&&b.w>=0.f)c+=green*Line(p.y-(175.f-132.f*saturate(v.w*.5f)),1.3f);
                }else if(gpuGraph){
                    if(splitGpu){
                        if(a.y>=0.f&&b.y>=0.f)c+=green*Line(p.y-(175.f-132.f*saturate(v.y/maximum)),1.3f);
                        if(a.z>=0.f&&b.z>=0.f)c+=amber*Line(p.y-(175.f-132.f*saturate(v.z/maximum)),1.0f);
                    }else if(a.x>=0.f&&b.x>=0.f)c+=green*Line(p.y-(175.f-132.f*saturate(v.x/maximum)),1.3f);
                }else{
                    if(a.x>=0.f&&b.x>=0.f)c+=green*Line(p.y-(175.f-132.f*saturate(v.x/maximum)),1.3f);
                    if(a.y>=0.f&&b.y>=0.f)c+=amber*Line(p.y-(175.f-132.f*saturate(v.y/maximum)),1.0f);
                    if(metrics.w>0.f){
                        c+=green*.3f*Line(p.y-(175.f-132.f*saturate(metrics.w/maximum)),.6f);
                        c+=green*.3f*Line(p.y-(175.f-132.f*saturate(2.f*metrics.w/maximum)),.6f);
                    }
                    if(shellHistory[min((uint)round(j),79u)].z>.5f)c+=float3(.3f,.5f,.7f)*.3f;
                }
            }
        }
        c+=green*.8f*Word(p,float2(206,34),weather?uint4(0x4c454552u,0u,0u,0u):(shellContext.z&16u)!=0u?((shellContext.z&32u)!=0u?uint4(0x45524944u,0x43205443u,0x55504d4fu,0x4554u):uint4(0x20555047u,0x2058414du,0x454c4946u,0u)):uint4(0x2f425553u,0x20555043u,0x3032u,0u),1.25f);
        c+=amber*.8f*Word(p,float2(206,178),weather?uint4(0x303032u,0u,0u,0u):uint4(0x4d203635u,0x53u,0u,0u),1.15f);
    }else if(kind==6u||kind==3u){
        if(p.x>=202.f&&p.x<=454.f&&p.y>=43.f&&p.y<=175.f){
            const float t=(p.x-202.f)/252.f;
            c+=green*.18f*(Line(frac((p.y-43.f)/33.f)*33.f,.6f)+Line(frac((p.x-202.f)/42.f)*42.f,.6f));
            const float strength=shellContext.w?marks.x:.65f;
            float y=112.f;
            if(kind==3u&&!graph){
                const float amplitude=feature==StrengthFeature?strength:.75f;
                const float frequency=feature==WaveSpeedFeature||feature==PatternFeature?8.f+strength*35.f:25.f;
                const float damping=feature==DurationFeature?3.f/max(.25f,marks.w):1.5f;
                y-=52.f*amplitude*sin(t*frequency)*exp(-t*damping);
            }
            else if(kind==6u&&!graph)y-=42.f*strength*(.35f+pow(max(0.f,sin(t*15.f)),5.f));
            else y+=t<.5f?-18.f:28.f;
            if(graph||kind==7u)y+=5.f*sin(t*110.f)+3.f*sin(t*61.f);
            c+=green*Line(p.y-y,1.2f);
            if(graph||kind==7u)c+=amber*.75f*(Line(p.x-328.f,.6f)+Line(p.y-107.f,.5f));
        }
        c+=amber*.75f*Word(p,float2(206,34),uint4(0x4f4d4544u,0u,0u,0u),1.25f);
    }else if(kind==2u){
        const float r=18.f+47.f*(shellContext.w?marks.x:.65f);
        c+=green*(Line(length(d)-r,1.f)+.38f*Line(length(d)-68.f,.7f)+
            .7f*Line(d.y,.7f)*step(0.f,d.x)*step(d.x,r)+.9f*step(length(d),3.f));
    }else if(kind==4u){
        const float r=55.f;
        const float v=shellContext.w?marks.x:.5f;
        c+=green*(Line(length(d)-r,1.1f)+.25f*step(length(d),r)*saturate((d.x+r)/(2.f*r)));
        c+=amber*.85f*Line(length(d-float2(-16.f,-18.f))-lerp(4.f,32.f,v),1.4f)*step(length(d),r);
    }else if(kind==5u){
        const float2 a=float2(267,83),b=float2(327,54),e=float2(390,83),f=float2(330,112);
        const float2 dy=float2(0,49);
        c+=green*(DemoSegment(p,a,b)+DemoSegment(p,b,e)+DemoSegment(p,e,f)+DemoSegment(p,f,a)+
            DemoSegment(p,a,a+dy)+DemoSegment(p,e,e+dy)+DemoSegment(p,f,f+dy)+
            DemoSegment(p,a+dy,f+dy)+DemoSegment(p,f+dy,e+dy));
        c+=amber*(DemoSegment(p,f,f+float2(86,0))+DemoSegment(p,f,f+float2(0,-73))+DemoSegment(p,f,f+float2(-67,53)));
    }
    return c;
}
float3 ShellBand(float2 p,float3 green,float3 amber){
    if(shellContext.x==0u&&(shellContext.z&1u)==0u){
        return green*(Word(p,float2(20,250),uint4(0x47445542u,0x49205445u,0x4547414du,0u),1.5f)+
            Number(p,float2(435,248),metrics.w>0.f?metrics.w:-1000.f,2.f,2u,false)+
            Word(p,float2(562,251),uint4(0x534du,0u,0u,0u),1.3f));
    }
    float3 c=green*.85f*Word(p,float2(20,250),shellInfo[0],1.48f);
    c+=amber*Word(p,float2(shellContext.w?480:206,250),shellInfo[3],1.12f);
    if(shellContext.w){
        if(p.x>=180.f&&p.x<=474.f)c+=green*(.38f*Line(p.y-257.f,.51f)+
            .20f*Line(p.y-257.f,2.7f)*Line(frac((p.x-181.f)/29.2f+.5f)*29.2f-14.6f,.49f));
        c+=green*.44f*(BandMark(p,0.f,257.f,5.f,.75f)+BandMark(p,1.f,257.f,5.f,.75f));
        c+=float3(.36f,.75f,1.f)*BandMark(p,marks.y,248.f,3.5f,1.15f);
        if(marks.z>=0.f)c+=amber*BandMark(p,marks.z,267.f,3.5f,1.15f);
        c+=float3(.69f,1.f,.62f)*BandMark(p,marks.x,257.f,6.1f,1.85f);
    }
    return c;
}
float3 ShellRight(float2 p,float3 green){
    if(shellContext.x==0u&&shellRight[0].x==0u){
        const float gpuMs=gpuTiming.x>0.f?gpuTiming.x:-1000.f;
        return green*(Number(p,float2(493,44),metrics.x,2.23f,1u,false)+
            .65f*Word(p,float2(493,85),uint4(0x20555047u,0x534du,0u,0u),1.67f)+
            Number(p,float2(493,104),gpuMs,2.0f,2u,false)+
            .65f*Word(p,float2(493,145),uint4(0x20555043u,0x534du,0u,0u),1.67f)+
            Number(p,float2(493,164),shellTelemetry.y,2.0f,2u,false));
    }
    float r=0.f;
    [unroll]for(uint row=0;row<4u;++row)
        r+=Word(p,float2(484,36+46*row),shellRight[row],1.00f);
    return green*r;
}

float3 Hologram(float2 uv){
    const float2 p=saturate(uv)*ScreenSize;
    const float3 phosphor=float3(.43f,1.f,.45f);
    const float3 amber=float3(1.f,.43f,.08f);
    if(urbanMeta.x){
        float3 c=float3(.012f,.026f,.020f);
        if(p.x<324.f&&p.y<272.f){
            float2 uvThumb=(p-float2(6,43))/float2(310,205);
            if(all(uvThumb>=0.f)&&all(uvThumb<1.f)){
                uint2 pixel=uint2(uvThumb*float2(96,48));
                uint k=pixel.y*96u+pixel.x;
                uint4 packed=urbanPixels[k/16u];
                uint col=(packed[(k/4u)%4u]>>(8u*(k%4u)))&255u;
                if(col)c=float3(float(col>>5)/7.f,float((col>>2)&7u)/7.f,float(col&3u)/3.f)*.8f;
            }
        }
        c+=phosphor*Word(p,float2(12,12),urbanText[0],2.5f);
        c+=phosphor*Word(p,float2(337,50),urbanText[1],2.0f);
        c+=phosphor*Word(p,float2(337,95),urbanText[2],2.65f);
        c+=phosphor*Word(p,float2(337,137),urbanText[3],2.65f);
        c+=phosphor*Word(p,float2(337,179),urbanText[4],2.65f);
        const float3 status=urbanMeta.z?phosphor:amber;
        const uint4 label=urbanMeta.z?uint4(0x54455250u,0,0,0):uint4(0x514f4c42u,0x4555u,0,0);
        c+=status*Word(p,float2(337,226),label,2.5f);
        c+=phosphor*Number(p,float2(12,276),float(urbanMeta.x),2.1f,0u,false);
        c+=phosphor*Number(p,float2(535,276),float(urbanMeta.y),2.1f,0u,false);
        if(p.x>=78&&p.x<=510&&abs(p.y-286.f)<4.f)c+=phosphor*.26f;
        const float marker=78.f+432.f*float(urbanMeta.x-1u)/max(1.f,float(urbanMeta.y-1u));
        if(abs(p.x-marker)<5.f&&abs(p.y-286.f)<10.f)c+=phosphor;
        return saturate(c);
    }
    if((shellContext.z&0x80000000u)!=0u){
        // Dedicated review display; do not blend the legacy printed FPS
        // plate, menu, editor panel or telemetry labels under these values.
        float3 c=float3(.007f,.025f,.016f);
        if((shellContext.z&0x40000000u)!=0u){
            c+=phosphor*Word(p,float2(12,10),shellInfo[0],1.8f);
            c+=amber*(Word(p,float2(12,41),shellInfo[1],1.25f)+
                      Number(p,float2(115,41),shellVehiclePoints[0].z,1.5f,1u,false));
            c+=phosphor*Word(p,float2(218,41),shellInfo[2],1.25f);
            if(shellVehiclePoints[1].x>0.f)
                c+=phosphor*Number(p,float2(300,41),shellVehiclePoints[1].x,1.5f,1u,false);
            else
                c+=phosphor*Word(p,float2(300,41),uint4(0x4954414eu,0x46u,0,0),1.25f);
            c+=phosphor*Word(p,float2(406,41),uint4(0x434f4c42u,0x43412053u,0x53464954u,0),1.25f);
            const float3 colors[8]={OASIS_TERRITORY_PALETTE};
            [unroll]for(uint i=0;i<8u;++i){
                const float2 origin=float2(12.f+294.f*(i/4u),82.f+44.f*(i%4u));
                const float2 offset=abs(p-origin-float2(9,8));
                c+=colors[i]*float(all(offset<float2(9,8)));
                c+=phosphor*Word(p,origin+float2(27,0),shellRows[i],1.25f);
                const uint4 count=i<4u?graphicsText[i&3u]:shellRight[i&3u];
                c+=colors[i]*Word(p,origin+float2(183,0),count,1.5f);
            }
            c+=phosphor*Word(p,float2(12,285),shellInfo[3],1.2f);
            return saturate(c);
        }
        c+=phosphor*Word(p,float2(12,10),uint4(0x2032474du,0x52524554u,0x524f5449u,0x59u),1.65f);
        c+=amber*(Word(p,float2(302,10),uint4(0x4d4544u,0,0,0),1.25f)+
                  Number(p,float2(346,10),shellVehiclePoints[0].z,1.5f,1u,false));
        c+=phosphor*Word(p,float2(435,10),uint4(0x425550u,0,0,0),1.25f);
        if(shellVehiclePoints[1].x>0.f)
            c+=phosphor*Number(p,float2(479,10),shellVehiclePoints[1].x,1.5f,1u,false);
        else
            c+=phosphor*Word(p,float2(479,10),uint4(0x4954414eu,0x46u,0,0),1.25f);
        [unroll]for(uint i=0;i<4u;++i)
            c+=phosphor*Word(p,float2(12+146*i,38),graphicsText[i],1.2f);
        c+=phosphor*Word(p,float2(12,66),uint4(0x20555043u,0x534du,0x0u,0x0u),1.3f);
        c+=phosphor*Number(p,float2(82,66),shellVehiclePoints[0].x,1.5f,2u,false);
        c+=phosphor*Word(p,float2(202,66),uint4(0x20555047u,0x534du,0x0u,0x0u),1.3f);
        c+=phosphor*Number(p,float2(278,66),shellVehiclePoints[0].y,1.5f,2u,false);
        c+=phosphor*Word(p,float2(396,66),uint4(0x4d415246u,0x534d2045u,0x0u,0x0u),1.3f);
        c+=phosphor*Number(p,float2(488,66),shellVehiclePoints[0].w,1.5f,2u,false);
        c+=amber*(Word(p,float2(170,100),uint4(0x52525543u,0x544e45u,0x0u,0x0u),1.25f)+
                  Word(p,float2(318,100),uint4(0x58414du,0x0u,0x0u,0x0u),1.25f)+
                  Word(p,float2(455,100),uint4(0x544c4544u,0x532f41u,0x0u,0x0u),1.25f));
        [unroll]for(uint row=0;row<4u;++row){
            float y=124.f+38.f*row;
            c+=phosphor*(Word(p,float2(12,y),shellRows[row],1.45f)+
                         Word(p,float2(170,y),shellRows[row+4u],1.45f)+
                         Word(p,float2(318,y),shellInfo[row],1.45f)+
                         Word(p,float2(455,y),shellRight[row],1.45f));
        }
        c+=phosphor*.75f*Word(p,float2(12,285),uint4(0x20585541u,0x494e2047u,0x55414556u,0x58u),1.2f);
        return saturate(c);
    }
    const float green=metrics.y;
    const float margin=metrics.z;
    Texture2D<float2> plate=ResourceDescriptorHeap[plateDescriptor];
    SamplerState linearClamp=SamplerDescriptorHeap[2];
    float2 intensity=plate.SampleLevel(linearClamp,uv,0.f);
    const bool shell=shellMeta.x!=0u&&(features.w&6u)==0u;
    if(shell&&p.y<224.f&&((p.x>=181.f&&p.x<476.f&&!ShellDial())||(p.x>=478.f&&(shellContext.x!=0u||shellRight[0].x!=0u))))intensity=0.f;
    float3 color=float3(.007f,.025f,.016f)*(1.f-.10f*cos(p.y*Pi));
    color+=phosphor*(intensity.x+.05f*saturate(1.f-length(uv-.5f)))+amber*intensity.y;

    if(p.y<224.f){
        if(p.x>=478.f){
            if(shell)color+=ShellRight(p,phosphor);
            else color+=phosphor*(.97f*Number(p,float2(493,44),metrics.x>=0.f?metrics.x:-1000.f,2.23f,1u,false)+
                ContextReadings(p));
        }else if(p.x>=181.f){
            if(shell&&!ShellDial())color+=ShellPanel(p,phosphor,amber);
            else{
            const float2 d=p-DialPivot;
            const float r=length(d);
            if(r<99.f){
                if(green>=0.f)color+=phosphor*Needle(d,needleDirections.xy,89.f);
                if(margin>-999.f)color+=amber*Needle(d,needleDirections.zw,86.f);
                color=lerp(color,float3(.023f,.040f,.025f)+phosphor*.24f*Line(r-7.f,.83f),
                           1.f-smoothstep(7.f,8.f,r));
            }
            color+=phosphor*Number(p,float2(219,196),green,2.26f,0u,true);
            color+=amber*Number(p,float2(358,196),margin,2.26f,0u,true);
            }
        }else color+=phosphor*(shell?ShellRows(p):FeatureRows(p));
    }else if(p.y<281.f){
        if(shell)color+=ShellBand(p,phosphor,amber);
        else if(features.y)color+=RadioBand(p,phosphor,amber);
    }
    if((features.w&4u)!=0u){
        color=float3(.007f,.024f,.016f);
        [unroll] for(uint row=0;row<6;++row)
            color+=(row==3u?amber:phosphor)*Word(p,float2(24,28+45*row),buildingText[row],3.35f);
        if((features.w&8u)!=0u&&p.x>=379.f&&p.y<266.f)
            color+=.68f*JointMesh(p,false)*phosphor+.83f*JointMesh(p,true)*amber;
    }else if((features.w&2u)!=0u){
        color=float3(.007f,.024f,.016f);
        color+=phosphor*(Word(p,float2(31,26),buildingText[0],4.f)+
                         Word(p,float2(31,67),buildingText[1],4.f)+
                         Word(p,float2(31,109),buildingText[2],4.f));
        color+=amber*(Word(p,float2(31,163),buildingText[3],3.8f)+
                      Word(p,float2(31,204),buildingText[4],3.8f));
        color+=phosphor*.85f*Word(p,float2(31,258),buildingText[5],3.6f);
    }else if(buildingText[0].x!=0u&&p.y>=283.f){
        color=float3(.009f,.031f,.020f)+phosphor*.86f*
            (Word(p,float2(16,288),buildingText[0],2.2f)+
             Word(p,float2(150,288),buildingText[1],2.2f)+
             Word(p,float2(294,288),buildingText[2],2.2f));
    }
    color*=.94f+.06f*saturate(min(min(p.x,600.f-p.x),min(p.y,306.f-p.y))*.16f);
    return saturate(color);
}

float Grain(float3 p){
    p=frac(p*.1053f);
    p+=dot(p,p.yzx+19.19f);
    return frac((p.x+p.y)*p.z);
}

float PointerGlow(float3 at,float3 normal){
    if(!controls.w||at.z>-.45f||normal.z>-.16f)return 0.f;
    const float2 delta=at.xy-(pointer.xy+pointer.zw*at.z);
    return 1.f-smoothstep(.0016f,.0049f,dot(delta,delta));
}

float4 PhosphorOrbitPixel(OrbitFragment i) : SV_Target0 {
    [branch] if(i.surface==2u)return float4(Hologram(i.uv),1.f);
    [branch] if(i.surface==7u)return float4(i.colorRoughness.rgb,1.f);
    const float3 n=normalize(i.normal);
    const float3 view=normalize(localEye[i.view].xyz-i.local);
    const float3 key=normalize(float3(-.5f,.75f,-.6f));
    const float facing=saturate(dot(n,view));
    const float roughness=clamp(i.colorRoughness.w,i.opticalPolicy.z,1.f);
    const float gloss=clamp(2.f/max(roughness*roughness,.0025f)-2.f,2.f,512.f);
    const float glint=pow(saturate(dot(n,normalize(key+view))),gloss);
    const float spot=PointerGlow(i.local,n);
    const float3 highlight=float3(1.f,.82f,.33f);
    if(i.surface==3u){
        const float edge=pow(1.f-facing,3.f);
        const float scratch=smoothstep(.978f,.995f,Grain(floor(i.local*float3(52.f,3.f,4.f))));
        const float3 reflection=float3(.16f,.26f,.22f)+
            float3(.54f,.68f,.62f)*(.43f*glint+.14f*scratch);
        return float4(lerp(reflection,highlight,spot),
                      saturate(.05f+.30f*edge+.19f*glint+.13f*scratch+.83f*spot));
    }
    float3 base=i.colorRoughness.rgb;
    const float3 grainScale=i.surface>=4u?float3(720.f,720.f,720.f):float3(68.f,63.f,68.f);
    const float grain=Grain(floor(i.local*grainScale));
    if(i.surface==1u){
        static const float3 shellColors[5]={
            float3(.105f,.112f,.068f),float3(.042f,.15f,.18f),float3(.125f,.078f,.19f),
            float3(.21f,.06f,.143f),float3(.25f,.107f,.035f)};
        base=shellColors[min(controls.z,4u)];
        const float edge=smoothstep(.72f,1.f,max(abs(i.local.x)/4.05f,abs(i.local.y)/1.86f));
        const float worn=edge*smoothstep(.81f,.99f,grain);
        base=lerp(base,float3(.34f,.29f,.17f),worn*.64f);
    }
    if(i.surface==4u){
        // UVs follow the fingers and cuff. Filter the weave at arm's length.
        const float2 thread=i.uv*float2(40.f,56.f);
        const float2 footprint=fwidth(thread);
        const float weave=sin(thread.x*2.f*Pi)*sin((thread.y+.5f*thread.x)*2.f*Pi);
        const float contrast=1.f-saturate(max(footprint.x,footprint.y)*1.8f);
        base*=1.f+.19f*weave*contrast;
    }else if(i.surface==5u){
        const float worn=smoothstep(.956f,.997f,grain)*saturate(abs(n.x)+abs(n.y)-.82f);
        base=lerp(base,float3(.33f,.28f,.20f),worn*.68f);
    }
    // Only the equipped SCORIA model gets this per-draw material selector.
    // Leave glove fabric, glass, and the wrist instrument unchanged.
    const bool soilProjector=gpuTiming.y>.5f&&i.surface!=4u;
    const float3 soilColor=gpuTiming.y>4.5f?float3(1.f,.12f,.025f):
        gpuTiming.y>3.5f?float3(.93f,.57f,.09f):
        gpuTiming.y>2.5f?float3(.025f,.54f,1.f):
        gpuTiming.y>1.5f?float3(.83f,.92f,1.f):float3(.34f,.17f,.065f);
    if(gpuTiming.y<0.f&&i.surface==6u)base=float3(-gpuTiming.y-1.f,gpuTiming.zw);
    if(soilProjector)base=lerp(base,soilColor,.86f);
    const float light=.39f+.60f*saturate(dot(n,key));
    const float metal=min(i.emissionMetallic.w,i.opticalPolicy.w);
    const float specular=lerp(i.opticalPolicy.y,.32f,metal);
    float3 emission=i.part>SetPart&&i.part<AuxPart&&i.part!=SetPart+1u+controls.z?
        i.emissionMetallic.rgb*.13f:i.emissionMetallic.rgb;
    if(soilProjector)emission=soilColor*max(emission.r,max(emission.g,emission.b));
    float3 color=base*light*(.91f+.18f*grain)+
        float3(.70f,.60f,.39f)*glint*specular*(i.surface==4u?.32f:1.f)+emission;
    // Only covered view-model pixels in the tube evaluate one transmitted source.
    // The hologram is emissive and returns before this branch.
    [branch] if(organicOptics.z>0.f){
        const float3 world=mul(float4(i.local,1.f),organicModel).xyz;
        if(distanceTube(world)<0.f){
            const float3 beam=lumiereTransmise(world,false,FOG_BEAM_WIDTH);
            color+=base*beam;
        }
    }
    if((i.part&&i.part<=SetPart)||i.part==AuxPart){
        const float lit=i.part==controls.y?.74f:i.part==controls.x?.44f:
            (i.part==SetPart&&travelAndContext.y>0.f?.51f:0.f);
        color=lerp(color,highlight,lit);
    }
    color=lerp(color,highlight,spot);
    if(i.part==AuxPart&&n.z<-.5f){
        static const float3 accents[5]={float3(.28f,.95f,.38f),float3(.20f,.78f,1.f),
            float3(.58f,.36f,1.f),float3(1.f,.32f,.79f),float3(1.f,.55f,.16f)};
        const float2 glyph=float2((i.local.x-3.49f)/.035f+2.5f,(-i.local.y-.74f)/.027f+3.5f);
        const float ink=Ink(shellContext.x==8u&&shellMeta.x==3u&&(shellContext.z&256u)==0u?77u:65u+min(shellMeta.z,25u),glyph);
        color=lerp(color,accents[min(controls.z,4u)],ink);
    }
    return float4(saturate(color),1.f);
}


// SPECTATOR-01: a flat copy of the already composited left eye and the
// original emissive Creator Tool function, not a second world render.
struct SpectatorFragment { float4 position : SV_Position; float2 uv : TEXCOORD0; };
SpectatorFragment SpectatorVertex(uint id : SV_VertexID){
    SpectatorFragment o;
    o.uv=float2((id<<1u)&2u,id&2u);
    o.position=float4(o.uv*float2(2.f,-2.f)+float2(-1.f,1.f),0.f,1.f);
    return o;
}
float4 SpectatorEyePixel(SpectatorFragment i) : SV_Target0 {
    Texture2D<float4> eye=ResourceDescriptorHeap[vertexDescriptor];
    SamplerState linearClamp=SamplerDescriptorHeap[2];
    uint w,h;eye.GetDimensions(w,h);
    float2 lo=float2(indexDescriptor,plateDescriptor);
    float2 extent=float2(firstIndex,reserved);
    float2 pixel=clamp(lo+i.uv*extent,lo+.5f,lo+extent-.5f);
    return float4(eye.SampleLevel(linearClamp,pixel/float2(w,h),0.f).rgb,1.f);
}
float4 SpectatorToolPixel(SpectatorFragment i) : SV_Target0 {
    float3 color=Hologram(i.uv);
    if(controls.w){
        const float2 at=pointer.xy+pointer.zw*(-.552f);
        const float2 uv=float2((at.x-.12f)/5.68f+.5f,.5f-at.y/2.90f);
        if(all(uv>=0.f)&&all(uv<=1.f)){
            float2 d=abs((i.uv-uv)*ScreenSize);
            float crosshair=max(1.f-smoothstep(1.f,2.f,d.x),1.f-smoothstep(1.f,2.f,d.y));
            color=lerp(color,float3(1.f,.82f,.33f),crosshair*(1.f-smoothstep(5.f,8.f,max(d.x,d.y))));
        }
    }
    return float4(color,1.f);
}
