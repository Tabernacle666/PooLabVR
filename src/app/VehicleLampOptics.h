#pragma once
#include "Assets.h"
#include <algorithm>
#include <cmath>

namespace OASIS::VehicleLab {
// Shared Big Red reference optics; vehicle owns the physical attachment.
inline float RoadGeneratorLevel(bool running,double rpm,double idle,double elapsed){
        if(!running){
            const double v=idle/4000.;
            return float(v*std::sqrt(v));
        }
        const double voltage=std::clamp(rpm/4000.,0.,1.);
        const double intensity=voltage*std::sqrt(voltage);
        const double belowIdle=std::clamp((idle-rpm)/140.,0.,1.);
        const double pulse=.55+.45*std::sin(rpm*elapsed*.031+.7*std::sin(elapsed*79.));
        return float(intensity*(1.-belowIdle*pulse*.85));
}
inline void ConfigureRoadHeadlamp(SceneLight& light){
    light.radius=27.f;light.power=360.f;light.color={1.f,.60f,.25f};
    light.outerCos=.87f;light.innerCos=.96f;
}
inline MicroLight RoadTailEmitter(XMFLOAT3 anchor,XMFLOAT3 rear,float level){
    MicroLight light{};light.position=Add(anchor,Scale(rear,.06f));
    light.range=1.5f;light.emitterRadius=.025f;light.color={1.f,.035f,.012f};
    light.power=.45f*level;light.direction=rear;light.outerCos=-.05f;light.innerCos=.72f;
    light.family=MicroFamily::Vehicle;return light;
}
inline AssetMaterial RoadOpticalMaterial(AssetMaterial m,float level,bool lens,bool frontLens,unsigned channel){
    // Keep the authored glass geometry, textures and normal detail.
    // A subtle warm diffuse glow makes the glass readable at idle.
    if(lens){
        m.colorRoughness.w=std::max(m.colorRoughness.w,.20f);
        if(m.alphaMode==2u)m.alpha=std::max(m.alpha,.22f);
        m.emissionMetallic.x=.85f*level;
        m.emissionMetallic.y=.57f*level;
        m.emissionMetallic.z=.29f*level;
        if(frontLens){m.emissionMetallic.x*=12.f;m.emissionMetallic.y*=12.f;m.emissionMetallic.z*=12.f;}
    }else{
        m.emissionMetallic={9.f*level,5.8f*level,2.7f*level,0.f};
        m.alphaMode=0;m.alpha=1.f;
    }
    if(channel){
        const float intensity=lens?4.f:12.f;
        m.emissionMetallic={intensity*level,.035f*intensity*level,.012f*intensity*level,0.f};
    }
    m.emissive=Invalid;
    return m;
}
}
