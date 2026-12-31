#pragma once
#include "LaraSurface.h"
#include <array>
#include <numbers>

namespace OASIS::Social::Review {
// Material atlas of Brume realHD and the separate rib-knit atlas. Each of the four fields has
// one knit repeat and a half repeat of padding on each side, as in brume.py.
// The palette and relief describe the yarn finish, never contact or motion.
struct BrumeWeave {
    static constexpr unsigned repeat=512, field=2*repeat, width=2*field;
    static constexpr float repeatsPerMetre=9.f/4;
    static constexpr float tau=2*std::numbers::pi_v<float>;
    enum Map { Dye, Relief, Finish, Count };
    struct Yarn {float r,g,b,coverage,height,rough;};
    std::array<uint32_t,Count> slots{};
    bool ribbed=false;
    Yarn (*collection)(unsigned,unsigned,unsigned)=nullptr;
    static float phase(float x){return x-std::floor(x)-.5f;}
    static float ridge(float x){return std::max(0.f,1.f-x*x);}
    static Yarn swatch(unsigned kind,unsigned x,unsigned y){
        // Same gauge and noise as the reference knit. Coordinates are in
        // repeats, centred so the tape's edges sit at v=0 and v=1.
        const float u=float(x)/repeat,v=float(y)/repeat;
        const float a=u*tau*(repeat/8),b=v*tau*(repeat/8);
        const float grain=Surfaces::noise(x,y),fine=Surfaces::noise(x/4,y/4);
        const float loop=a+.98f*std::cos(b)+.16f*std::sin(.25f*b);
        float h=.21f*std::sin(loop)+.068f*std::cos(2*b-loop)+.046f*std::sin(3*loop+b)+.068f*grain+.025f*fine;
        float base=.845f+h*.44f+grain*.11f+.042f*Surfaces::noise(x/16,y/16);
        if(kind==0)return {base,base,base,1,h,.8f}; // plain jersey and lining
        if(kind==1){
            // Counterlaid strands over a fine diamond ground. Map the
            // actual openings to alpha coverage on the side inserts only.
            const float right=phase(32*u+16*v),left=phase(32*u-16*v);
            float net=std::max(ridge(4*right),ridge(4*left));
            float open=std::min(std::abs(left),std::abs(right));
            float shade=base*(.67f+.33f*net);
            return {shade,shade*.88f,shade*.91f,open<=.25f?1.f:0.f,(net+h)/2,.8f};
        }
        if(kind==2){
            // Paired leaves alternate along a winding stem in the
            // reinforced cup panel. A change of weave creates the highlight.
            const float t=8*v,off=.15f*std::sin(tau*t);
            float s=phase(8*u+.5f),stalk=ridge((s-off)*32);
            float side=phase(t)<0?1.f:-1.f;
            float lobe=side*(s-off)-.16f;
            float q=phase(2*t)-lobe;
            float leaf=std::max(0.f,ridge(5*lobe)-q*q*16);
            float vein=ridge(32*q)*leaf;
            float raised=std::max(stalk,leaf)-vein*.5f;
            float satin=.5f+.5f*std::cos(2*a-b);
            float pearl=base+raised*(1-base);
            return {pearl,pearl*(.92f+.08f*raised),pearl*(.93f+.07f*raised),1,
                    h*.5f+raised*(.35f+satin*.15f),.8f-raised*.46f};
        }
        // Plush elastic with two longitudinal topstitches and a centred
        // zigzag. Each half-period is a 2 mm stitch along a 1/9 m repeat.
        float tick=std::abs(phase(28*u))*2,across=phase(v+.5f);
        float zig=ridge((across-(tick-.5f)/3)*32);
        float edge=ridge((std::abs(across)-.375f)*32)*ridge(2*phase(56*u));
        float thread=std::max(zig,edge);
        float cord=std::sin(8*tau*v);
        float shade=.76f+.06f*cord+.04f*grain+.19f*thread;
        return {shade,shade*(.85f+.15f*thread),shade*(.87f+.13f*thread),1,
                .17f*cord+.4f*thread+.08f*grain,.49f+.31f*thread};
    }
    Yarn sample(unsigned kind,unsigned x,unsigned y)const{
        if(collection)return collection(kind,x,y);
        if(!ribbed||kind==3)return swatch(kind,x,y);
        // Aube and Brume use the original leaf atlas. The alternate atlas
        // has a plain centre on Iris and matching two-by-two rib side gores.
        auto yarn=swatch(0,x,y);
        if(kind==2)return yarn;
        const float u=float(x)/repeat,v=float(y)/repeat;
        const float courses=tau*(repeat/8)*v;
        const float wale=tau*(repeat/16)*u;
        const float rib=std::cos(wale);
        const float crown=rib*std::cos(2*wale+std::sin(courses));
        float dye=yarn.r*(.92f+.08f*rib)+.025f*crown;
        return {dye,dye,dye,1,yarn.height+.35f*rib+.068f*crown,yarn.rough-.08f*rib};
    }
    static void mips(TextureData& t){
        for(size_t size=width/2;size;size/=2){
            size_t prev=t.offsets.back();
            t.offsets.push_back(t.bytes.size());++t.mips;
            for(size_t y=0;y<size;y++)for(size_t x=0;x<size;x++){
                size_t p=prev+(y*4*size+2*x)*4;
                for(unsigned c=0;c<4;c++,p++){
                    size_t row=p+size*8;
                    unsigned sum=unsigned(t.bytes[p])+unsigned(t.bytes[p+4])+unsigned(t.bytes[row])+unsigned(t.bytes[row+4]);
                    t.bytes.push_back(std::byte((sum+2)/4));
                }
            }
        }
    }
    void build(SceneData& s){
        std::array<TextureData,Count> maps{};
        for(auto& t:maps){
            t.width=t.height=width;t.mips=1;t.format=DXGI_FORMAT_R8G8B8A8_UNORM;
            t.offsets.push_back(0);t.bytes.reserve(size_t(width)*width*6);t.bytes.resize(size_t(width)*width*4);
        }
        maps[Relief].normal=true;
        auto byte=[](float v){return std::byte(unsigned(std::clamp(v,0.f,1.f)*255.f+.5f));};
        std::vector<Yarn> patch(repeat*repeat);
        for(unsigned kind=0;kind<4;kind++){
            auto at=[&](unsigned x,unsigned y)->Yarn&{return patch[(y%repeat)*repeat+(x%repeat)];};
            for(unsigned y=0;y<repeat;y++)for(unsigned x=0;x<repeat;x++)at(x,y)=sample(kind,x,y);
            for(unsigned y=0;y<repeat;y++)for(unsigned x=0;x<repeat;x++){
                const auto& yarn=at(x,y);
                float a=at(x-1,y).height-at(x+1,y).height,b=at(x,y-1).height-at(x,y+1).height;
                float d=.5f/std::sqrt(1+a*a+b*b);
                std::array<std::byte,4> pixel[Count]={
                    {byte(yarn.r),byte(yarn.g),byte(yarn.b),byte(yarn.coverage)},
                    {byte(.5f+a*d),byte(.5f+b*d),byte(.5f+d),byte(1)},
                    {byte(1),byte(yarn.rough),byte(0),byte(1)}};
                unsigned u=(kind%2)*field+(x+repeat/2)%repeat,v=(kind/2)*field+(y+repeat/2)%repeat;
                for(unsigned j:{v,v+repeat})for(unsigned i:{u,u+repeat}){
                    size_t dst=(size_t(j)*width+i)*4;
                    for(unsigned k=0;k<Count;k++)std::copy_n(pixel[k].data(),4,maps[k].bytes.data()+dst);
                }
            }
        }
        for(unsigned k=0;k<Count;k++){
            mips(maps[k]);s.textures.push_back(std::move(maps[k]));
            slots[k]=uint32_t(s.textures.size());
        }
    }
    void bind(SceneData& s,AssetMaterial& m){
        if(!slots[Dye])build(s);
        m.albedo=slots[Dye]-1;m.normal=slots[Relief]-1;m.metalRough=slots[Finish]-1;
        m.unlit=63;m.colorRoughness.w=1.f;m.normalScale=.93f;
        m.alphaMode=1; // masked knit openings, solid lining and all support zones
    }
};
}
