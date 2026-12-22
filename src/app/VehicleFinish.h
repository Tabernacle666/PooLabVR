#pragma once
#include "Assets.h"
#include "BridgeTrial.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace OASIS::VehicleLab {
// One thermal proxy per vehicle. No time warp or dependence on camera distance.
struct TyreWarmth {
    double previous=-1.,value{};
    float Update(double now,std::array<double,3> work,bool occupied){
        const double dt=previous<0.?0.:std::clamp(now-previous,0.,.25);
        previous=now;
        const auto [speed,brake,slip]=work;
        const double rolling=std::abs(speed);
        const double input=occupied?std::min(1.,rolling*.012+rolling*.10*brake+std::abs(slip)*.22):0.;
        value+=(input-value)*(1.-std::exp(-dt/(input>value?9.:65.)));
        return float(value);
    }
};

inline bool CanFinish(const AssetMaterial& m){
    return !m.unlit&&!m.alphaMode&&!m.viewRole&&m.emissive==Invalid&&
           m.emissionMetallic.x+m.emissionMetallic.y+m.emissionMetallic.z<=0.f;
}

// The GLB shares rubber with hoses, pedals and the steering wheel, and
// shares amber enamel between body and rims. Split only those wheel uses
// before AppendLiveRig. Existing material indices include the load palette.
inline void ApplyMunicipalFinish(SceneData& source,uint32_t identity){
    const auto count=source.materials.size();
    std::vector<uint32_t> wheelVariant(count,Invalid);
    for(auto& part:source.objects){
        const auto slot=part.material;
        if(slot>=count||slot>=source.materialNames.size()||!CanFinish(source.materials[slot]))continue;
        const auto& name=source.materialNames[slot];
        if(name!="Rubber"&&name!="Municipal amber")continue;
        const auto node=source.meshes.motions.at(part.mesh).node;
        if(node>=source.nodeNames.size())continue;
        const auto& n=source.nodeNames[node];
        if(n!="FrontL_mesh"&&n!="FrontR_mesh"&&n!="RearL_mesh"&&n!="RearR_mesh")continue;
        auto& variant=wheelVariant[slot];
        if(variant==Invalid){
            auto m=source.materials[slot];
            const bool tyre=name=="Rubber";
            m.viewRole=tyre?40u+identity:36u;
            if(!tyre){m.opticalLayers.x=.58f;m.opticalLayers.y=.19f;}
            m.opticalPolicy.x=.25f;
            variant=uint32_t(source.materials.size());
            source.materials.push_back(m);
            source.materialNames.emplace_back(tyre?"Municipal sidewall":"Municipal rim");
        }
        part.material=variant;
    }
    for(size_t i=0;i<count&&i<source.materialNames.size();++i){
        auto& m=source.materials[i];
        if(!CanFinish(m))continue;
        const auto& name=source.materialNames[i];
        if(name=="Municipal amber"||name=="Charcoal enamel"){
            m.viewRole=33u;
            m.opticalLayers.x=name=="Municipal amber"?.52f:.19f;
            m.opticalLayers.y=.23f;
        }else if(name=="Chromed rod")m.viewRole=34u;
        else if(name=="Gunmetal"||name=="Brass unions")m.viewRole=35u;
        else if(name=="Industrial R4")m.viewRole=40u+identity;
        else continue;
        m.opticalPolicy.x=.25f;
    }
}

// These roles belong to the live rig only. Keep the imported albedo, texture
// channels, alpha, emission and underlying metallic/roughness values intact.
inline void ApplyVehicleFinish(SceneData& source,std::wstring_view env,uint32_t identity){
    if(env==L"OASIS_MUNICIPAL_GLB")return ApplyMunicipalFinish(source,identity);
    const bool car=env==L"OASIS_GT94_GLB",truck=env==L"OASIS_F190_GLB";
    if(!car&&!truck&&env!=L"OASIS_FOURTRAX_GLB"&&env!=L"OASIS_BIGRED_GLB"&&env!=L"OASIS_BIKE_GLB")return;
    for(size_t i=0;i<source.materials.size()&&i<source.materialNames.size();++i){
        auto& m=source.materials[i];
        if(!CanFinish(m))continue;
        auto name=source.materialNames[i];
        for(char& c:name)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        const auto has=[&](std::string_view term){return name.find(term)!=std::string::npos;};
        const auto& c=m.colorRoughness;
        const bool tyre=truck?(name=="tire"||name=="tread"||name=="raised"):
            has("pneu")||has("gomme")||has("tire")||has("tyre")||has("tread")||has("crampon")||
            has("ohtsu")||has("flanc")||has("dunlop")||has("knobb")||name=="rubber";
        const bool alloy=has("jante")||has("rim")||has("chrome")||has("chrom")||has("bronze")||
            has("spoke")||has("rayon")||name=="mauve"||name=="nickel"||name=="hub"||name=="acier";
        const bool paint=car?(name=="pomme"||name=="trappes"):truck?name=="fleet":
            (has("rouge")||has("paint")||has("plastique honda")||
            (c.x>.15f&&c.x>c.y*2.f&&c.x>c.z*2.f&&c.w<.62f))&&!has("feu")&&!has("lens")&&!has("tail");
        if(tyre)m.viewRole=40u+identity;
        else if(paint){
            if(truck&&BridgeTrial::enabled)m.colorRoughness={.85f,.85f,.82f,m.colorRoughness.w};
            m.viewRole=car?32u:33u;
            m.opticalLayers.x=car?1.f:truck?.78f:.48f;
            m.opticalLayers.y=car?.085f:truck?.15f:.21f;
        }else if(alloy||(car&&name=="ivoire"))m.viewRole=34u;
        else if(m.emissionMetallic.w>.45f&&c.w<.55f)m.viewRole=35u;
        else continue;
        m.opticalPolicy.x=.25f; // broad reflected radiance, no new DXR queries
    }
}
}
