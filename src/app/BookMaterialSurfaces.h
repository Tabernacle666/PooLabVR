#pragma once
#include "Assets.h"
#include "BookMaterials.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace OASIS::Paper {
// Shared periodic detail tiles, independent of the text or book dimensions.
// Linear height derivatives create tangent-space normals; the mip chain
// renormalizes the average normal, just like ordinary imported textures.
inline float GrainHeight(Grain grain,float u,float v){
    constexpr float tau=2.f*std::numbers::pi_v<float>;
    const auto wave=[&](float x){return std::sin(tau*x);};
    switch(grain){
    case Grain::Papyrus:
        return .42f*wave(13*u+.18f*wave(3*v))+.34f*wave(17*v+.15f*wave(4*u))+
            .11f*wave(29*u+2*v);
    case Grain::Weave:
        return .36f*wave(24*u)*(.65f+.35f*wave(12*v))+
            .36f*wave(24*v)*(.65f-.35f*wave(12*u));
    case Grain::Board:
        return .23f*wave(19*u+11*v)+.15f*wave(31*u-7*v)+.16f*wave(7*u+23*v);
    case Grain::Newsprint:
        return .24f*wave(27*u+3*v)+.18f*wave(19*v+7*u)+.09f*wave(41*u-9*v);
    case Grain::Fine:
        return .14f*wave(33*u+13*v)+.10f*wave(29*v-17*u);
    case Grain::Coated:
        return .045f*wave(23*u+17*v)+.035f*wave(13*u-31*v);
    default:return 0.f;
    }
}
inline uint8_t EncodeUnit(float v){return uint8_t(std::clamp(v,0.f,1.f)*255.f+.5f);}
inline TextureData GrainTile(Grain grain,bool normal){
    constexpr unsigned side=128;
    TextureData result;result.width=result.height=side;result.normal=normal;
    result.format=normal?DXGI_FORMAT_R8G8B8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    std::vector<uint8_t> pixels(size_t(side)*side*4);
    constexpr float e=1.f/side;
    for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
        const float u=float(x)/side,v=float(y)/side;
        auto* p=pixels.data()+(size_t(y)*side+x)*4;
        if(normal){
            const auto n=Unit({-.45f*(GrainHeight(grain,u+e,v)-GrainHeight(grain,u-e,v)),
                               -.45f*(GrainHeight(grain,u,v+e)-GrainHeight(grain,u,v-e)),1.f});
            p[0]=EncodeUnit(.5f+.5f*n.x);p[1]=EncodeUnit(.5f+.5f*n.y);p[2]=EncodeUnit(.5f+.5f*n.z);
        }else p[0]=p[1]=p[2]=EncodeUnit(.92f+.075f*GrainHeight(grain,u,v));
        p[3]=255;
    }
    for(unsigned w=side;;w/=2){
        result.offsets.push_back(result.bytes.size());++result.mips;
        const auto* data=reinterpret_cast<const std::byte*>(pixels.data());
        result.bytes.insert(result.bytes.end(),data,data+pixels.size());
        if(w==1)break;
        const unsigned next=w/2;std::vector<uint8_t> filtered(size_t(next)*next*4);
        for(unsigned y=0;y<next;++y)for(unsigned x=0;x<next;++x){
            float c[3]{};
            for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx){
                const auto* p=pixels.data()+(size_t(2*y+dy)*w+2*x+dx)*4;
                for(unsigned k=0;k<3;++k){
                    const float t=p[k]/255.f;
                    c[k]+=.25f*(normal?2.f*t-1.f:std::pow(t,2.2f));
                }
            }
            auto* out=filtered.data()+(size_t(y)*next+x)*4;
            if(normal){
                const auto n=Unit({c[0],c[1],c[2]});
                out[0]=EncodeUnit(.5f+.5f*n.x);out[1]=EncodeUnit(.5f+.5f*n.y);out[2]=EncodeUnit(.5f+.5f*n.z);
            }else for(unsigned k=0;k<3;++k)out[k]=EncodeUnit(std::pow(c[k],1.f/2.2f));
            out[3]=255;
        }
        pixels=std::move(filtered);
    }
    return result;
}
inline uint32_t AppendGrain(SceneData& scene,Grain grain,bool normal){
    const uint32_t index=uint32_t(scene.textures.size());
    scene.textures.push_back(GrainTile(grain,normal));return index;
}
inline void Tint(AssetMaterial& material,const std::array<float,3>& rgb){
    material.colorRoughness.x*=rgb[0];material.colorRoughness.y*=rgb[1];material.colorRoughness.z*=rgb[2];
}
inline void PrintedSurface(AssetMaterial& material,const Stock& stock,uint32_t grain){
    Tint(material,stock.tint);material.colorRoughness.w=stock.roughness;
    if(stock.transmission>0.f){
        material.doubleSided=1;material.opticalLayers.w=stock.transmission;
    }
    if(grain!=Invalid){
        material.normal=grain;material.normalScale=stock.relief;
        material.mapping[1].offsetScale={0,0,5,7};material.samplers[1]=Invalid;
    }
}
inline void CoverSurface(AssetMaterial& material,const Binding& binding,bool edge,
                         uint32_t albedo,uint32_t normal){
    if(binding.authoredLeather){
        Tint(material,binding.tint);
        material.colorRoughness.w=std::min(1.f,binding.roughness+(edge?.03f:0.f));
        material.normalScale*=binding.relief;
    }else{
        material.colorRoughness={binding.tint[0],binding.tint[1],binding.tint[2],binding.roughness};
        if(edge){material.colorRoughness.x*=.8f;material.colorRoughness.y*=.8f;material.colorRoughness.z*=.8f;}
        material.albedo=albedo;material.normal=normal;material.normalScale=binding.relief;
        material.mapping[0].offsetScale=material.mapping[1].offsetScale={0,0,8,11};
        material.samplers[0]=material.samplers[1]=Invalid;
        material.emissionMetallic={};material.metalRough=Invalid;material.roughnessOverride=Invalid;
    }
}
}
