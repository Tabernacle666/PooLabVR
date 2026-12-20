#pragma once
#include "Scene.h"
#include <numbers>

namespace OASIS::Torque {
constexpr float Tau=2*std::numbers::pi_v<float>;
struct Meter {
    float level=.25f;
    uint32_t pages{},target=1,visible{},selected{},instances{};
    uint64_t source{},authored{};
    std::array<uint32_t,6> triangles{};
    bool overflow{},valid{};
    double gpuMs{},fps{};
    void Move(float axis,float dt){
        if(std::abs(axis)>.24f)level=std::clamp(level+std::copysign((std::abs(axis)-.24f)*.32f,axis)*dt,0.f,1.f);
        target=uint32_t(std::round(std::exp2(12.f*level)));
    }
};

inline MG2::Mesh Jewel(std::array<float,4> color,bool ring){
    MG2::Mesh mesh;mesh.color=color;
    const int nu=ring?128:48,nv=ring?12:24;
    for(int i=0;i<nu;++i)for(int j=0;j<=nv;++j){
        const float u=Tau*i/nu,v=ring?Tau*j/nv:Tau*(.5f*j/nv-.25f);
        const float cu=std::cos(u),su=std::sin(u),cv=std::cos(v),sv=std::sin(v);
        const float r=ring?.048f:1.f,d=ring?1.f+r*cv:cv;
        mesh.vertices.push_back({{d*cu,d*su,r*sv},{cu*cv,su*cv,sv},{float(i)/nu,float(j)/nv}});
        if(j==nv)continue;
        uint32_t a=i*(nv+1)+j,b=((i+1)%nu)*(nv+1)+j;
        if(ring||j>0)mesh.indices.insert(mesh.indices.end(),{a,b,a+1});
        if(ring||j<nv-1)mesh.indices.insert(mesh.indices.end(),{a+1,b,b+1});
    }
    return mesh;
}

inline MG2::ObjectPage Orbit(uint32_t index,const MG2::Population& world){
    MG2::ObjectPage page;
    page.key={index,0,-2,0};
    page.origin={0,.24,-4};
    const auto first=world.handles.Admit(page.key);
    page.objects.reserve(256);
    const float layer=std::log2(1.f+index);
    const double phase=std::fmod(index*2.399963229728653,6.283185307179586);
    const float tilt=.85f*std::sin(float(phase)*3);
    const float turn=float(phase);
    const float ct=std::cos(turn),st=std::sin(turn),ca=std::cos(tilt),sa=std::sin(tilt);
    const float radius=1.32f+.105f*layer+.085f*std::cos(float(phase)*7);
    for(uint32_t j=0;j<256;++j){
        const float u=Tau*(j+.5f)/256+turn;
        const float undulation=std::sin(u*5+turn*3);
        const float r=radius*(1+.095f*undulation);
        const float x=r*std::cos(u),y=r*std::sin(u),z=.18f*std::cos(5*u+turn*3);
        const float size=(j%16==0?.051f:j%4==0?.025f:.0105f)*std::exp2(-.19f*layer);
        uint32_t model=(index+j/16)%7==0?2u:(index%3==1?1u:0u);
        if(j%16==0)model+=3;
        page.objects.push_back({x*ct+(sa*y+ca*z)*st,-x*st+(sa*y+ca*z)*ct,size,turn,
            model,first+j,0,0,ca*y-sa*z,tilt,u});
    }
    return page;
}

inline Scene Exhibit(std::shared_ptr<Meter> meter){
    Scene scene;
    scene.meter=meter;
    scene.light={-3,6,1};
    for(bool ring:{false,true})for(auto rgb:std::array<std::array<float,4>,3>{{
        {1.f,.39f,.055f,1},{.025f,.70f,1.f,1},{.62f,.22f,1.f,1}}})
        scene.models.push_back({Jewel(rgb,ring)});
    for(size_t i=0;i<scene.models.size();++i)for(auto& mesh:scene.models[i])
        meter->triangles[i]+=uint32_t(mesh.indices.size()/3);
    const auto heart=WorldPoint{0,.24,-4};
    scene.Place(0,heart,.42f);
    std::array<uint32_t,9> rings{};
    for(unsigned i=0;i<rings.size();++i)rings[i]=scene.Place(3+i%3,heart,.55f+.069f*i);
    for(auto& [key,page]:scene.world->pages)for(auto& instance:page.objects)
        meter->authored+=meter->triangles[instance.species];
    scene.update=[rings,clock=TraceCadence{},start=int64_t{}](int64_t now,const Scene::Rotate& rotate)mutable{
        const bool first=!start;
        if(first)start=now;
        if(!clock.Due(now,first))return;
        const float t=float((now-start)*1.e-9);
        for(unsigned i=0;i<rings.size();++i)
            rotate(rings[i],t*(.18f+.023f*i)+i*.37f,.54f*std::sin(t*.37f+i),Tau*i/9.f);
    };
    scene.world->populate=[meter](const MG2::Population& world,MG2::PartitionedPopulation& pool,
            const MG2::Cuts& cuts,std::vector<uint32_t>& retired){
        const auto goal=meter->target;
        for(unsigned step=0;step<32&&meter->pages!=goal;++step){
            if(meter->pages<goal){
                if(!pool.Available())break;
                auto page=Orbit(meter->pages++,world);
                for(auto& object:page.objects)meter->authored+=meter->triangles[object.species];
                pool.Add(page,cuts.models);
                world.pages.emplace(page.key,std::move(page));
            }else{
                const GpuTileKey key{--meter->pages,0,-2,0};
                for(auto& object:world.pages.at(key).objects)meter->authored-=meter->triangles[object.species];
                pool.Remove(world.pages.at(key),retired);
                world.pages.erase(key);
                world.handles.Release(key);
            }
        }
    };
    return scene;
}
}
