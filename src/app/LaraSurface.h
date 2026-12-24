#pragma once
#include "Assets.h"
#include <algorithm>
#include <cmath>
namespace OASIS::Social::Review {
enum Fabric { Skin, Knit, Hide, Nap, Strand, Iris, Nordic, Plaid, Denim, Splash, Twill, Plain };
// Linear detail maps. Coordinates use the undeformed reference sample of each part.
struct Surfaces {
    uint32_t maps[Plain][2]{};
    static float noise(unsigned x,unsigned y){
        unsigned z=x*374761393u+y*668265263u;
        z=(z^(z>>13))*1274126177u;
        return float((z^(z>>16))&65535)/65535.f-.5f;
    }
    static TextureData tile(int kind,bool normal){
        TextureData t{};t.width=t.height=(kind==Iris&&!normal)||kind==Skin?2048:512;t.normal=normal;t.format=DXGI_FORMAT_R8G8B8A8_UNORM;
        auto height=[&](unsigned x,unsigned y){
            if(kind==Skin){
                x&=2047;y&=2047;
                // 128x128 jittered follicles per tile, elliptical rims and a recessed centre.
                unsigned u=x/16,v=y/16;
                float a=(int(x%16)-7.5f-6.f*noise(u,v))*.58f;
                float b=(int(y%16)-7.5f-6.f*noise(v+11,u))*.42f;
                float d=a*a+b*b;
                return (.25f*d-.33f)*std::exp(-d)*(.87f+.55f*noise(u+4,v))+
                    .047f*noise(x,y)+.024f*noise(x/3,y/3);
            }
            x&=511;y&=511;
            float u=x*.78539816f,v=y*.78539816f;
            float r=noise(x,y),grain=noise(x/4,y/4);
            switch(kind){

            case Splash: case Nordic: case Knit:{
                float loop=u+.98f*std::cos(v)+.16f*std::sin(.25f*v);
                return .21f*std::sin(loop)+.068f*std::cos(2*v-loop)+.046f*std::sin(3*loop+v)+.068f*r+.025f*grain;
            }
            case Hide:return .17f*grain+.17f*r+.08f*std::sin(u*.25f+std::sin(v*.125f));
            case Twill:return .16f*std::cos(u+v)*std::sin(u-v)+.12f*std::cos(2*u-v)+.046f*r;
            case Denim:return .16f*std::cos(u+v*2.f)+.12f*r+.09f*grain;
            case Plaid: case Nap:return .24f*r+.04f*grain;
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
                    t.bytes.insert(t.bytes.end(),{mix(.005f+k*(.20f+.17f*warm),.78f),mix(.003f+k*(.245f+.042f*warm),.72f),mix(.003f+k*.065f,.67f),channel(1)});
                }else if(normal){
                    float a=height(x-1,y)-height(x+1,y),b=height(x,y-1)-height(x,y+1);
                    float d=.5f/std::sqrt(1+a*a+b*b);
                    t.bytes.insert(t.bytes.end(),{channel(.5f+a*d),channel(.5f+b*d),channel(.5f+d),channel(1)});
                }else{
                    float h=height(x,y),r=noise(x/3,y/3);
                    float v=.87f+h*.29f+r*.09f;
                    if(kind==Nordic||kind==Knit)v=.845f+h*.44f+r*.11f+.042f*noise(x/16,y/16);
                    if(kind==Denim)v=.74f+.28f*h+.19f*noise(x/16,y/16)+.12f*std::cos(.02454369f*y+std::sin(.012271846f*x));
                    if(kind==Strand)v=.73f+.26f*noise(x,0)+.14f*noise(x/4,y/128)+.08f*h;
                    if(kind==Splash){
                        float u=x/512.f,vv=y/512.f;
                        float stripe=std::fmod(3*vv+u+std::abs(std::sin(12.56637f*u))*.38f,1.f);
                        int dx=int(x%64)-32,dy=int(y%64)-32;
                        bool dot=dx*dx+dy*dy<64;
                        float red=dot?1.f:stripe<.42f?.96f:.047f;
                        float green=dot?.86f:stripe>.56f?.84f:.017f;
                        float blue=dot?.02f:stripe<.42f?.31f:.72f;
                        t.bytes.insert(t.bytes.end(),{channel(red*v),channel(green*v),channel(blue*v),channel(1)});
                        continue;
                    }
                    if(kind==Nordic||kind==Plaid){
                        float red=.43f,green=.014f,blue=.028f;
                        if(kind==Nordic){
                            // Eight-point snow crystals, alternating with tiny firs.
                            int a=int(x/4)%32-16,b=int(y/4)%32-16;
                            int dx=std::abs(a),dy=std::abs(b);
                            bool fir=((x/128+y/128)&1u)!=0;
                            bool stitch=fir?((b>=-10&&b<=10&&dx<=(10-b)/3+((b+10)%7)/2)||(dy<=12&&b<0&&dx<=1)):
                                (dx+dy<=11&&(dx==0||dy==0||dx==dy||dx+dy==9));
                            if(stitch||dy==14){red=.98f;green=.85f;blue=.66f;}
                            else if(dy>14){red=.016f;green=.12f;blue=.082f;}
                        }else{
                            red=.29f;green=.085f;blue=.043f;unsigned a=x%256,b=y%256;
                            float deep=(a<112?.42f:0.f)+(b<112?.42f:0.f);
                            red*=1.f-deep;green+=deep*.028f;blue+=deep*.018f;
                            if(a<12||b<12||a>242||b>242){red=.012f;green=.069f;blue=.047f;}
                            if((a>49&&a<54)||(b>49&&b<54)){red=.75f;green=.52f;blue=.28f;}
                        }
                        t.bytes.insert(t.bytes.end(),{channel(red*v),channel(green*v),channel(blue*v),channel(1)});
                        continue;
                    }
                    if(kind==Skin){
                        // Smooth, tileable pigmentation without directional bands.
                        auto pigment=[&](unsigned cell,unsigned seed){
                            unsigned mask=2048/cell-1;
                            auto value=[&](unsigned i,unsigned j){return noise((i&mask)+seed,j&mask);};
                            auto fade=[](float t){return t*t*(3.f-2.f*t);};
                            unsigned i=x/cell,j=y/cell;
                            float u=fade(float(x%cell)/cell),w=fade(float(y%cell)/cell);
                            return (1-w)*((1-u)*value(i,j)+u*value(i+1,j))+
                                w*((1-u)*value(i,j+1)+u*value(i+1,j+1));
                        };
                        v=.93f+h*.39f+.028f*pigment(128,157)+.014f*pigment(32,41);
                    }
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
        case 0x16181e:k=Twill;m.colorRoughness={.022f,.026f,.035f,.81f};m.unlit=63;break;
        case 0xfa2385:k=Splash;m.colorRoughness={1,1,1,.31f};m.opticalLayers.x=.27f;break;
        case 0x204337:case 0xd8c5a0:k=Knit;m.colorRoughness.w=.89f;break;
        case 0xda997a:m.colorRoughness.w=.61f;break;
        case 0xe5bab0:case 0x138081:case 0x9e2235:case 0x69405a:case 0xe1d6cb:
        case 0x183567:case 0xed3379:case 0x79233d:case 0x27523f:
        case 0xd29a88:m.colorRoughness.w=.16f;m.opticalLayers.x=.67f;break;
        case 0x193569:k=Knit;m.colorRoughness={.018f,.057f,.19f,.29f};m.opticalLayers.x=.32f;m.opticalLayers.z=.76f;break;
        case 0x9a5045:k=Plaid;m.colorRoughness={1,1,1,.8f};break;
        case 0x75233e:k=Knit;m.colorRoughness.w=.69f;break;
        case 0x502c1a:case 0x74432c:case 0xb07b46:k=Strand;m.colorRoughness.w=.37f;m.opticalLayers.z=.83f;break;
        case 0xbd6668:case 0xaf555c:case 0x723039:m.colorRoughness.w=.22f;m.opticalLayers.x=.46f;break;
        case 0x567397:case 0x85acc5:k=Denim;m.colorRoughness.w=.88f;break;
        case 0xefeee9:k=Knit;m.colorRoughness.w=.45f;m.opticalLayers.x=.14f;break;
        case 0xb86061:case 0x983237:case 0xad484f:case 0xb5585c:case 0xbc7070:
            m.colorRoughness.w=.215f;m.opticalLayers.x=.49f;break;
        case 0xd8bdb0:m.colorRoughness.w=.092f;m.opticalLayers.x=.92f;break;
        case 0xebe1cc:m.colorRoughness.w=.29f;m.opticalLayers.x=.24f;break;
        case 0xf3f0ea:k=Nordic;m.colorRoughness.w=.83f;break;
        case 0xf4f0ea:k=Nordic;m.colorRoughness.w=.83f;break;
        case 0x753657:case 0xeeeae1:k=Knit;m.colorRoughness.w=.8f;break;
        case 0xbd835f:k=Skin;m.colorRoughness={.57f,.29f,.20f,.51f};break;
        case 0xb87956:k=Skin;m.unlit=62;m.colorRoughness={.58f,.305f,.20f,.49f};m.opticalLayers.w=.065f;break;
        case 0xa64740:k=Skin;m.colorRoughness.w=.36f;break;
        case 0x139799:case 0x096c72:k=Knit;m.colorRoughness.w=.81f;break;
        case 0x372219:k=Hide;m.colorRoughness.w=.46f;break;
        case 0x302543:case 0x835131:case 0x633821:case 0x643e28:k=Nap;m.colorRoughness.w=.85f;break;
        case 0x44271c:case 0x65402e:case 0x301911:case 0x1d100e:case 0x532e1d:k=Strand;m.colorRoughness.w=.425f;m.opticalLayers.z=.85f;break;
        case 0x6a461b:k=Iris;[[fallthrough]];
        case 0xe0dad0:k=Iris;m.unlit=61;m.colorRoughness={1,1,1,.086f};[[fallthrough]];
        case 0x090603:m.colorRoughness.w=.093f;m.opticalLayers.x=.79f;break;
        }
        if(k==Denim||k==Knit||k==Nordic||k==Plaid||k==Nap)m.unlit=63;
        if(k!=Plain){
            for(int i=0;i<2;i++)if(!maps[k][i]){
                scene.textures.push_back(tile(k,i!=0));maps[k][i]=uint32_t(scene.textures.size());
            }
            m.albedo=maps[k][0]-1;m.normal=maps[k][1]-1;m.normalScale=rgb==0x193569?.19f:k==Skin?.66f:k==Strand?.59f:.93f;if(k==Iris)m.normal=Invalid;
        }
        if(rgb==0x193569)m.unlit=64;
        return k;
    }
    static XMFLOAT2 uv(int k,XMFLOAT3 p){
        if(k==Iris)return {.5f+(std::abs(p.x)-.031f)*29.f,.5f+(p.y-1.69385f)*29.f};
        if(k==Splash||k==Nordic||k==Plaid)return {4.f*(p.x+.35f*p.z),4.f*p.y};
        float f=k==Skin?8.f:k==Strand?15.f:k==Knit?9.f:6.f;
        return {f*(p.x+.63f*p.z),f*(p.y-.38f*p.z)};
    }
};
}
