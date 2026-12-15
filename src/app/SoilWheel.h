#pragma once
#include "SoilMobility.h"
#include <utility>

namespace OASIS::Matter {

struct SoilWheelState {
    std::map<SoilCellKey, SoilContactState> contacts;
};
struct SoilWheelResult {
    Tangent2 forceN{}; // tangent-frame force on the wheel, not on the soil
    double mudLoadN{}, sinkageM{}, plasticVolumeM3{}, bearingVolumeM3{};
};

// A wheel footprint is sampled in its own forward/lateral frame. Cell loads
// sum to the supplied wheel load; mixed firm/mud support leaves the remaining
// load to the existing firm-contact path. Transient contact history belongs
// only to the currently intersected material cells.
inline SoilWheelResult StepSoilWheel(SoilPatch& patch, const SoilMaterial& material,
    SoilWheelState& wheel, Tangent2 center, double headingRad,
    double lengthM, double widthM, double mobilizedDepthM, double normalN,
    Tangent2 centerVelocityMps, double peripheralSpeedMps, double dt, SoilMobility* mobility=nullptr,const TreadFrame* tread=nullptr) {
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
    std::vector<SoilTransfer> moves,bearingMoves;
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
        const auto after=patch.Read(key);
        const double movable=after.rooted?after.overburdenM:after.thicknessM;
        result.mudLoadN+=load;
        result.forceN.x+=response.wheelForceN.x;
        result.forceN.y+=response.wheelForceN.y;
        // Bearing is a separate normal-load mechanism. Incompressible wet
        // earth moves sideways under the tire until the pressure-supported
        // indentation is reached. Only previous load-set displacement
        // supports it; an eroded hole by itself is not consolidated soil.
        if(response.rootedSupport){weightedSinkage+=response.sinkageM*load;continue;}
        const double indentation=soil.bearingSetM;
        const double remaining=std::max(0.,response.sinkageM-indentation);
        const double rate=std::sqrt(9.81*remaining);
        const double depth=std::min({remaining,rate*dt,movable})*std::min(1.,area/(cellM*cellM));
        if(depth>0.){
            const Tangent2 source{(double(key.x)+.5)*cellM,(double(key.y)+.5)*cellM};
            const double across=(source.x-center.x)*side.x+(source.y-center.y)*side.y;
            const auto shift=[&](double sign){
                const double delta=sign*(widthM*.5+cellM)-across;
                return patch.Key({source.x+delta*side.x,source.y+delta*side.y});
            };
            // Split normal displacement toward both free flanks; the closer
            // free flank receives more. This is independent of wheel slip.
            const double right=std::clamp(.5+across/widthM,0.,1.);
            bearingMoves.push_back({key,shift(1.),depth*right,true});
            bearingMoves.push_back({key,shift(-1.),depth*(1.-right),true});
            result.bearingVolumeM3+=depth*cellM*cellM;
        }
        // Report only the remaining penetration below the modified ground;
        // the existing depression is already in the chassis ground height.
        weightedSinkage+=remaining*load;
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
        // Distribute the projected tread width over the footprint samples.
        // Summing sqrt(cell area) would count the same width repeatedly
        // along the direction of shear and depend on grid resolution.
        const double transverseWidth=lengthM*std::abs(dir.x*side.x+dir.y*side.y)
            +widthM*std::abs(dir.x*forward.x+dir.y*forward.y);
        const double volume=response.plasticSlipM*std::min(response.sinkageM,
            std::max(0.,mobilizedDepthM))*transverseWidth*area/(lengthM*widthM);
        const double shearDepth=std::min(movable,volume/(cellM*cellM));
        if(dest!=key && shearDepth>0.){
            moves.push_back({key,dest,shearDepth});
            result.plasticVolumeM3+=shearDepth*cellM*cellM;
            exitSum.x+=target.x*shearDepth;exitSum.y+=target.y*shearDepth;
            weightedStrength+=response.shearStrengthPa*shearDepth;
        }
    }
    result.sinkageM=weightedSinkage/normalN;
    if(mobility&&tread)mobility->CaptureTread(moves,*tread);
    else if(mobility&&!moves.empty()){
        const double depth=result.plasticVolumeM3/(cellM*cellM);
        // Tangential tread velocity relative to ground gives the ejection
        // direction. Add chassis translation to get the clod world velocity.
        mobility->Move(moves,{exitSum.x/depth,exitSum.y/depth},
            {centerVelocityMps.x+.8*slip.x,centerVelocityMps.y+.8*slip.y},
            std::hypot(slip.x,slip.y),weightedStrength/depth);
    }else patch.Transfer(moves);
    if(mobility)mobility->Push(bearingMoves);else patch.Transfer(bearingMoves);
    wheel.contacts=std::move(current);
    return result;
}

} // namespace OASIS::Matter
