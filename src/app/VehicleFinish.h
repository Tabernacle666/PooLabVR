#pragma once
#include "Assets.h"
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

// These roles belong to the live rig only. Keep the imported albedo, texture
// channels, alpha, emission and underlying metallic/roughness values intact.
inline void ApplyVehicleFinish(SceneData& source,std::wstring_view env,uint32_t identity){
    const bool car=env==L"OASIS_GT94_GLB",truck=env==L"OASIS_F190_GLB";
    if(!car&&!truck&&env!=L"OASIS_FOURTRAX_GLB"&&env!=L"OASIS_BIGRED_GLB"&&env!=L"OASIS_BIKE_GLB")return;
    for(size_t i=0;i<source.materials.size()&&i<source.materialNames.size();++i){
        auto& m=source.materials[i];
        if(m.unlit||m.alphaMode||m.viewRole||m.emissive!=Invalid||
            m.emissionMetallic.x+m.emissionMetallic.y+m.emissionMetallic.z>0.f)continue;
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
