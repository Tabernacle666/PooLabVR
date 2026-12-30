#pragma once
#include "Assets.h"
#include <algorithm>
#include <cmath>
namespace OASIS::Social::Review {
enum Fabric { Skin, Knit, Strand, Iris, Denim, Satin, Nordic, Plain };
// Linear detail maps. Coordinates use the undeformed reference sample of each part.
struct Surfaces {
    uint32_t maps[Plain][2]{};
    static float noise(unsigned x,unsigned y){
        unsigned z=x*374761393u+y*668265263u;
        z=(z^(z>>13))*1274126177u;
        return float((z^(z>>16))&65535)/65535.f-.5f;
    }
    static TextureData tile(int kind,bool normal){
        TextureData t{};t.width=t.height=kind==Iris&&!normal?2048:512;t.normal=normal;t.format=DXGI_FORMAT_R8G8B8A8_UNORM;
        auto height=[&](unsigned x,unsigned y){
            x&=511;y&=511;
            float u=x*.78539816f,v=y*.78539816f;
            float r=noise(x,y),grain=noise(x/4,y/4);
            switch(kind){
            case Skin:return .11f*r+.034f*grain;
            case Denim:return (std::cos(u+3*v)+r)/4; // 3:1 twill
            case Satin:return (std::sin(4*u+v)+r)/8; // 4:1 float
            case Nordic:return .08f*std::sin(u+std::cos(v))+.12f*r+.06f*grain;
            case Knit:{
                float loop=u+.98f*std::cos(v)+.16f*std::sin(.25f*v);
                return .21f*std::sin(loop)+.068f*std::cos(2*v-loop)+.046f*std::sin(3*loop+v)+.068f*r+.025f*grain;
            }
            case Strand:return .22f*std::sin(2*u+.3f*std::cos(v*.125f))+.16f*noise(x,0);
            default:return .02f*r;
            }
        };
        auto channel=[](float x){return std::byte(unsigned(std::clamp(x,0.f,1.f)*255.f+.5f));};
        t.bytes.reserve(size_t(t.width)*t.height*6);
        for(unsigned size=t.width;size;size/=2){
            auto prev=t.offsets.empty()?0:t.offsets.back();t.offsets.push_back(t.bytes.size());++t.mips;
            for(unsigned y=0;y<size;y++)for(unsigned x=0;x<size;x++){
                if(size<t.width){
                    auto p=prev+(2*y*size*2+2*x)*4;
                    for(unsigned k=0;k<4;k++,p++){
                        auto row=p+size*8;
                        unsigned sum=unsigned(t.bytes[p])+unsigned(t.bytes[p+4])+unsigned(t.bytes[row])+unsigned(t.bytes[row+4]);
                        t.bytes.push_back(std::byte((sum+2)/4));
                    }
                }else if(kind==Iris&&!normal){
                    const float u=(float(x)-1023.5f)/1024.f,v=(float(y)-1023.5f)/1024.f;
                    const float r=std::sqrt(u*u+v*v),a=std::atan2(v,u);
                    const float fibers=std::sin(341*a+4*std::sin(63*a)+r*10)+.55f*std::sin(716*a-r*20)+.38f*std::sin(173*a+18*r);
                    auto ramp=[](float f){return std::clamp(.5f+f*170,0.f,1.f);};
                    float k=ramp(r-.132f)*(.80f+.19f*fibers+.12f*noise(x,y))*(1-.75f*std::clamp((r-.29f)*15,0.f,1.f));
                    float white=ramp(r-.361f);
                    float warm=std::clamp((.32f-r)*5.f,0.f,1.f);
                    auto mix=[&](float a0,float a1){return channel(a0*(1-white)+a1*white);};
                    t.bytes.insert(t.bytes.end(),{mix(.005f+k*(.19f+.11f*warm),.78f),mix(.003f+k*.082f,.72f),mix(.003f+k*.027f,.67f),channel(1)});
                }else if(kind==Nordic&&!normal){
                    // One knitted repeat. The snowflake and diamond borders
                    // share the brushed yarn noise and the normal map's grain.
                    int i=std::abs(int(x/8)-32),j=std::abs(int(y/8)-32);
                    int a=std::max(i,j),b=std::min(i,j);
                    bool flake=(a<=15&&(b==0||a==b||a+b==12||
                               (a>=9&&a-b==8)||(a==10&&b>=6)));
                    bool dot=std::abs(i-21)+std::abs(j-9)<=1;
                    int diamond=std::abs(int((x/8+8)%16)-8)+std::abs(j-25);
                    bool ivory=flake||dot||diamond==4||diamond==0||j==19||j==31;
                    XMFLOAT3 dye=ivory?XMFLOAT3{1.f,.88f,.67f}:
                                  j>19?XMFLOAT3{.012f,.112f,.075f}:XMFLOAT3{.51f,.018f,.039f};
                    float wool=.87f+height(x,y)*.5f+noise(x/8,y/8)*.12f;
                    t.bytes.insert(t.bytes.end(),{channel(wool*dye.x),channel(wool*dye.y),
                                                 channel(wool*dye.z),channel(1)});
                }else if(normal){
                    float a=height(x-1,y)-height(x+1,y),b=height(x,y-1)-height(x,y+1);
                    float d=.5f/std::sqrt(1+a*a+b*b);
                    t.bytes.insert(t.bytes.end(),{channel(.5f+a*d),channel(.5f+b*d),channel(.5f+d),channel(1)});
                }else{
                    float h=height(x,y),r=noise(x/3,y/3);
                    float v=.87f+h*.29f+r*.09f;
                    if(kind==Knit)v=.845f+h*.44f+r*.11f+.042f*noise(x/16,y/16);
                    if(kind==Strand)v=.73f+.26f*noise(x,0)+.14f*noise(x/4,y/128)+.08f*h;
                    if(kind==Skin)v=.93f+.035f*std::sin(x*.0490874f+2*std::sin(y*.0245437f))+h*.4f-(r>.493f?.22f:0.f);
                    if(kind==Iris)v=.74f+.23f*std::sin(110.f*std::atan2(float(y)-256,float(x)-256))+.12f*r;
                    t.bytes.insert(t.bytes.end(),{channel(v),channel(v+(kind==Skin?r*.045f:0)),channel(v),channel(1)});
                }
            }
        }
        return t;
    }
    int textile(SceneData& scene,AssetMaterial& m,const std::string& name,bool nordic){
        int kind=nordic?Nordic:name=="denim"?Denim:name=="satin"?Satin:Knit;
        m.colorRoughness.w=kind==Satin?.34f:kind==Nordic?.94f:.8f;
        m.unlit=63;
        bind(scene,m,kind);
        return kind;
    }
    int apply(SceneData& scene,AssetMaterial& m,const uint8_t* c){
        unsigned rgb=(unsigned(c[0])<<16)|(unsigned(c[1])<<8)|c[2];
        int k=Plain;
        switch(rgb){
        case 0xb86061:case 0x983237:case 0xad484f:case 0xb5585c:case 0xbc7070:
            m.colorRoughness.w=.215f;m.opticalLayers.x=.49f;break;
        case 0xd8bdb0:m.colorRoughness.w=.092f;m.opticalLayers.x=.92f;break;
        case 0xebe1cc:m.colorRoughness.w=.29f;m.opticalLayers.x=.24f;break;
        case 0xeeeae1:k=Knit;m.colorRoughness.w=.8f;break;
        case 0xbd835f:k=Skin;m.colorRoughness={.57f,.29f,.20f,.51f};break;
        case 0xb87956:k=Skin;m.unlit=62;m.colorRoughness={.58f,.305f,.20f,.49f};m.opticalLayers.w=.065f;break;
        case 0xa64740:k=Skin;m.colorRoughness.w=.36f;break;
        case 0x44271c:case 0x65402e:case 0x301911:case 0x1d100e:case 0x532e1d:k=Strand;m.colorRoughness.w=.425f;m.opticalLayers.z=.85f;break;
        case 0x6a461b:k=Iris;[[fallthrough]];
        case 0xe0dad0:k=Iris;m.unlit=61;m.colorRoughness={1,1,1,.14f};[[fallthrough]];
        case 0x090603:m.colorRoughness.w=.093f;m.opticalLayers.x=.79f;break;
        }
        if(k==Knit)m.unlit=63;
        if(k!=Plain)bind(scene,m,k);
        return k;
    }
    void bind(SceneData& scene,AssetMaterial& m,int k){
            for(int i=0;i<2;i++)if(!maps[k][i]){
                scene.textures.push_back(tile(k,i!=0));maps[k][i]=uint32_t(scene.textures.size());
            }
            m.albedo=maps[k][0]-1;m.normal=maps[k][1]-1;m.normalScale=k==Skin?.53f:k==Strand?.59f:.93f;if(k==Iris)m.normal=Invalid;
    }
    static XMFLOAT2 uv(int k,XMFLOAT3 p){
        if(k==Nordic)return {8.f*std::atan2(p.x,-p.z)/6.28318531f+.5f,p.y*10.f+.5f};
        if(k==Iris)return {.5f+(std::abs(p.x)-.031f)*29.f,.5f+(p.y-1.69385f)*29.f};
        float f=k==Skin?5.f:k==Strand?15.f:(k==Knit||k==Denim||k==Satin)?9.f:6.f;
        return {f*(p.x+.63f*p.z),f*(p.y-.38f*p.z)};
    }
};
}
