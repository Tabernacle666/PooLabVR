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

static const uint SelectPart=1u,AdjustPart=2u,ColorPart=3u,SetPart=4u;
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
float3 Hologram(float2 uv){
    const float2 p=saturate(uv)*ScreenSize;
    const float3 phosphor=float3(.43f,1.f,.45f);
    const float3 amber=float3(1.f,.43f,.08f);
    const float green=metrics.y;
    const float margin=metrics.z;
    Texture2D<float2> plate=ResourceDescriptorHeap[plateDescriptor];
    SamplerState linearClamp=SamplerDescriptorHeap[2];
    const float2 intensity=plate.SampleLevel(linearClamp,uv,0.f);
    float3 color=float3(.007f,.025f,.016f)*(1.f-.10f*cos(p.y*Pi));
    color+=phosphor*(intensity.x+.05f*saturate(1.f-length(uv-.5f)))+amber*intensity.y;

    if(p.y<224.f){
        if(p.x>=478.f){
            color+=phosphor*(.97f*Number(p,float2(493,44),metrics.x>=0.f?metrics.x:-1000.f,2.23f,1u,false)+
                ContextReadings(p));
        }else if(p.x>=181.f){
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
        }else color+=phosphor*FeatureRows(p);
    }else if(features.y&&p.y<281.f)color+=RadioBand(p,phosphor,amber);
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
    const float light=.39f+.60f*saturate(dot(n,key));
    const float metal=min(i.emissionMetallic.w,i.opticalPolicy.w);
    const float specular=lerp(i.opticalPolicy.y,.32f,metal);
    const float3 emission=i.part>SetPart&&i.part!=SetPart+1u+controls.z?
        i.emissionMetallic.rgb*.13f:i.emissionMetallic.rgb;
    float3 color=base*light*(.91f+.18f*grain)+
        float3(.70f,.60f,.39f)*glint*specular*(i.surface==4u?.32f:1.f)+emission;
    if(i.part&&i.part<=SetPart){
        const float lit=i.part==controls.y?.74f:i.part==controls.x?.44f:
            (i.part==SetPart&&travelAndContext.y>0.f?.51f:0.f);
        color=lerp(color,highlight,lit);
    }
    color=lerp(color,highlight,spot);
    return float4(saturate(color),1.f);
}
