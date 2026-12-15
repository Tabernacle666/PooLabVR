#pragma once
#include "Assets.h"
#include "BookSpineFinish.h"
#include <array>
#include <cmath>
#include <cstdint>

namespace OASIS::Paper {
inline float SpineLinear(float x){return x<=.04045f?x/12.92f:std::pow((x+.055f)/1.055f,2.4f);}
inline float SpineSrgb(float x){
    x=std::clamp(x,0.f,1.f);
    return x<=.0031308f?12.92f*x:1.055f*std::pow(x,1.f/2.4f)-.055f;
}
inline uint8_t SpineByte(float x){return uint8_t(std::clamp(x,0.f,1.f)*255.f+.5f);}
inline void RequireSpineRgba(const TextureData& t){
    if((t.format!=DXGI_FORMAT_R8G8B8A8_UNORM&&t.format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)||
       !t.width||!t.height||t.offsets.empty()||t.offsets[0]>t.bytes.size()||
       uint64_t(t.width)*t.height*4u>t.bytes.size()-t.offsets[0])
        throw AssetImportError("Book spine RGBA source");
}
inline float SpineSample(const TextureData& t,float u,float v,unsigned k){
    const float x=std::clamp(u,0.f,1.f)*float(t.width-1),y=std::clamp(v,0.f,1.f)*float(t.height-1);
    const auto i=uint32_t(x),j=uint32_t(y),i1=std::min(i+1,t.width-1),j1=std::min(j+1,t.height-1);
    const auto at=[&](uint32_t a,uint32_t b){
        return std::to_integer<uint8_t>(t.bytes[t.offsets[0]+(size_t(b)*t.width+a)*4+k])/255.f;
    };
    return std::lerp(std::lerp(at(i,j),at(i1,j),x-i),std::lerp(at(i,j1),at(i1,j1),x-i),y-j);
}
// Retain the authored leather albedo and pore normal as input, integrate
// the stamp into a continuous PBR surface, with no coplanar letter meshes.
inline AssetMaterial FinishSpine(SceneData& scene,AssetMaterial material,
                                 const TextureData& mask,uint32_t seed,bool gilt=true,bool textileInk=false){
    const auto& source=scene.textures.at(material.albedo);
    const auto& relief=scene.textures.at(material.normal);
    RequireSpineRgba(source);RequireSpineRgba(relief);RequireSpineRgba(mask);
    const auto w=mask.width,h=mask.height;
    std::vector<uint8_t> color(size_t(w)*h*4),normal(color.size()),orm(color.size());
    const std::array<float,3> tint{material.colorRoughness.x,material.colorRoughness.y,material.colorRoughness.z};
    constexpr std::array<float,3> gold{.69f,.43f,.15f};
    constexpr std::array<float,3> textilePigment{.62f,.48f,.25f};
    const auto mapped=[&](const TextureData& t,unsigned channel,float u,float v,unsigned k){
        const auto& s=material.mapping[channel].offsetScale;
        u=u*s.z+s.x;v=v*s.w+s.y;
        if(textileInk){u-=std::floor(u);v-=std::floor(v);}
        return SpineSample(t,u,v,k);
    };
    const float du=1.f/float(w),dv=1.f/float(h);
    for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x){
        const float u=(x+.5f)*du,v=(y+.5f)*dv;
        const float ink=SpineSample(mask,u,v,0);
        const float nx=2.f*mapped(relief,1,u,v,0)-1.f,ny=2.f*mapped(relief,1,u,v,1)-1.f;
        const float pore=std::clamp(.5f+1.5f*std::hypot(nx,ny),0.f,1.f);
        const auto finish=SpineFinish(u,v,ink,pore,seed,gilt);
        const auto i=(size_t(y)*w+x)*4;
        for(unsigned c=0;c<3;++c){
            const float leather=SpineLinear(mapped(source,0,u,v,c))*tint[c]*
                (1.f+.12f*finish.rubbed)*(1.f-.16f*finish.impression);
            const float pigment=textileInk?finish.impression*(.80f-.25f*pore):finish.gold;
            const float stamp=textileInk?textilePigment[c]:gold[c];
            color[i+c]=SpineByte(SpineSrgb(std::lerp(leather,stamp*(.90f+.10f*pore),pigment)));
        }
        // Negative height in the letter counters, with the original pore
        // relief partly compressed by the hot stamping tool.
        const float dx=SpineSample(mask,u+du,v,0)-SpineSample(mask,u-du,v,0);
        const float dy=SpineSample(mask,u,v+dv,0)-SpineSample(mask,u,v-dv,0);
        const float compression=1.f-.72f*finish.impression;
        const auto n=Unit({nx*material.normalScale*compression+.32f*dx,
                           ny*material.normalScale*compression-.32f*dy,
                           std::max(.15f,2.f*mapped(relief,1,u,v,2)-1.f)});
        normal[i]=SpineByte(.5f+.5f*n.x);normal[i+1]=SpineByte(.5f+.5f*n.y);normal[i+2]=SpineByte(.5f+.5f*n.z);
        orm[i]=255;orm[i+1]=SpineByte(finish.roughness);orm[i+2]=SpineByte(finish.metallic);
        color[i+3]=normal[i+3]=orm[i+3]=255;
    }
    material.albedo=uint32_t(scene.textures.size());
    scene.textures.push_back(BuildRgbaTexture(w,h,std::move(color),TextureUse::Color));
    material.normal=uint32_t(scene.textures.size());
    scene.textures.push_back(BuildRgbaTexture(w,h,std::move(normal),TextureUse::Normal));
    material.metalRough=uint32_t(scene.textures.size());
    scene.textures.push_back(BuildRgbaTexture(w,h,std::move(orm),TextureUse::Linear));
    material.colorRoughness={1,1,1,1};material.emissionMetallic={0,0,0,1};
    material.normalScale=1.f;material.roughnessOverride=Invalid;
    for(unsigned k=0;k<3;++k){material.mapping[k]={};material.samplers[k]=Invalid;}
    return material;
}
}
