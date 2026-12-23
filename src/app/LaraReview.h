#pragma once
#include "Assets.h"
#include <cstring>
#include <Xinput.h>
#include <fstream>
#include <cmath>

namespace OASIS::Social::Review {
struct Part { uint32_t mesh,material,group; };
// Published once by BuildStreet before the render thread starts.
inline std::vector<Part> parts;
inline void Load(SceneData& s,const std::filesystem::path& path){
    parts.clear();
    std::ifstream file(path,std::ios::binary);
    auto read=[&](void* p,size_t bytes){
        if(!file.read(static_cast<char*>(p),std::streamsize(bytes)))throw AssetImportError("Missing or truncated Lara09.bin");
    };
    auto word=[&](){uint32_t x;read(&x,4);return x;};
    auto check=[](bool ok){if(!ok)throw AssetImportError("Invalid Lara09.bin");};
    check(word()==0x4139304cu);
    auto& m=s.meshes;
    for(;;){
        uint8_t group;read(&group,1);
        if(group==255)break;
        check(group<4 && parts.size()<256);
        uint8_t color[4];read(color,4);
        const auto nv=word(),ni=word();
        check(nv && nv<=65535 && ni && ni<=600000 && ni%3==0);
        std::vector<uint16_t> idx(ni);read(idx.data(),ni*2);
        for(auto i:idx)check(i<nv);
        parts.push_back({uint32_t(m.ranges.size()),uint32_t(s.materials.size()),group});
        AssetMaterial material{};
        auto linear=[](uint8_t c){return std::pow(float(c)/255.f,2.2f);};
        material.colorRoughness={linear(color[0]),linear(color[1]),linear(color[2]),color[3]?.34f:.71f};
        material.emissionMetallic.w=color[3]?.9f:0.f;
        material.doubleSided=1;
        s.materials.push_back(material);s.materialNames.emplace_back("Social / Lara 09");
        std::vector<unsigned char> data(nv*9);
        const unsigned samples=group==1?9u:group==2?12u:1u;
        for(unsigned j=0;j<samples;++j){
            read(data.data(),data.size());
            MeshRange r{};
            r.firstVertex=uint32_t(m.vertices.size());r.firstIndex=uint32_t(m.indices.size());
            r.firstMeshlet=uint32_t(m.meshlets.size());
            for(size_t k=0;k<data.size();k+=9){
                int16_t p[3];int8_t n[3];
                std::memcpy(p,data.data()+k,6);std::memcpy(n,data.data()+k+6,3);
                Vertex v{};
                v.position={p[0]/16000.f,p[1]/16000.f,p[2]/16000.f};
                v.normal={n[0]/127.f,n[1]/127.f,n[2]/127.f};
                m.vertices.push_back(v);
            }
            for(auto i:idx)m.indices.push_back(r.firstVertex+i);
            FinishRange(m,r);m.ranges.push_back(r);m.motions.emplace_back();m.deformations.emplace_back();
        }
    }
    check(!parts.empty());m.skin.resize(m.vertices.size());
}

struct Controls {
    int pose=0,target=0;
    unsigned mouth=0,locked=0;
    WORD prev=0;
    double next=0;
    void sample(const XINPUT_GAMEPAD& pad,double now){
        const WORD buttons=pad.wButtons;
        const auto pressed=buttons&~prev;prev=buttons;
        if(pressed&XINPUT_GAMEPAD_DPAD_DOWN)target=8;
        if(pressed&XINPUT_GAMEPAD_DPAD_UP)target=0;
        if(pressed&XINPUT_GAMEPAD_DPAD_LEFT)target=std::max(0,pose-1);
        if(pressed&XINPUT_GAMEPAD_DPAD_RIGHT)target=std::min(8,pose+1);
        if(pressed&XINPUT_GAMEPAD_RIGHT_THUMB)target=pose;
        if(pose!=target && (now>=next || (pressed&15))){
            pose+=target>pose?1:-1;next=now+.095;
        }
        const int key=buttons&XINPUT_GAMEPAD_A?0:buttons&XINPUT_GAMEPAD_B?1:
                      buttons&XINPUT_GAMEPAD_X?2:buttons&XINPUT_GAMEPAD_Y?3:-1;
        const unsigned bank=buttons&XINPUT_GAMEPAD_LEFT_SHOULDER?4u:
                            buttons&XINPUT_GAMEPAD_RIGHT_SHOULDER?8u:0u;
        const unsigned held=key<0?0u:(1u+unsigned(key)+bank)%12u;
        if(pressed&XINPUT_GAMEPAD_START)locked=locked?0u:held;
        if(pressed&XINPUT_GAMEPAD_BACK){locked=0;target=0;}
        mouth=key<0?locked:held;
    }
    void append(RenderScene& scene,bool focused,double now){
        XINPUT_STATE state{};
        bool found=false;
        if(focused)for(DWORD i=0;i<XUSER_MAX_COUNT;++i)
            if(XInputGetState(i,&state)==ERROR_SUCCESS){found=true;break;}
        if(found)sample(state.Gamepad,now);
        else {prev=0;mouth=locked;target=pose;}
        const float t=float(pose)/8.f;
        for(const auto& part:parts){
            RenderObject o{};
            o.mesh=part.mesh+(part.group==1?unsigned(pose):part.group==2?mouth:0u);
            o.material=part.material;o.flags=DynamicObject|NoCollision;
            o.id=0x4c090000u+uint32_t(&part-parts.data());
            const float k=part.group==3?0.f:t;
            o.current.p={0,.159f-.305f*k,5.707f+.383f*k};
            o.previous=o.current;scene.objects.push_back(o);
        }
        scene.count=uint32_t(scene.objects.size());
    }
};
}
