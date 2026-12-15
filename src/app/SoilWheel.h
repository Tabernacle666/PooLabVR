#pragma once
#include "SoilMobility.h"
#include <utility>

namespace OASIS::Matter {

struct SoilWheelState {
    std::map<SoilCellKey, SoilContactState> contacts;
};
struct SoilWheelResult {
    Tangent2 forceN{}; // tangent-frame force on the wheel, not on the soil
    double mudLoadN{}, sinkageM{}, plasticVolumeM3{};
};

// A wheel footprint is sampled in its own forward/lateral frame. Cell loads
// sum to the supplied wheel load; mixed firm/mud support leaves the remaining
// load to the existing firm-contact path. Transient contact history belongs
// only to the currently intersected material cells.
inline SoilWheelResult StepSoilWheel(SoilPatch& patch, const SoilMaterial& material,
    SoilWheelState& wheel, Tangent2 center, double headingRad,
    double lengthM, double widthM, double mobilizedDepthM, double normalN,
    Tangent2 centerVelocityMps, double peripheralSpeedMps, double dt, SoilMobility* mobility=nullptr) {
    if (lengthM <= 0. || widthM <= 0. || normalN <= 0. || dt <= 0.) {
        wheel.contacts.clear(); return {};
    }
    const Tangent2 forward{std::cos(headingRad),std::sin(headingRad)};
    const Tangent2 side{-forward.y,forward.x};
    const Tangent2 slip{centerVelocityMps.x-forward.x*peripheralSpeedMps,
                        centerVelocityMps.y-forward.y*peripheralSpeedMps};
    const double cellM=patch.CellSize();
    const int nx=std::max(1,int(std::ceil(2.*lengthM/cellM)));
    const int ny=std::max(1,int(std::ceil(2.*widthM/cellM)));
    const double sampleArea=lengthM*widthM/(double(nx)*ny);
    std::map<SoilCellKey,double> areas;
    for(int i=0;i<nx;++i) for(int j=0;j<ny;++j) {
        const double u=lengthM*((i+.5)/nx-.5), v=widthM*((j+.5)/ny-.5);
        areas[patch.Key({center.x+forward.x*u+side.x*v,
                         center.y+forward.y*u+side.y*v})]+=sampleArea;
    }
    const double pressure=normalN/(lengthM*widthM);
    SoilWheelResult result{};
    std::map<SoilCellKey,SoilContactState> current;
    std::vector<SoilTransfer> moves;
    double weightedSinkage=0.,weightedStrength=0.;
    Tangent2 exitSum{};
    for(const auto& [key,area]:areas) {
        const auto soil=patch.Read(key);
        if(soil.thicknessM<=0.)continue;
        auto previous=wheel.contacts.find(key);
        auto& state=current[key];
        if(previous!=wheel.contacts.end())state=previous->second;
        const double load=pressure*area;
        const auto response=patch.Contact(material,key,state,load,area,slip,dt);
        result.mudLoadN+=load;
        result.forceN.x+=response.wheelForceN.x;
        result.forceN.y+=response.wheelForceN.y;
        weightedSinkage+=response.sinkageM*load;
        if(response.plasticSlipM<=0.)continue;
        // A reduced swept-volume estimate: depth times transverse contact
        // width times plastic slip. Move it in the direction of shear exerted
        // by the tread, beyond the loaded footprint; never create volume.
        const double mag=std::hypot(response.wheelForceN.x,response.wheelForceN.y);
        if(mag<=0.)continue;
        const Tangent2 dir{-response.wheelForceN.x/mag,-response.wheelForceN.y/mag};
        const double reach=.5*(lengthM*std::abs(dir.x*forward.x+dir.y*forward.y)
                              +widthM*std::abs(dir.x*side.x+dir.y*side.y))+cellM;
        const Tangent2 source{(double(key.x)+.5)*cellM,(double(key.y)+.5)*cellM};
        const double along=(source.x-center.x)*dir.x+(source.y-center.y)*dir.y;
        const Tangent2 target{source.x+dir.x*(reach-along),source.y+dir.y*(reach-along)};
        const SoilCellKey dest=patch.Key(target);
        // The depth of the mobilized shear layer is a physical input
        // from the tread/soil contact, not the full bearing sinkage.
        const double volume=response.plasticSlipM*std::min(response.sinkageM,
            std::max(0.,mobilizedDepthM))*std::sqrt(area);
        const double depth=std::min(soil.thicknessM,volume/(cellM*cellM));
        if(dest!=key && depth>0.){
            moves.push_back({key,dest,depth});
            result.plasticVolumeM3+=depth*cellM*cellM;
            exitSum.x+=target.x*depth;exitSum.y+=target.y*depth;
            weightedStrength+=response.shearStrengthPa*depth;
        }
    }
    result.sinkageM=weightedSinkage/normalN;
    if(mobility&&!moves.empty()){
        const double depth=result.plasticVolumeM3/(cellM*cellM);
        // Tangential tread velocity relative to ground gives the ejection
        // direction. Add chassis translation to get the clod world velocity.
        mobility->Move(moves,{exitSum.x/depth,exitSum.y/depth},
            {centerVelocityMps.x+.8*slip.x,centerVelocityMps.y+.8*slip.y},
            std::hypot(slip.x,slip.y),weightedStrength/depth);
    }else patch.Transfer(moves);
    wheel.contacts=std::move(current);
    return result;
}

} // namespace OASIS::Matter
