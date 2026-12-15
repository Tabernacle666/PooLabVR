#pragma once
#include "SoilWheel.h"
#include <array>
#include <numbers>

namespace OASIS::VehicleLab {

// The existing chassis/rig wheel locations, with initial (unmeasured) loaded
// inertia, footprint and weight distribution. These are tuning inputs, not
// constants of the soil law. The rear wheels share one angular velocity.
struct AtcSoilSetup {
    double massKg{266.}, gravity{9.81}, wheelRadiusM{.3175};
    double frontOffsetM{.6085}, rearOffsetM{-.6285}, rearTrackM{.84};
    double frontLoadFraction{.30}, frontInertia{.9}, rearInertia{2.4}, yawInertia{95.};
    double frontLengthM{.20}, frontWidthM{.22}, rearLengthM{.20}, rearWidthM{.26};
    double treadShearDepthM{.02}, firmFriction{.85}, firmStiffnessNPerM{80000.};
    double centerOfMassHeightM{.65};
};
struct AtcSoilMotion {
    double x{}, z{}, yaw{}, forwardMps{}, lateralMps{}, yawRate{};
    double rearOmega{}, frontOmega{};
};

class AtcSoilDrive {
    Matter::SoilPatch& patch_;
    Matter::SoilMaterial material_;
    double originX_, originZ_;
    Matter::SoilMobility* mobility_{};
    std::array<Matter::SoilWheelState,3> wheel_{};
    std::array<Matter::Tangent2,3> firmElastic_{};
    double forwardAccel_{},lateralAccel_{};
    struct Footprint { Matter::Tangent2 offset; double heading, length, width, normal; };
    std::array<Footprint,3> Footprints(double yaw,double steer) const {
        const auto& s=setup;
        const double heading=std::numbers::pi/2.-yaw;
        const auto offset=[&](double fore,double side){
            return Matter::Tangent2{std::sin(yaw)*fore+std::cos(yaw)*side,
                                     std::cos(yaw)*fore-std::sin(yaw)*side};
        };
        const double weight=s.massKg*s.gravity;
        const double front=std::clamp(weight*s.frontLoadFraction-
            s.massKg*forwardAccel_*s.centerOfMassHeightM/(s.frontOffsetM-s.rearOffsetM),0.,weight);
        const double rear=weight-front;
        const double lateralTransfer=std::clamp(s.massKg*lateralAccel_*s.centerOfMassHeightM/s.rearTrackM,-rear*.5,rear*.5);
        return {{{offset(s.frontOffsetM,0.),heading-steer,s.frontLengthM,s.frontWidthM,front},
                 {offset(s.rearOffsetM,-s.rearTrackM*.5),heading,s.rearLengthM,s.rearWidthM,rear*.5+lateralTransfer},
                 {offset(s.rearOffsetM,s.rearTrackM*.5),heading,s.rearLengthM,s.rearWidthM,rear*.5-lateralTransfer}}};
    }
    Matter::Tangent2 Center(const AtcSoilMotion& m,const Footprint& f) const {
        return {m.x-originX_+f.offset.x,m.z-originZ_+f.offset.y};
    }
    static double Brake(double omega,double torque,double inertia,double dt){
        return std::copysign(std::max(0.,std::abs(omega)-torque*dt/inertia),omega);
    }
public:
    AtcSoilSetup setup{};
    std::array<double,3> sinkageM{},normalLoadN{},shearVolumeM3{},bearingVolumeM3{};
    AtcSoilDrive(Matter::SoilPatch& p,Matter::SoilMaterial m,double originX,double originZ)
        :patch_(p),material_(m),originX_(originX),originZ_(originZ){}

    void BindMobility(Matter::SoilMobility& m){mobility_=&m;}

    bool Touches(const AtcSoilMotion& m,double steer) const {
        const double cell=patch_.CellSize();
        for(const auto& f:Footprints(m.yaw,steer)){
            const auto c=Center(m,f);
            const double fx=std::cos(f.heading),fy=std::sin(f.heading);
            const int nx=std::max(1,int(std::ceil(2.*f.length/cell)));
            const int ny=std::max(1,int(std::ceil(2.*f.width/cell)));
            for(int i=0;i<nx;++i)for(int j=0;j<ny;++j){
                const double u=f.length*((i+.5)/nx-.5),v=f.width*((j+.5)/ny-.5);
                if(patch_.Read(patch_.Key({c.x+fx*u-fy*v,c.y+fy*u+fx*v})).thicknessM>0.)return true;
            }
        }
        return false;
    }
    void ClearContacts(){for(auto& w:wheel_)w.contacts.clear();firmElastic_={};sinkageM={};normalLoadN={};shearVolumeM3={};bearingVolumeM3={};forwardAccel_=lateralAccel_=0.;}

    // Resolve tire forces from wheel/chassis relative velocities, then apply
    // equal and opposite reaction torque to the appropriate axle. Chassis
    // yaw follows the force moments instead of an imposed steering rotation.
    // Caller supplies engine-coupled rearOmega before this contact step.
    void Resolve(AtcSoilMotion& m,double steer,double frontBrake,double rearBrake,double dt){
        const auto& s=setup;
        const double sinY=std::sin(m.yaw),cosY=std::cos(m.yaw);
        double vx=sinY*m.forwardMps+cosY*m.lateralMps;
        double vz=cosY*m.forwardMps-sinY*m.lateralMps;
        double fx=0.,fz=0.,moment=0.,rearTorque=0.,frontTorque=0.,rolling=38.+.58*(vx*vx+vz*vz);
        const double initialVx=vx,initialVz=vz;
        const auto footprints=Footprints(m.yaw,steer);
        const Matter::SoilSurface surface(patch_,1);
        for(unsigned i=0;i<footprints.size();++i){
            const auto& f=footprints[i];
            const double wx=vx+m.yawRate*f.offset.y,wz=vz-m.yawRate*f.offset.x;
            const double dx=std::cos(f.heading),dz=std::sin(f.heading);
            const double omega=i==0?m.frontOmega:m.rearOmega;
            const double peripheral=omega*s.wheelRadiusM;
            const auto center=Center(m,f);
            const auto soil=patch_.Read(patch_.Key(center));
            const auto bearing=Matter::SolveSoilBearing(material_,soil.history,f.normal,s.wheelRadiusM,f.width,f.length);
            const double contactLength=bearing.contactLengthM>0.?bearing.contactLengthM:f.length;
            auto r=Matter::StepSoilWheel(patch_,material_,wheel_[i],center,f.heading,
                contactLength,f.width,s.treadShearDepthM,f.normal,{wx,wz},peripheral,dt,mobility_);
            sinkageM[i]=r.sinkageM;normalLoadN[i]=f.normal;
            shearVolumeM3[i]=r.plasticVolumeM3;bearingVolumeM3[i]=r.bearingVolumeM3;
            // On a mixed footprint, the uncovered part still has ordinary
            // firm-tire traction; this is used only by the soft-contact path.
            const double firm=std::max(0.,f.normal-r.mudLoadN);
            const double sx=wx-dx*peripheral,sz=wz-dz*peripheral;
            // A locked tire on firm ground supports static traction after
            // elastic tread deformation. Only excess impulse produces slip;
            // a viscous drag law would require continuous chassis creep.
            auto& bristle=firmElastic_[i];
            if(firm>0.){
                bristle.x+=sx*dt;bristle.y+=sz*dt;
                const double stiffness=s.firmStiffnessNPerM*firm/std::max(1.,f.normal);
                const double displacement=std::hypot(bristle.x,bristle.y);
                const double limit=firm*s.firmFriction/stiffness;
                if(displacement>limit){bristle.x*=limit/displacement;bristle.y*=limit/displacement;}
                r.forceN.x-=stiffness*bristle.x;r.forceN.y-=stiffness*bristle.y;
            }else bristle={};
            // Support reaction on a rut wall or pile follows its local
            // gradient across the footprint. It can oppose or assist motion.
            const double halfLength=contactLength*.5,halfWidth=f.width*.5;
            const auto elevation=[&](double fore,double side){return surface.Height({center.x+dx*fore-dz*side,center.y+dz*fore+dx*side});};
            const double gradLong=(elevation(halfLength,0.)-elevation(-halfLength,0.))/contactLength;
            const double gradSide=(elevation(0.,halfWidth)-elevation(0.,-halfWidth))/f.width;
            const double slopeScale=f.normal/std::sqrt(1.+gradLong*gradLong+gradSide*gradSide);
            const double supportX=-slopeScale*(dx*gradLong-dz*gradSide),supportZ=-slopeScale*(dz*gradLong+dx*gradSide);
            fx+=r.forceN.x+supportX;fz+=r.forceN.y+supportZ;
            moment+=f.offset.y*(r.forceN.x+supportX)-f.offset.x*(r.forceN.y+supportZ);
            const double torque=-(r.forceN.x*dx+r.forceN.y*dz)*s.wheelRadiusM;
            if(i==0)frontTorque+=torque;else rearTorque+=torque;
            // Compaction work on entry to the footprint, N*z/(n+1),
            // distributed over the contact length, rather than an arbitrary
            // drag proportional to the full wheel penetration.
            rolling+=r.mudLoadN*r.sinkageM/((material_.bearingExponent+1.)*contactLength);
        }
        m.frontOmega=Brake(m.frontOmega+frontTorque*dt/s.frontInertia,
                           frontBrake*1400.*s.wheelRadiusM,s.frontInertia,dt);
        m.rearOmega=Brake(m.rearOmega+rearTorque*dt/s.rearInertia,
                          rearBrake*850.*s.wheelRadiusM,s.rearInertia,dt);
        vx+=fx*dt/s.massKg;vz+=fz*dt/s.massKg;
        const double speed=std::hypot(vx,vz);
        if(speed>0.){
            const double factor=std::max(0.,1.-rolling*dt/(s.massKg*speed));
            vx*=factor;vz*=factor;
        }
        const double blend=1.-std::exp(-dt/.12);
        forwardAccel_+=blend*((sinY*(vx-initialVx)+cosY*(vz-initialVz))/dt-forwardAccel_);
        lateralAccel_+=blend*((cosY*(vx-initialVx)-sinY*(vz-initialVz))/dt-lateralAccel_);
        m.yawRate+=moment*dt/s.yawInertia;
        m.x+=vx*dt;m.z+=vz*dt;
        m.yaw=std::remainder(m.yaw+m.yawRate*dt,2.*std::numbers::pi);
        m.forwardMps=vx*std::sin(m.yaw)+vz*std::cos(m.yaw);
        m.lateralMps=vx*std::cos(m.yaw)-vz*std::sin(m.yaw);
    }
};

} // namespace OASIS::VehicleLab
