#pragma once
#include "Assets.h"
#include <algorithm>
#include <cmath>
namespace OASIS::Social::Review {
enum Fabric { Skin, Knit, Hide, Nap, Strand, Iris, Plain };
// Linear detail maps. Coordinates use the undeformed reference sample of each part.
struct Surfaces {
    uint32_t maps[Plain][2]{};
    static float noise(unsigned x,unsigned y){
        unsigned z=x*374761393u+y*668265263u;
        z=(z^(z>>13))*1274126177u;
        return float((z^(z>>16))&65535)/65535.f-.5f;
    }
    static TextureData tile(int kind,bool normal){
        TextureData t{};t.width=t.height=512;t.normal=normal;t.format=DXGI_FORMAT_R8G8B8A8_UNORM;
        auto height=[&](unsigned x,unsigned y){
            x&=511;y&=511;
            float u=x*.78539816f,v=y*.78539816f;
            float r=noise(x,y),grain=noise(x/4,y/4);
            switch(kind){
            case Skin:return .11f*r+.034f*grain;
            case Knit:return .26f*std::sin(u+.75f*std::cos(v))+.105f*std::cos(2*v)+.045f*r;
            case Hide:return .17f*grain+.17f*r+.08f*std::sin(u*.25f+std::sin(v*.125f));
            case Nap:return .24f*r+.04f*grain;
            case Strand:return .22f*std::sin(2*u+.3f*std::cos(v*.125f))+.16f*noise(x,0);
            default:return .02f*r;
            }
        };
        auto channel=[](float x){return std::byte(unsigned(std::clamp(x,0.f,1.f)*255.f+.5f));};
        t.bytes.reserve(1400000);
        for(unsigned size=512;size;size/=2){
            auto prev=t.offsets.empty()?0:t.offsets.back();t.offsets.push_back(t.bytes.size());++t.mips;
            for(unsigned y=0;y<size;y++)for(unsigned x=0;x<size;x++){
                if(size<512){
                    auto p=prev+(2*y*size*2+2*x)*4;
                    for(unsigned k=0;k<4;k++,p++){
                        auto row=p+size*8;
                        unsigned sum=unsigned(t.bytes[p])+unsigned(t.bytes[p+4])+unsigned(t.bytes[row])+unsigned(t.bytes[row+4]);
                        t.bytes.push_back(std::byte((sum+2)/4));
                    }
                }else if(normal){
                    float a=height(x-1,y)-height(x+1,y),b=height(x,y-1)-height(x,y+1);
                    float d=.5f/std::sqrt(1+a*a+b*b);
                    t.bytes.insert(t.bytes.end(),{channel(.5f+a*d),channel(.5f+b*d),channel(.5f+d),channel(1)});
                }else{
                    float h=height(x,y),r=noise(x/3,y/3);
                    float v=.87f+h*.29f+r*.09f;
                    if(kind==Skin)v=.93f+.035f*std::sin(x*.0490874f+2*std::sin(y*.0245437f))+h*.4f-(r>.493f?.22f:0.f);
                    if(kind==Iris)v=.74f+.23f*std::sin(110.f*std::atan2(float(y)-256,float(x)-256))+.12f*r;
                    t.bytes.insert(t.bytes.end(),{channel(v),channel(v+(kind==Skin?r*.045f:0)),channel(v),channel(1)});
                }
            }
        }
        return t;
    }
    int apply(SceneData& scene,AssetMaterial& m,const uint8_t* c){
        unsigned rgb=(unsigned(c[0])<<16)|(unsigned(c[1])<<8)|c[2];
        int k=Plain;
        switch(rgb){
        case 0xb87956:k=Skin;m.colorRoughness={.58f,.305f,.20f,.49f};m.opticalLayers.w=.065f;break;
        case 0xa64740:k=Skin;m.colorRoughness.w=.36f;break;
        case 0x139799:case 0x096c72:k=Knit;m.colorRoughness.w=.81f;break;
        case 0x372219:k=Hide;m.colorRoughness.w=.46f;break;
        case 0x835131:case 0x633821:case 0x643e28:k=Nap;m.colorRoughness.w=.85f;break;
        case 0x301911:case 0x1d100e:case 0x532e1d:k=Strand;m.colorRoughness.w=.35f;m.opticalLayers.z=.72f;break;
        case 0x6a461b:k=Iris;[[fallthrough]];
        case 0xe0dad0:case 0x090603:m.colorRoughness.w=.13f;m.opticalLayers.x=.55f;break;
        }
        if(k!=Plain){
            for(int i=0;i<2;i++)if(!maps[k][i]){
                scene.textures.push_back(tile(k,i!=0));maps[k][i]=uint32_t(scene.textures.size());
            }
            m.albedo=maps[k][0]-1;m.normal=maps[k][1]-1;m.normalScale=k==Skin?.53f:.81f;
        }
        return k;
    }
    static XMFLOAT2 uv(int k,XMFLOAT3 p){
        if(k==Iris)return {.5f+(std::abs(p.x)-.031f)*67.f,.5f+(p.y-1.694f)*67.f};
        float f=k==Skin?5.f:k==Strand?15.f:k==Knit?9.f:6.f;
        return {f*(p.x+.63f*p.z),f*(p.y-.38f*p.z)};
    }
};
}
