#pragma once
#include "SoilWheel.h"
#include "SnowContact.h"
#include "FourTraxPrint.h"
#include "SoilWheelSupport.h"
#include <array>
#include <numbers>
#include <optional>

namespace OASIS::VehicleLab {

// The existing chassis/rig wheel locations, with initial (unmeasured) loaded
// inertia, footprint and weight distribution. These are tuning inputs, not
// constants of the soil law. The stock rear axle is locked.
struct AtcSoilSetup {
    double massKg{266.}, gravity{9.81}, wheelRadiusM{.3175};
    double frontOffsetM{.6085}, rearOffsetM{-.6285}, rearTrackM{.84};
    double frontLoadFraction{.30}, frontInertia{.9}, rearInertia{2.4}, yawInertia{95.};
    double frontLengthM{.20}, frontWidthM{.22}, rearLengthM{.20}, rearWidthM{.26};
    double treadPitchM{.10}; // estimated circumferential cavity pitch, pending asset measurement
    double treadShearDepthM{.02}, firmFriction{.85}, firmStiffnessNPerM{80000.};
    double centerOfMassHeightM{.65};
    // Effective radial tire compliance and damping, preliminary estimates.
    double radialStiffnessNPerM{50000.},radialDampingNsPerM{900.};
    double pitchInertia{95.},rollInertia{55.};
    // 1985 ATC250ES nominal minimum ground clearance: 165 mm.
    // https://atvmanual.com/honda/atc250es/1985-specs
    // Until the
    // actual differential mesh is measured, a rear-centre skid contact
    // approximates the lowest part; dimensions and compliance are estimates.
    double undersideClearanceM{.165},undersideLengthM{.24},undersideWidthM{.18};
    // Fourth footprint is opt-in; legacy ATC indices 0,1,2 remain unchanged.
    bool fourWheel{};
    double frontRadiusM{.2921},frontTrackM{.84};
    double undersideStiffnessNPerM{100000.},undersideDampingNsPerM{1600.};
};
struct AtcSoilMotion {
    double x{}, z{}, yaw{}, forwardMps{}, lateralMps{}, yawRate{};
    double rearOmega{}, frontOmega{};
};

class AtcSoilDrive {
    // A rigid road needs only its sampled tangent plane. No terrain cells,
    // wheel profile searches, tread transport or deformation on that path.
    Matter::SoilPatch* patch_{};
    struct RoadPlane {
        double height{},gx{},gz{},waterDepth{};
        double Height(Matter::Tangent2 offset)const{return height+offset.x*gx+offset.y*gz;}
    } road_;
    Matter::SoilMaterial material_{};
    double originX_{},originZ_{},datum_{};
    Matter::SoilMobility* mobility_{};
    const void* groundContext_{};
    bool reliefBackground_{};
    double(*groundHeight_)(const void*,double,double,double){};
    using CavityQuery=bool(*)(const void*,Matter::Tangent2,double,double&,double&);
    CavityQuery cavity_{};
    bool InsideCut(Matter::Tangent2 p,double& floor,double& roof)const{
        return cavity_&&supported_&&cavity_(groundContext_,p,BodyWorldHeight()+setup.centerOfMassHeightM,floor,roof);
    }
    bool InsideCut(Matter::Tangent2 p)const{
        double floor,roof;return InsideCut(p,floor,roof);
    }
    static double Background(const void* context,Matter::Tangent2 p){
        const auto& d=*static_cast<const AtcSoilDrive*>(context);
        double floor,roof;
        if(d.InsideCut(p,floor,roof)){
            // SoilSurface adds the exterior relief after its background.
            return floor-d.datum_-Matter::SoilSurface(*d.patch_,1).Height(p);
        }
        if(!d.reliefBackground_&&d.patch_->FlatReceptionBase(d.patch_->Key(p)))return 0.;
        return d.groundHeight_?d.groundHeight_(d.groundContext_,d.originX_+p.x,d.originZ_+p.y,d.datum_)-d.datum_:0.;
    }
    std::array<Matter::SoilWheelState,4> wheel_{};
    std::array<std::uint64_t,4> treadId_{};
    std::array<double,4> treadPhase_{};
    std::array<Matter::Tangent2,4> firmElastic_{};
    Matter::SoilWheelState underside_{};
    bool supported_{};
    double heave_{},heaveRate_{},pitch_{},pitchRate_{},roll_{},rollRate_{};
    double CgFore()const{return setup.rearOffsetM+(setup.frontOffsetM-setup.rearOffsetM)*setup.frontLoadFraction;}
    unsigned WheelCount()const{return setup.fourWheel?4u:3u;}
    bool Front(unsigned i)const{return i==0||i==3;}
    double Radius(unsigned i)const{return setup.fourWheel&&Front(i)?setup.frontRadiusM:setup.wheelRadiusM;}
    double Side(unsigned i)const{return Front(i)?(setup.fourWheel?(i==0?-.5:.5)*setup.frontTrackM:0.):(i==1?-.5:.5)*setup.rearTrackM;}
    struct Footprint { Matter::Tangent2 offset; double heading, length, width, normal; };
    std::array<Footprint,4> Footprints(double yaw,double steer) const {
        const auto& s=setup;
        const double heading=std::numbers::pi/2.-yaw;
        const auto offset=[&](double fore,double side){
            const double f=fore+s.centerOfMassHeightM*pitch_,r=side+s.centerOfMassHeightM*roll_;
            return Matter::Tangent2{std::sin(yaw)*f+std::cos(yaw)*r,
                                     std::cos(yaw)*f-std::sin(yaw)*r};
        };
        const double weight=s.massKg*s.gravity;
        const double front=weight*s.frontLoadFraction,rear=weight-front;
        const double tangent=std::tan(steer),wheelbase=s.frontOffsetM-s.rearOffsetM;
        const auto frontHeading=[&](unsigned i){return heading-(s.fourWheel?
            std::atan2(tangent,1.-Side(i)/wheelbase*tangent):steer);};
        return {{{offset(s.frontOffsetM,Side(0)),frontHeading(0),s.frontLengthM,s.frontWidthM,front/(s.fourWheel?2.:1.)},
                 {offset(s.rearOffsetM,-s.rearTrackM*.5),heading,s.rearLengthM,s.rearWidthM,rear*.5},
                 {offset(s.rearOffsetM,s.rearTrackM*.5),heading,s.rearLengthM,s.rearWidthM,rear*.5},
                 {offset(s.frontOffsetM,Side(3)),frontHeading(3),s.frontLengthM,s.frontWidthM,front*.5}}};
    }
    Matter::Tangent2 Center(const AtcSoilMotion& m,const Footprint& f) const {
        return {m.x-originX_+f.offset.x,m.z-originZ_+f.offset.y};
    }
    // Tire/skid compliance in series with the pressure-dependent soil
    // bearing law. Solve penetration directly; no lagged normal-load feedback.
    double NormalLoad(Matter::SoilCellKey key,double compression,double rate,
        double stiffness,double damping,double radius,double width,double length)const{
        double target=compression+damping/stiffness*rate;
        if(compression<=0.||target<=0.)return 0.;
        if(!patch_||(cavity_&&InsideCut({(key.x+.5)*patch_->CellSize(),(key.y+.5)*patch_->CellSize()})))return stiffness*target;
        const auto soil=patch_->Read(key);
        if(Matter::SoilPatch::PackedGravel(soil)||Matter::SoilPatch::PackedSnow(soil))return stiffness*target;
        const bool root=patch_->RootSupports(soil);
        const auto material=patch_->BearingMaterial(soil,material_);
        const double indent=root?soil.coverCompressionM:soil.bearingSetM;
        const double depth=root?soil.coverM:indent+Matter::SoilPatch::ActiveDepth(soil);
        if(depth<=indent)return stiffness*target;
        const double a=std::exp(-Matter::SoilPatch::ActiveHistory(soil).plasticTravelM/material.remouldingLengthM);
        const double modulus=std::lerp(material.remouldedBearingPa,material.intactBearingPa,a);
        const auto force=[&](double z){
            const double q=std::min(z,radius);
            const double chord=radius>0.?std::max(length,2.*std::sqrt(std::max(0.,q*(2.*radius-q)))):length;
            return modulus*(material.bearingExponent==1.?z:std::pow(z,material.bearingExponent))*chord*width;
        };
        const double preload=force(indent);
        const double snow=Matter::SoilPatch::ActiveHistory(soil).snowFraction;
        const double bottom=force(depth)/stiffness;
        if(setup.fourWheel&&radius>0.&&snow>0.&&rate!=0.){
            // In series the tyre and yielding bed transmit only
            // kBed/(kTyre+kBed) of both spring and damper increments.
            // Preserve the suspension damping ratio (c/sqrt(k)) over
            // the compliant part of travel. No force when separated.
            // Estimate dF/dz at the trial depth, including the changing
            // chord. All current snow recipes have a linear pressure law.
            const double z=std::min(depth,indent+target);
            const double q=std::min(z,radius);
            const double chord=2.*std::sqrt(q*(2.*radius-q));
            const double slope=chord>length?4.*(radius-q)/chord:0.;
            const double k=modulus*width*(std::max(chord,length)+z*slope);
            const double begin=preload/stiffness,end=(depth-indent)+bottom;
            const double yielding=std::clamp(target,begin,end)-std::clamp(compression,begin,end);
            target+=snow*yielding*(std::sqrt(1.+stiffness/k)-1.);
            if(target<=0.)return 0.;
        }
        if(preload>=stiffness*target)return stiffness*target;
        if(bottom+depth-indent<=target)
            return stiffness*(target-depth+indent);
        double lo=indent,hi=std::min(depth,indent+target);
        for(int j=0;j<22;++j){
            const double z=(lo+hi)*.5;
            if(force(z)/stiffness+z-indent<target)lo=z;else hi=z;
        }
        return force((lo+hi)*.5);
    }
    static double Brake(double omega,double torque,double inertia,double dt){
        return std::copysign(std::max(0.,std::abs(omega)-torque*dt/inertia),omega);
    }
public:
    AtcSoilSetup setup{};
    FourTraxPrint tirePrint;
    // The carrier holds mean wheel speed. The other degree of freedom
    // receives only the difference of contact torques (equal drive torque).
    bool openDifferential{};
    double differentialOmega{}, resistanceN{}, gradeN{};
    double RearOffset(unsigned i)const{return i==1?-differentialOmega:differentialOmega;}
    struct WetContact {Matter::Tangent2 point;double speed,depth;};
    std::array<WetContact,4> wetContacts{};
    double wakeClock{};
    SnowWheels snowAudio{},snowSpray{};
    std::array<double,4> sinkageM{},normalLoadN{},shearVolumeM3{},bearingVolumeM3{};
    explicit AtcSoilDrive(AtcSoilSetup s):setup(s){}
    void SetRoadPlane(double height,double pitch,double roll,double yaw,double waterDepth){
        const double fore=-std::tan(pitch),side=std::tan(roll);
        const double sn=std::sin(yaw),cs=std::cos(yaw);
        road_={height,sn*fore+cs*side,cs*fore-sn*side,waterDepth};
    }
    AtcSoilDrive(Matter::SoilPatch& p,Matter::SoilMaterial m,double originX,double originZ,double datum=0.)
        :patch_(&p),material_(m),originX_(originX),originZ_(originZ),datum_(datum){}

    void BindMobility(Matter::SoilMobility& m){
        if(!patch_||mobility_==&m)return;
        mobility_=&m;for(auto& id:treadId_)id=m.RegisterWheel();
        if(groundHeight_&&(reliefBackground_||!patch_->LocalReception()))m.SetBackground(this,&Background);
    }
    void ReleaseTreads(){
        if(mobility_)for(unsigned i=0;i<WheelCount();++i)mobility_->ReleaseWheel(treadId_[i]);
    }
    Matter::MudVec MudWorldOrigin()const{return {originX_,datum_,originZ_};}
    void SetMudImpactQuery(const void* context,Matter::MudImpactQuery query){
        if(mobility_)mobility_->SetImpactQuery(context,query);
    }
    void SetCavityQuery(CavityQuery query){cavity_=query;}
    void SetGroundQuery(const void* context,double(*height)(const void*,double,double,double),bool relief=false){
        groundContext_=context;groundHeight_=height;reliefBackground_=relief;
        if(mobility_)mobility_->SetBackground(height&&(reliefBackground_||!patch_->LocalReception())?this:nullptr,
            height&&(reliefBackground_||!patch_->LocalReception())?&Background:nullptr);
    }
    void AdvanceTread(const AtcSoilMotion& m,double steer,double frontDelta,double rearDelta,double treadTick=0.){
        for(unsigned i=0;i<WheelCount();++i)
            treadPhase_[i]=std::remainder(treadPhase_[i]+(Front(i)?frontDelta:rearDelta+RearOffset(i)*treadTick),2.*std::numbers::pi);
        if(!mobility_)return;
        const auto footprints=Footprints(m.yaw,steer);
        const auto& s=setup;
        for(unsigned i=0;i<WheelCount();++i){
            const auto& f=footprints[i];
            const double fore=(Front(i)?s.frontOffsetM:s.rearOffsetM)-CgFore();
            const double side=Side(i);
            const double sn=std::sin(m.yaw),cs=std::cos(m.yaw);
            mobility_->AdvanceTread({treadId_[i],Center(m,f),
                {sn*m.forwardMps+cs*m.lateralMps+m.yawRate*f.offset.y+s.centerOfMassHeightM*(sn*pitchRate_+cs*rollRate_),
                 cs*m.forwardMps-sn*m.lateralMps-m.yawRate*f.offset.x+s.centerOfMassHeightM*(cs*pitchRate_-sn*rollRate_)},
                heave_+fore*pitch_+side*roll_+Radius(i),heaveRate_+fore*pitchRate_+side*rollRate_,
                f.heading,Radius(i),f.width,s.treadShearDepthM,s.treadPitchM,treadPhase_[i],Front(i)?m.frontOmega:m.rearOmega+RearOffset(i),0.});
        }
    }

    bool Touches(const AtcSoilMotion& m,double steer) const {
        if(!patch_)return false;
        const double cell=patch_->CellSize();
        const auto footprints=Footprints(m.yaw,steer);
        for(unsigned i=0;i<WheelCount();++i){const auto& f=footprints[i];
            const auto c=Center(m,f);
            const double fx=std::cos(f.heading),fy=std::sin(f.heading);
            const double reach=std::max(f.length,2.*Radius(i));
            const int nx=std::max(1,int(std::ceil(2.*reach/cell)));
            const int ny=std::max(1,int(std::ceil(2.*f.width/cell)));
            for(int i=0;i<nx;++i)for(int j=0;j<ny;++j){
                const double u=reach*((i+.5)/nx-.5),v=f.width*((j+.5)/ny-.5);
                if(patch_->ContainsEditedOrInitial(patch_->Key({c.x+fx*u-fy*v,c.y+fy*u+fx*v})))return true;
            }
        }
        // The central housing may still touch a remnant or ridge when all
        // three wheel footprints have crossed the edge of the material.
        const double fore=setup.rearOffsetM+(setup.centerOfMassHeightM-setup.undersideClearanceM)*pitch_;
        const double side=(setup.centerOfMassHeightM-setup.undersideClearanceM)*roll_;
        return patch_->ContainsEditedOrInitial(patch_->Key({m.x-originX_+std::sin(m.yaw)*fore+std::cos(m.yaw)*side,
            m.z-originZ_+std::cos(m.yaw)*fore-std::sin(m.yaw)*side}));
    }
    // The rigid lip sweeps cell centres, rather than leaking a fractional
    // parcel forward every tick. A bank is picked up again on the next row.
    // The material above the 438 mm blade can spill over; mobility handles
    // the sides and repose. A free winch hinge floats on unexcavatable ground.
    double plowFloatM{};
    double PlowSweep(const AtcSoilMotion& m,double edgeFore,double edgeHeight,double width,double dt,bool transfer=true){
        if(!patch_||width<=0.||dt<=0.)return 0.;
        const double cell=patch_->CellSize(),travel=std::max(0.,m.forwardMps*dt);
        const double sn=std::sin(m.yaw),cs=std::cos(m.yaw);
        const auto offset=BodyOffset(m.yaw);
        const Matter::Tangent2 edge{m.x-originX_+offset.x+sn*edgeFore,m.z-originZ_+offset.y+cs*edgeFore};
        const auto base=[&](Matter::Tangent2 p){return groundHeight_?Background(this,p):0.;};
        const auto cutAt=[&](Matter::SoilCellKey k,Matter::Tangent2 p,double side,double lift){
            const auto soil=patch_->Read(k);
            const double movable=Matter::SoilPatch::PackedGravel(soil)?0.:Matter::SoilPatch::Movable(soil);
            const double surface=base(p)+patch_->SurfaceDelta(k);
            const double lip=BodyHeight()+edgeHeight+edgeFore*pitch_+side*roll_;
            return std::pair{std::min(movable,std::clamp(surface-lip-lift,0.,.438)),surface-movable-lip};
        };
        const int count=std::max(1,int(std::ceil(2.*width/cell)));
        plowFloatM=0.;
        for(int j=0;j<count;++j){
            const double side=width*((j+.5)/count-.5);
            const Matter::Tangent2 p{edge.x+cs*side,edge.y-sn*side};
            const auto k=patch_->Key(p);
            if(patch_->InMatterDomain(k))plowFloatM=std::max(plowFloatM,cutAt(k,p,side,0.).second);
        }
        double force=0.;
        for(int j=0;j<count;++j){
            const double side=width*((j+.5)/count-.5);
            const Matter::Tangent2 p{edge.x+cs*side,edge.y-sn*side};
            const auto k=patch_->Key(p);
            if(!patch_->InMatterDomain(k))continue;
            const double cut=cutAt(k,p,side,plowFloatM).first;
            if(cut<=0.)continue;
            const auto mat=patch_->BearingMaterial(patch_->Read(k),material_);
            force+=(mat.residualCohesionPa+mat.bulkDensityKgM3*9.81*cut*.5)*cut*(width/count);
        }
        if(!transfer||travel<=0.)return std::min(force,9000.);
        // Small swept slabs ensure that a receiving column is always beyond
        // the current slab, even with diagonal motion or a long physics step.
        const int steps=std::max(1,int(std::ceil(travel/(cell*.45))));
        for(int i=0;i<steps;++i){
            const double start=travel*i/steps,end=travel*(i+1)/steps;
            const double extentX=std::abs(cs)*width*.5,extentZ=std::abs(sn)*width*.5;
            const auto low=patch_->Key({edge.x+std::min(sn*start,sn*end)-extentX,edge.y+std::min(cs*start,cs*end)-extentZ});
            const auto high=patch_->Key({edge.x+std::max(sn*start,sn*end)+extentX,edge.y+std::max(cs*start,cs*end)+extentZ});
            std::vector<Matter::SoilTransfer> moves;
            std::map<Matter::SoilCellKey,double> incoming;
            for(auto z=low.y;z<=high.y;++z)for(auto x=low.x;x<=high.x;++x){
                const Matter::SoilCellKey k{x,z};
                if(!patch_->InMatterDomain(k))continue;
                const Matter::Tangent2 p{(x+.5)*cell,(z+.5)*cell};
                const double dx=p.x-edge.x,dz=p.y-edge.y,along=dx*sn+dz*cs,side=dx*cs-dz*sn;
                if(along<start||along>=end||side<-.5*width||side>=.5*width)continue;
                const double cut=cutAt(k,p,side,plowFloatM).first;
                if(cut<=0.)continue;
                // Fill a wedge in front, not an infinitely tall one-cell
                // stack. Once a cell reaches the lip's usable height, the
                // next row receives the overflow (up to 1.6 m ahead).
                double remaining=cut;
                const double lip=BodyHeight()+edgeHeight+edgeFore*pitch_+side*roll_+plowFloatM;
                Matter::SoilCellKey last=k;
                for(int row=1;row<=16&&remaining>1.e-9;++row){
                    const Matter::Tangent2 target{p.x+sn*cell*row,p.y+cs*cell*row};
                    const auto dest=patch_->Key(target);
                    if(dest==last||!patch_->InMatterDomain(dest))continue;
                    last=dest;
                    const double height=base(target)+patch_->SurfaceDelta(dest);
                    const double capacity=std::max(0.,lip+.42-height-incoming[dest]);
                    const double amount=std::min(remaining,capacity);
                    if(amount>0.){moves.push_back({k,dest,amount});incoming[dest]+=amount;remaining-=amount;}
                }
                // A full wedge can spill out past the nearer end of the
                // blade. Do not create or discard material at field edges.
                if(remaining>1.e-9){
                    const double spill=std::copysign(width*.5-std::abs(side)+cell,side);
                    const auto dest=patch_->Key({p.x+sn*cell+cs*spill,p.y+cs*cell-sn*spill});
                    if(dest!=k&&patch_->InMatterDomain(dest))moves.push_back({k,dest,remaining});
                }
            }
            if(!moves.empty()){
                if(mobility_)mobility_->Push(moves);else patch_->Transfer(moves);
            }
        }
        return std::min(force,9000.);
    }
    double SuspensionTravel(unsigned i)const{
        if(!supported_||i>=WheelCount())return 0.;
        const double fore=Front(i)?setup.frontOffsetM:setup.rearOffsetM;
        return supportHeightM[i]-BodyHeight()-fore*pitch_-Side(i)*roll_;
    }
    bool HasBodyPose()const{return supported_;}
    double BodyHeight()const{return heave_-CgFore()*pitch_;}
    double BodyWorldHeight()const{return datum_+BodyHeight();}
    Matter::Tangent2 BodyOffset(double yaw)const{return {setup.centerOfMassHeightM*(std::sin(yaw)*pitch_+std::cos(yaw)*roll_),
        setup.centerOfMassHeightM*(std::cos(yaw)*pitch_-std::sin(yaw)*roll_)};}
    double BodyPitch()const{return -std::atan(pitch_);}
    double BodyRoll()const{return std::atan(roll_);}
    double VerticalVelocity()const{return heaveRate_;}
    double VerticalEnergy()const{return .5*setup.massKg*heaveRate_*heaveRate_+
        .5*setup.pitchInertia*pitchRate_*pitchRate_+.5*setup.rollInertia*rollRate_*rollRate_+setup.massKg*setup.gravity*heave_;}
    std::array<double,4> supportHeightM{},supportSlope{},supportForceN{};
    double undersideLoadN{},undersideGapM{};
    void ClearContacts(){differentialOmega=resistanceN=gradeN=0.;wetContacts={};wakeClock=0.;snowAudio={};snowSpray={};tirePrint={};plowFloatM=0.;supported_=false;heave_=heaveRate_=pitch_=pitchRate_=roll_=rollRate_=0.;for(auto& w:wheel_)w.contacts.clear();firmElastic_={};sinkageM={};normalLoadN={};shearVolumeM3={};bearingVolumeM3={};underside_.contacts.clear();supportHeightM={};supportSlope={};supportForceN={};undersideLoadN=undersideGapM=0.;}

    // Only soil contact keys and tread registrations belong to a region.
    // Keep the body in its vertical datum and rotate tire strain into the new axes.
    void ContinueFrom(const AtcSoilDrive& old,double yawChange){
        if(this==&old)return;
        ClearContacts();
        normalLoadN=old.normalLoadN;
        treadPhase_=old.treadPhase_;differentialOmega=old.differentialOmega;
        if(!old.supported_)return;
        supported_=true;
        heave_=old.heave_+old.datum_-datum_;heaveRate_=old.heaveRate_;
        pitch_=old.pitch_;pitchRate_=old.pitchRate_;roll_=old.roll_;rollRate_=old.rollRate_;
        const double sn=std::sin(yawChange),cs=std::cos(yawChange);
        for(unsigned i=0;i<WheelCount();++i){
            const auto b=old.firmElastic_[i];
            firmElastic_[i]={cs*b.x+sn*b.y,cs*b.y-sn*b.x};
            supportHeightM[i]=old.supportHeightM[i]+old.datum_-datum_;
        }
    }

    // Resolve tire forces from wheel/chassis relative velocities, then apply
    // equal and opposite reaction torque to the appropriate axle. Chassis
    // yaw follows the force moments instead of an imposed steering rotation.
    // Caller supplies engine-coupled rearOmega before this contact step.
    void Resolve(AtcSoilMotion& m,double steer,double frontBrake,double rearBrake,double dt,double bladeFore=0.,double bladeHeight=0.,double bladeWidth=0.){
        const auto& s=setup;
        const double sinY=std::sin(m.yaw),cosY=std::cos(m.yaw);
        double vx=sinY*m.forwardMps+cosY*m.lateralMps;
        double vz=cosY*m.forwardMps-sinY*m.lateralMps;
        double splitTorque=0.;
        if(!openDifferential||rearBrake>=1.)differentialOmega=0.;
        if(frontBrake>=1.)m.frontOmega=0.;
        if(rearBrake>=1.)m.rearOmega=0.;
        gradeN=0.;
        double fx=0.,fz=0.,moment=0.,rearTorque=0.,frontTorque=0.,rolling=38.+.58*(vx*vx+vz*vz);
        const auto footprints=Footprints(m.yaw,steer);
        std::optional<Matter::SoilSurface> surface;
        if(patch_)surface.emplace(*patch_,1,this,groundHeight_?&Background:nullptr);
        else rolling+=500.*.84*std::clamp(road_.waterDepth,0.,.79)*(vx*vx+vz*vz);
        std::array<Matter::SoilWheelSupport,4> supports{};
        for(unsigned i=0;i<WheelCount();++i){
            const auto& f=footprints[i];
            if(patch_)supports[i]=Matter::WheelSupport(*surface,Center(m,f),f.heading,Radius(i),f.width,patch_->CellSize());
            else{
                const double dx=std::cos(f.heading),dz=std::sin(f.heading);
                const double along=dx*road_.gx+dz*road_.gz,across=dx*road_.gz-dz*road_.gx;
                const double stretch=std::hypot(1.,along);
                supports[i]={road_.Height(f.offset)+Radius(i)*(stretch-1.),along,across,Radius(i)*along/stretch};
            }

            supportHeightM[i]=supports[i].heightM;supportSlope[i]=supports[i].longitudinalSlope;
        }
        if(!supported_){
            std::array<double,4> rest{};
            for(unsigned i=0;i<WheelCount();++i){
                if(!patch_){rest[i]=supports[i].heightM;continue;}
                const auto& f=footprints[i];const auto hub=Center(m,f);
                const auto key=patch_->Key({hub.x+std::cos(f.heading)*supports[i].contactForeM,
                    hub.y+std::sin(f.heading)*supports[i].contactForeM});const auto c=patch_->Read(key);
                const auto b=Matter::SolveSoilBearing(patch_->BearingMaterial(c,material_),Matter::SoilPatch::ActiveHistory(c),f.normal,Radius(i),f.width,f.length);
                rest[i]=supports[i].heightM-(c.thicknessM>0.&&!Matter::SoilPatch::PackedGravel(c)?std::max(0.,std::min(c.bearingSetM+Matter::SoilPatch::ActiveDepth(c),b.sinkageM)-(patch_->RootSupports(c)?c.coverCompressionM:c.bearingSetM)):0.);
            }
            const double rear=(rest[1]+rest[2])*.5;
            const double front=s.fourWheel?(rest[0]+rest[3])*.5:rest[0];
            heave_=std::lerp(rear,front,s.frontLoadFraction);
            pitch_=(front-rear)/(s.frontOffsetM-s.rearOffsetM);
            roll_=s.fourWheel?.5*((rest[2]-rest[1])/s.rearTrackM+(rest[3]-rest[0])/s.frontTrackM):(rest[2]-rest[1])/s.rearTrackM;
            heaveRate_=pitchRate_=rollRate_=0.;supported_=true;
        }
        double vertical=-s.massKg*s.gravity,pitchMoment=0.,rollMoment=0.;
        for(unsigned i=0;i<WheelCount();++i){
            const auto& f=footprints[i];
            const double wx=vx+m.yawRate*f.offset.y+s.centerOfMassHeightM*(sinY*pitchRate_+cosY*rollRate_);
            const double wz=vz-m.yawRate*f.offset.x+s.centerOfMassHeightM*(cosY*pitchRate_-sinY*rollRate_);
            const double dx=std::cos(f.heading),dz=std::sin(f.heading);
            const double fore=(Front(i)?s.frontOffsetM:s.rearOffsetM)-CgFore();
            const double side=Side(i);
            const auto& support=supports[i];
            const double staticLoad=f.normal;
            const double gx=dx*support.longitudinalSlope-dz*support.lateralSlope;
            const double gz=dz*support.longitudinalSlope+dx*support.lateralSlope;
            const double compression=support.heightM-(heave_+fore*pitch_+side*roll_)+staticLoad/s.radialStiffnessNPerM;
            const double compressionRate=gx*wx+gz*wz-heaveRate_-fore*pitchRate_-side*rollRate_;
            const auto hub=Center(m,f);
            const Matter::Tangent2 center{hub.x+dx*support.contactForeM,hub.y+dz*support.contactForeM};
            const auto key=patch_?patch_->Key(center):Matter::SoilCellKey{};
            const double load=NormalLoad(key,compression,compressionRate,s.radialStiffnessNPerM,
                s.radialDampingNsPerM,Radius(i),f.width,f.length);
            supportForceN[i]=load;
            // Resolve the wheel's surface slip and traction in the tangent
            // plane of the actual supporting profile. Traction on the bank
            // has a vertical component and a corresponding axle reaction.
            const double longNorm=std::hypot(1.,support.longitudinalSlope);
            const double normalNorm=std::sqrt(1.+gx*gx+gz*gz);
            const std::array<double,3> tf{dx/longNorm,support.longitudinalSlope/longNorm,dz/longNorm};
            const std::array<double,3> n{-gx/normalNorm,1./normalNorm,-gz/normalNorm};
            const std::array<double,3> ts{tf[1]*n[2]-tf[2]*n[1],tf[2]*n[0]-tf[0]*n[2],tf[0]*n[1]-tf[1]*n[0]};
            const double wy=heaveRate_+fore*pitchRate_+side*rollRate_;
            const double along=tf[0]*wx+tf[1]*wy+tf[2]*wz,across=ts[0]*wx+ts[1]*wy+ts[2]*wz;
            const Matter::Tangent2 tangentVelocity{dx*along-dz*across,dz*along+dx*across};
            const double normalLoad=load*normalNorm;
            const double omega=Front(i)?m.frontOmega:m.rearOmega+RearOffset(i);
            const double peripheral=omega*Radius(i);
            Matter::SoilWheelResult r{};
            const bool lower=cavity_&&InsideCut(center);
            if(patch_&&!lower){
                const auto soil=patch_->Read(key);
                const bool firmBase=soil.thicknessM<=0.||Matter::SoilPatch::PackedGravel(soil)||Matter::SoilPatch::PackedSnow(soil);
                const auto bearing=firmBase?Matter::SoilBearing{}:Matter::SolveSoilBearing(
                    patch_->BearingMaterial(soil,material_),Matter::SoilPatch::ActiveHistory(soil),normalLoad,Radius(i),f.width,f.length);
                const double contactLength=bearing.contactLengthM>0.?bearing.contactLengthM:f.length;
                const Matter::TreadFrame tread{treadId_[i],hub,{wx,wz},
                    heave_+fore*pitch_+side*roll_+Radius(i),wy,
                    f.heading,Radius(i),f.width,s.treadShearDepthM,s.treadPitchM,treadPhase_[i],omega,support.contactForeM};
                // First loaded tick only. The share of chassis mass carried
                // by this wheel supplies kinetic energy normal to the surface.
                // Neither spinning wheels nor sustained throttle add to it.
                const double down=std::max(0.,std::min(-wy,compressionRate/normalNorm));
                const double landingJm2=normalLoadN[i]==0.&&normalLoad>0.?
                    .5*(staticLoad/s.gravity)*down*down/(contactLength*f.width):0.;
                r=Matter::StepSoilWheel(*patch_,material_,wheel_[i],center,f.heading,
                    contactLength,f.width,s.treadShearDepthM,normalLoad,tangentVelocity,peripheral,dt,mobility_,&tread,support.longitudinalSlope,landingJm2);
                const double snowSpeed=std::max(std::abs(peripheral),std::abs(along));
                const double sign=std::copysign(1.,peripheral!=0.?peripheral:along);
                const SnowContact snow{center,{-dx*sign,-dz*sign},contactLength*f.width,
                    normalLoad,r.snowSweptM3,r.snowCrushedM3,dt,snowSpeed*dt,f.width,Radius(i)};
                snowAudio[i].Add(snow);
                snowSpray[i].Add(snow);
                // The far emitter needs both axle positions even if only
                // the front encountered powder this frame.
                snowSpray[i].point=center;
                tirePrint.Observe(i,center,{dx,dz},treadPhase_[i]+support.contactForeM/Radius(i),
                    Radius(i),contactLength,r.sinkageM,std::abs(along-peripheral)+std::abs(across),
                    std::abs(along),r.mudLoadN>0.);
                // Compaction work per unit of travel.
                rolling+=r.mudLoadN*r.sinkageM/((patch_->BearingMaterial(soil,material_).bearingExponent+1.)*contactLength);
            }
            sinkageM[i]=r.sinkageM;normalLoadN[i]=normalLoad;
            shearVolumeM3[i]=r.plasticVolumeM3;bearingVolumeM3[i]=r.bearingVolumeM3;
            // The same tire law covers dry roads and the firm fraction of a mixed contact.
            const double firm=std::max(0.,normalLoad-r.mudLoadN);
            const double sx=tangentVelocity.x-dx*peripheral,sz=tangentVelocity.y-dz*peripheral;
            // A locked tire on firm ground supports static traction after
            // elastic tread deformation. Only excess impulse produces slip;
            // a viscous drag law would require continuous chassis creep.
            auto& bristle=firmElastic_[i];
            if(firm>0.){
                bristle.x+=sx*dt;bristle.y+=sz*dt;
                const double stiffness=s.firmStiffnessNPerM*firm/std::max(1.,normalLoad);
                const double displacement=std::hypot(bristle.x,bristle.y);
                const double iceLoad=std::clamp(r.slipperyFirmLoadN,0.,firm);
                const double grip=(firm-iceLoad)*s.firmFriction+iceLoad*Matter::SoilPatch::IceBaseFriction;
                const double limit=grip/stiffness;
                if(displacement>limit){bristle.x*=limit/displacement;bristle.y*=limit/displacement;}
                r.forceN.x-=stiffness*bristle.x;r.forceN.y-=stiffness*bristle.y;
            }else bristle={};
            // Unilateral compliant support: equal work on the vertical and
            // horizontal coordinates. A wheel can unload; climbing consumes
            // horizontal kinetic energy through the terrain normal.
            const double supportX=-load*gx,supportZ=-load*gz;
            const double traction=r.forceN.x*dx+r.forceN.y*dz,lateral=-r.forceN.x*dz+r.forceN.y*dx;
            const double totalX=tf[0]*traction+ts[0]*lateral+supportX;
            const double totalZ=tf[2]*traction+ts[2]*lateral+supportZ;
            const double totalY=tf[1]*traction+ts[1]*lateral+load;
            gradeN-=supportX*sinY+supportZ*cosY;
            fx+=totalX;fz+=totalZ;
            moment+=f.offset.y*totalX-f.offset.x*totalZ;
            vertical+=totalY;
            pitchMoment+=fore*totalY+s.centerOfMassHeightM*(sinY*totalX+cosY*totalZ);
            rollMoment+=side*totalY+s.centerOfMassHeightM*(cosY*totalX-sinY*totalZ);
            const double torque=-traction*Radius(i);
            if(Front(i))frontTorque+=torque;else {rearTorque+=torque;splitTorque+=i==1?-torque:torque;}
            wetContacts[i]={};
            const double water=patch_&&!lower?patch_->WaterDepth(key):0.;
            if(water>0.){
                const double immersion=std::clamp(water,0.,2.*Radius(i));
                const double speed=std::hypot(wx,wz);
                if(load>0.)wetContacts[i]={center,std::max(speed,std::abs(peripheral)),water};
                const double drag=.5*1000.*1.1*f.width*immersion*speed;
                fx-=drag*wx;fz-=drag*wz;
                moment+=f.offset.y*(-drag*wx)-f.offset.x*(-drag*wz);
            }
        }
        // A low rear-centre housing can bear on the ridge between the
        // two ruts. The load goes through the same soil law, not an on/off
        // stuck flag. Use a non-rotating contact to oppose relative motion.
        const double fore=s.rearOffsetM-CgFore(),lever=s.centerOfMassHeightM-s.undersideClearanceM;
        const double rearOffset=s.rearOffsetM+lever*pitch_,sideOffset=lever*roll_;
        const Matter::Tangent2 offset{sinY*rearOffset+cosY*sideOffset,cosY*rearOffset-sinY*sideOffset};
        const Matter::Tangent2 c{m.x-originX_+offset.x,m.z-originZ_+offset.y};
        double h=road_.Height(offset),gx=road_.gx,gz=road_.gz;
        if(surface){
            const double eps=patch_->CellSize()*.25;
            h=surface->Height(c);
            gx=(surface->Height({c.x+eps,c.y})-surface->Height({c.x-eps,c.y}))/(2.*eps);
            gz=(surface->Height({c.x,c.y+eps})-surface->Height({c.x,c.y-eps}))/(2.*eps);
        }
        const double wx=vx+m.yawRate*offset.y+lever*(sinY*pitchRate_+cosY*rollRate_);
        const double wz=vz-m.yawRate*offset.x+lever*(cosY*pitchRate_-sinY*rollRate_);
        undersideGapM=heave_+fore*pitch_+s.undersideClearanceM-h;
        undersideLoadN=NormalLoad(patch_?patch_->Key(c):Matter::SoilCellKey{},-undersideGapM,gx*wx+gz*wz-heaveRate_-fore*pitchRate_,
            s.undersideStiffnessNPerM,s.undersideDampingNsPerM,0.,s.undersideWidthM,s.undersideLengthM);
        if(undersideLoadN>0.){
            // The housing displaces material only while actually loaded.
            Matter::SoilWheelResult contact{};
            if(patch_&&!InsideCut(c))
                contact=Matter::StepSoilWheel(*patch_,material_,underside_,c,std::numbers::pi/2.-m.yaw,
                    s.undersideLengthM,s.undersideWidthM,0.,undersideLoadN,{wx,wz},0.,dt,mobility_);
            const double firm=std::max(0.,undersideLoadN-contact.mudLoadN),v=std::hypot(wx,wz);
            if(v>0.){
                const double drag=std::min(.35*firm,s.massKg*v/dt)/v;
                contact.forceN.x-=drag*wx;contact.forceN.y-=drag*wz;
            }
            const double x=contact.forceN.x-undersideLoadN*gx,z=contact.forceN.y-undersideLoadN*gz;
            fx+=x;fz+=z;vertical+=undersideLoadN;
            moment+=offset.y*x-offset.x*z;
            pitchMoment+=fore*undersideLoadN+lever*(sinY*x+cosY*z);
            rollMoment+=lever*(cosY*x-sinY*z);
        }else underside_.contacts.clear();
        m.frontOmega=frontBrake>=1.?0.:Brake(m.frontOmega+frontTorque*dt/s.frontInertia,
                           frontBrake*1400.*Radius(0),s.frontInertia,dt);
        const auto stopRear=[&](double w){return rearBrake>=1.?0.:Brake(w,rearBrake*850.*s.wheelRadiusM,s.rearInertia,dt);};
        const double mean=m.rearOmega+rearTorque*dt/s.rearInertia;
        if(openDifferential){
            const double split=differentialOmega+splitTorque*dt/s.rearInertia;
            const double left=stopRear(mean-split),right=stopRear(mean+split);
            m.rearOmega=(left+right)*.5;
            differentialOmega=(right-left)*.5;
        }else m.rearOmega=stopRear(mean);
        plowFloatM=0.;
        if(bladeWidth>0.&&InsideCut({m.x-originX_,m.z-originZ_}))bladeWidth=0.;
        if(bladeWidth>0.){
            rolling+=PlowSweep(m,bladeFore,bladeHeight,bladeWidth,dt,false);
            // Sliding shoe on the firm substrate, not excavation of asphalt.
            if(plowFloatM>0.)rolling+=80.;
        }
        resistanceN=rolling;
        vx+=fx*dt/s.massKg;vz+=fz*dt/s.massKg;
        // A locked brake can dissipate a stop impulse, never launch the
        // chassis backwards on the next elastic contact sample.
        if(frontBrake>=1.&&rearBrake>=1.){
            const double next=vx*sinY+vz*cosY;
            if(next*m.forwardMps<=0.&&std::abs(gradeN)<=rolling){
                vx-=next*sinY;vz-=next*cosY;
                firmElastic_={};
            }
        }
        const double speed=std::hypot(vx,vz);
        if(speed>0.){
            const double factor=std::max(0.,1.-rolling*dt/(s.massKg*speed));
            vx*=factor;vz*=factor;
        }
        if(bladeWidth>0.){
            auto swept=m;swept.forwardMps=vx*sinY+vz*cosY;
            PlowSweep(swept,bladeFore,bladeHeight,bladeWidth,dt);
        }
        heaveRate_+=vertical*dt/s.massKg;heave_+=heaveRate_*dt;
        pitchRate_+=pitchMoment*dt/s.pitchInertia;pitch_+=pitchRate_*dt;
        rollRate_+=rollMoment*dt/s.rollInertia;roll_+=rollRate_*dt;
        m.yawRate+=moment*dt/s.yawInertia;
        if(!patch_)road_.height+=(road_.gx*vx+road_.gz*vz)*dt;
        if(cavity_){
            // Test wheel hubs and the rider against the finite free space.
            const double level=BodyWorldHeight()+s.centerOfMassHeightM;
            const double head=BodyWorldHeight()+(s.fourWheel?1.38:1.32);
            const auto blocked=[&](Matter::Tangent2 p,double crown){
                double floor,roof;
                const bool inside=InsideCut(p);
                p.x+=vx*dt;p.y+=vz*dt;
                if(InsideCut(p,floor,roof))return roof<crown||floor>level;
                return inside&&groundHeight_(groundContext_,p.x,p.y,datum_)>level;
            };
            bool hit=blocked({m.x-originX_,m.z-originZ_},head);
            for(unsigned i=0;i<WheelCount()&&!hit;++i)
                hit=blocked(Center(m,footprints[i]),BodyWorldHeight()+Radius(i)*2.);
            if(hit){vx=vz=0.;m.yawRate=0.;}
        }
        m.x+=vx*dt;m.z+=vz*dt;
        m.yaw=std::remainder(m.yaw+m.yawRate*dt,2.*std::numbers::pi);
        m.forwardMps=vx*std::sin(m.yaw)+vz*std::cos(m.yaw);
        m.lateralMps=vx*std::cos(m.yaw)-vz*std::sin(m.yaw);
    }
};

} // namespace OASIS::VehicleLab
