#pragma once
#include "SoilMobility.h"
#include <utility>

namespace OASIS::Matter {

struct SoilWheelState {
    Tangent2 bankVelocity{};
    double bankDepthM{};
    std::map<SoilCellKey, SoilContactState> contacts;
};
struct SoilWheelResult {
    Tangent2 forceN{}; // tangent-frame force on the wheel, not on the soil
    double mudLoadN{}, sinkageM{}, plasticVolumeM3{}, bearingVolumeM3{};
    double slipperyFirmLoadN{},snowSweptM3{},snowCrushedM3{};
};
// Reduced passive earth pressure on the projected lug faces. The basal
// shear response already exists: only the excess face strength is new.
// A face may hold elastically, or yield and sweep a volume from the bank.
struct LugFaceResult {double forceN{},plasticM{},faceAreaM2{};};
inline LugFaceResult StepLugFace(const SoilMaterial& m,const SoilHistory& h,
    double cohesionPa,double frictionTan,double baseShearPa,double pressurePa,
    double areaM2,double depthM,double pitchM,double slope,double contactForeM,
    double driveSlipMps,double dt,double& elasticM){
    if(depthM<=0.||pitchM<=0.||areaM2<=0.||dt<=0.||
       slope*contactForeM<=0.||slope==0.){
        elasticM=0.;return {};
    }
    const double direction=std::copysign(1.,slope);
    const double engagement=std::abs(slope)/std::hypot(1.,slope);
    const double faceArea=areaM2*std::min(1.,depthM/pitchM)*engagement;
    const double kp=std::pow(std::hypot(1.,frictionTan)+frictionTan,2.);
    const double effectivePressure=pressurePa*(1.-std::clamp(h.excessPressureRatio,0.,1.));
    const double passive=kp*effectivePressure+2.*cohesionPa*std::sqrt(kp);
    const double capacity=faceArea*std::max(0.,passive-baseShearPa);
    // A lug cannot store metres of elastic travel in a 2 cm tooth.
    // Its available engagement depth also bounds elastic displacement.
    const double stiffness=std::max(faceArea*m.shearStiffnessPaPerM,capacity/depthM);
    if(stiffness<=0.||capacity<=0.){elasticM=0.;return {};}
    // The loaded uphill face only resists rotation into that face. When the
    // direction reverses its elastic load is released, not carried to the
    // opposite wall of the rut.
    if(elasticM*direction<0.)elasticM=0.;
    const double trial=std::max(0.,elasticM*direction+driveSlipMps*direction*dt);
    const double held=std::min(trial,capacity/stiffness);
    elasticM=direction*held;
    return {direction*stiffness*held,trial-held,faceArea};
}

// A wheel footprint is sampled in its own forward/lateral frame. Cell loads
// sum to the supplied wheel load; mixed firm/mud support leaves the remaining
// load to the existing firm-contact path. Transient contact history belongs
// only to the currently intersected material cells.
inline SoilWheelResult StepSoilWheel(SoilPatch& patch, const SoilMaterial& material,
    SoilWheelState& wheel, Tangent2 center, double headingRad,
    double lengthM, double widthM, double mobilizedDepthM, double normalN,
    Tangent2 centerVelocityMps, double peripheralSpeedMps, double dt, SoilMobility* mobility=nullptr,const TreadFrame* tread=nullptr,
    double supportSlope=0.,double landingJm2=0.) {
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
    const double driveSlip=peripheralSpeedMps-centerVelocityMps.x*forward.x-centerVelocityMps.y*forward.y;
    SoilWheelResult result{};
    std::map<SoilCellKey,SoilContactState> current;
    std::vector<SoilTransfer> moves,bearingMoves;
    bearingMoves.reserve(areas.size()*3); // two flanks and leading edge
    // Transport the previous bank velocity in chart coordinates for the
    // gravitational settling time of the engaged depth. A turning footprint
    // leaves an outward component even when its tyres have no side slip.
    const double tau=wheel.contacts.empty()?0.:std::sqrt(wheel.bankDepthM/9.81);
    const double memory=tau/(tau+dt);
    auto& bank=wheel.bankVelocity;
    bank={std::lerp(centerVelocityMps.x,bank.x,memory),
          std::lerp(centerVelocityMps.y,bank.y,memory)};
    const double axial=bank.x*forward.x+bank.y*forward.y;
    const double lateral=bank.x*side.x+bank.y*side.y;
    const double speed2=axial*axial+lateral*lateral;
    const double total=std::abs(axial)+std::abs(lateral);
    const double frontShare=total>0.?std::abs(axial)/total:0.;
    wheel.bankDepthM=0.;
    double weightedSinkage=0.,weightedStrength=0.;
    Tangent2 exitSum{};
    for(const auto& [key,area]:areas) {
        auto soil=patch.Read(key);
        const double share=std::min(1.,area/(cellM*cellM));
        const double punch=landingJm2>0.?patch.FractureSnow(key,soil,landingJm2*share):0.;
        if(punch>0.)soil=patch.Read(key);
        if((pressure>SoilPatch::SnowHardnessPa||SoilPatch::PackedGravel(soil))&&
            patch.YieldBed(key,soil,pressure))soil=patch.Read(key);
        if(SoilPatch::PackedSnow(soil))continue; // firm elastic contact
        if(soil.thicknessM<=0.){
            if(patch.SlipperyBase(key))result.slipperyFirmLoadN+=pressure*area;
            continue;
        }
        if(mobility&&pressure>0.)mobility->MarkContact(key);
        auto previous=wheel.contacts.find(key);
        auto& state=current[key];
        if(previous!=wheel.contacts.end())state=previous->second;
        const double load=pressure*area;
        if(SoilPatch::PackedGravel(soil)){
            // Packed aggregate is a load-bearing skeleton, not a soft mud
            // footprint. Leave its load to the ordinary elastic tire path.
            // An exposed grain may overturn when the tread does enough work
            // against its local seating pressure.
            if(mobility&&tread&&mobilizedDepthM>0.){
                constexpr double r=SoilPatch::GravelGrainRadiusM;
                const auto hash=std::uint64_t(key.x)*0x9e3779b97f4a7c15ull^
                    std::uint64_t(key.y)*0xbf58476d1ce4e5b9ull;
                const double flankAngle=2.*std::numbers::pi*double((hash^(hash>>32))&65535u)/65536.;
                const Tangent2 flank{std::cos(flankAngle),std::sin(flankAngle)};
                const double closing=std::max(0.,slip.x*flank.x+slip.y*flank.y);
                const double grainArea=std::numbers::pi*r*r;
                const double exposed=patch.GravelExposedDepth(key);
                // Only the projecting flank receives shear work; seating
                // resistance is pressure times the grain section times radius.
                const double seating=pressure*grainArea*r;
                state.gravelWorkJ+=Gravel.residualFrictionTan*pressure*grainArea*closing*dt;
                if(exposed>0.&&closing>0.&&seating>0.&&state.gravelWorkJ>=seating){
                    const double speed=std::hypot(slip.x,slip.y);
                    if(mobility->EjectGravelGrain(key,{centerVelocityMps.x+slip.x,centerVelocityMps.y+slip.y},
                        std::min(speed,closing)))state.gravelWorkJ-=seating;
                }
            }
            continue;
        }
        const auto response=patch.Contact(material,key,state,load,area,slip,dt);
        // Use the actual loaded bank, not an arbitrary forward impulse.
        // Projected lug area comes from pitch/depth already in the tire rig.
        LugFaceResult lug{};
        const Tangent2 source{(double(key.x)+.5)*cellM,(double(key.y)+.5)*cellM};
        const double bankSign=std::copysign(1.,supportSlope);
        const auto behind=patch.Key({source.x-bankSign*forward.x*cellM,
                                    source.y-bankSign*forward.y*cellM});
        const bool onBank=tread&&supportSlope*tread->contactFore>0.&&
            supportSlope*((source.x-tread->hub.x)*forward.x+(source.y-tread->hub.y)*forward.y)>0.&&
            patch.SurfaceDelta(key)>patch.SurfaceDelta(behind);
        if(onBank){
            const auto c=patch.Read(key);
            const auto& history=SoilPatch::ActiveHistory(c);
            const auto mat=patch.ColumnMaterial(c,material);
            const double intact=std::exp(-history.plasticTravelM/mat.remouldingLengthM);
            const auto root=patch.ContactRoot(c.cover);
            const bool rooted=patch.RootSupports(c);
            const double cohesion=rooted?root.cohesionPa:std::lerp(mat.residualCohesionPa,mat.peakCohesionPa,intact);
            const double friction=rooted?root.frictionTan:std::lerp(mat.residualFrictionTan,mat.peakFrictionTan,intact);
            lug=StepLugFace(mat,history,cohesion,friction,response.shearStrengthPa,pressure,area,
                tread->depth,tread->pitch,supportSlope,tread->contactFore,driveSlip,dt,state.lugElasticM);
            if(rooted&&lug.plasticM>0.)
                patch.WorkRootFace(key,std::abs(lug.forceN)*lug.plasticM/area);
        }else state.lugElasticM=0.;
        const auto after=patch.Read(key);
        const double movable=SoilPatch::Movable(after);
        result.mudLoadN+=load;
        // The transmitted shear of the mud film cannot exceed its basal
        // grip. The tire may still displace material; only the horizontal
        // reaction transferred to the chassis is limited by the slippery bed.
        Tangent2 force{response.wheelForceN.x+forward.x*lug.forceN,
                       response.wheelForceN.y+forward.y*lug.forceN};
        const double limit=load*patch.BasalGripLimit(key,SoilPatch::ActiveDepth(soil),mobilizedDepthM);
        const double magnitude=std::hypot(force.x,force.y);
        if(magnitude>limit){const double scale=limit/magnitude;force.x*=scale;force.y*=scale;}
        result.forceN.x+=force.x;result.forceN.y+=force.y;
        // Yielded lug faces cut the supporting bank. Move that real volume
        // into the existing tread/side-flow path, not the floor of the rut.
        // If the basal shear also yields here, only the larger swept volume
        // is used below: these are overlapping portions of the same soil.
        const double snow=SoilPatch::ActiveHistory(after).snowFraction;
        const double faceCut=std::min(movable,lug.faceAreaM2*lug.plasticM/(cellM*cellM));
        // Pressure-driven indentation is distinct from tread shear.
        // Only previous load-set displacement supports it; an eroded hole by itself is not consolidated soil.
        if(response.rootedSupport&&after.rooted){weightedSinkage+=response.sinkageM*load;continue;}
        const double indentation=soil.bearingSetM;
        const double remaining=std::max(0.,response.sinkageM-indentation);
        const double rate=std::sqrt(9.81*remaining);
        // Keep the unmodified shallow split through the lug depth.
        const double depth=std::max(punch,std::min({remaining,rate*dt,movable})*share);
        if(depth>0.){
            const Tangent2 source{(double(key.x)+.5)*cellM,(double(key.y)+.5)*cellM};
            const double across=(source.x-center.x)*side.x+(source.y-center.y)*side.y;
            const auto shift=[&](double sign){
                const double delta=sign*(widthM*.5+cellM)-across;
                return patch.Key({source.x+delta*side.x,source.y+delta*side.y});
            };
            const double right=std::clamp(.5+across/widthM,0.,1.);
            const double engaged=indentation+depth;
            const double deep=std::max(0.,engaged-mobilizedDepthM);
            wheel.bankDepthM+=deep*area/(lengthM*widthM);
            const double fraction=deep/engaged;
            const double compact=after.looseM>0.&&after.looseHistory.snowFraction>0.?
                patch.CompactSnow(key,after,depth*fraction*after.looseHistory.snowFraction):0.;
            const double displaced=depth-compact;
            result.snowCrushedM3+=compact*cellM*cellM;
            result.snowSweptM3+=snow*displaced*cellM*cellM;
            // Dynamic head versus gravitational head. No speed switch.
            const double directed=displaced*fraction*speed2/(speed2+9.81*engaged);
            const double diffuse=displaced-directed;
            const double front=directed*frontShare;
            const double flank=directed-front;
            if(front>0.){
                const double along=(source.x-center.x)*forward.x+(source.y-center.y)*forward.y;
                const double delta=std::copysign(lengthM*.5+cellM,axial)-along;
                const auto to=patch.Key({source.x+delta*forward.x,source.y+delta*forward.y});
                bearingMoves.push_back({key,to,front,true});
            }
            bearingMoves.push_back({key,shift(1.),diffuse*right+(lateral>0.?flank:0.),true});
            bearingMoves.push_back({key,shift(-1.),diffuse*(1.-right)+(lateral<0.?flank:0.),true});
            result.bearingVolumeM3+=depth*cellM*cellM;
        }
        // Report only the remaining penetration below the modified ground;
        // the existing depression is already in the chassis ground height.
        weightedSinkage+=remaining*load;
        if(response.plasticSlipM<=0.&&faceCut<=0.)continue;
        // A reduced swept-volume estimate: depth times transverse contact
        // width times plastic slip. Move it in the direction of shear exerted
        // by the tread, beyond the loaded footprint; never create volume.
        const double mag=std::hypot(response.wheelForceN.x,response.wheelForceN.y);
        if(mag<=0.&&faceCut<=0.)continue;
        const double sign=std::copysign(1.,supportSlope);
        const Tangent2 dir=mag>0.?Tangent2{-response.wheelForceN.x/mag,-response.wheelForceN.y/mag}:
            Tangent2{-forward.x*sign,-forward.y*sign};
        const double reach=.5*(lengthM*std::abs(dir.x*forward.x+dir.y*forward.y)
                              +widthM*std::abs(dir.x*side.x+dir.y*side.y))+cellM;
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
        if(faceCut>shearDepth){
            // The lip material escapes sideways along the tread. Split by
            // lateral position, as for the existing normal bearing flow.
            const double across=(source.x-center.x)*side.x+(source.y-center.y)*side.y;
            const double right=std::clamp(.5+across/widthM,0.,1.);
            for(double s:{-1.,1.}){
                const double depth=faceCut*(s>0.?right:1.-right);
                const double offset=s*(widthM*.5+cellM)-across;
                const Tangent2 out{source.x+side.x*offset,source.y+side.y*offset};
                const auto to=patch.Key(out);
                if(to==key||depth<=0.)continue;
                result.snowSweptM3+=snow*depth*cellM*cellM;
                moves.push_back({key,to,depth});result.plasticVolumeM3+=depth*cellM*cellM;
                exitSum.x+=out.x*depth;exitSum.y+=out.y*depth;
                weightedStrength+=response.shearStrengthPa*depth;
            }
        }else if(dest!=key && shearDepth>0.){
            result.snowSweptM3+=snow*shearDepth*cellM*cellM;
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
