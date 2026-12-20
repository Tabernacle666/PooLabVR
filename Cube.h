#pragma once
#include "Scene.h"

namespace OASIS {
inline Scene CreateScene(){
    Scene scene;
    MG2::Mesh cube;
    cube.color={.11f,.56f,.86f,1};
    for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
        const uint32_t first=uint32_t(cube.vertices.size());
        for(int i=0;i<4;++i){
            MG2::Vertex v{};
            v.normal[axis]=float(sign);
            v.position[axis]=sign*.18f;
            v.position[(axis+1)%3]=(i&1)?.18f:-.18f;
            v.position[(axis+2)%3]=sign*((i&2)?.18f:-.18f);
            cube.vertices.push_back(v);
        }
        for(auto j:{0u,1u,2u,2u,1u,3u})cube.indices.push_back(first+j);
    }
    scene.models.push_back({std::move(cube)});
    const auto id=scene.Place(0,{0,-.08,-1.45});
    scene.update=[id,clock=TraceCadence{},start=int64_t{}](int64_t now,const Scene::Rotate& rotate)mutable{
        const bool first=!start;
        if(first)start=now;
        if(clock.Due(now,first)){
            float yaw=float(std::fmod(double(now-start)*1e-9,24.)*.2617993877991494);
            if(!rotate(id,yaw,.29f,.12f))throw std::runtime_error("Cube pose");
        }
    };
    return scene;
}
}
