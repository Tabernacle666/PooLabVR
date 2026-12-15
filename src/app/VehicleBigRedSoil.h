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
    double treadShearDepthM{.02}, firmFriction{.85}, firmSlipMps{.30};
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
    struct Footprint { Matter::Tangent2 offset; double heading, length, width, normal; };
    std::array<Footprint,3> Footprints(double yaw,double steer) const {
        const auto& s=setup;
        const double heading=std::numbers::pi/2.-yaw;
        const auto offset=[&](double fore,double side){
            return Matter::Tangent2{std::sin(yaw)*fore+std::cos(yaw)*side,
                                     std::cos(yaw)*fore-std::sin(yaw)*side};
        };
        const double front=s.massKg*s.gravity*s.frontLoadFraction;
        const double rear=(s.massKg*s.gravity-front)*.5;
        return {{{offset(s.frontOffsetM,0.),heading-steer,s.frontLengthM,s.frontWidthM,front},
                 {offset(s.rearOffsetM,-s.rearTrackM*.5),heading,s.rearLengthM,s.rearWidthM,rear},
                 {offset(s.rearOffsetM,s.rearTrackM*.5),heading,s.rearLengthM,s.rearWidthM,rear}}};
    }
    Matter::Tangent2 Center(const AtcSoilMotion& m,const Footprint& f) const {
        return {m.x-originX_+f.offset.x,m.z-originZ_+f.offset.y};
    }
    static double Brake(double omega,double torque,double inertia,double dt){
        return std::copysign(std::max(0.,std::abs(omega)-torque*dt/inertia),omega);
    }
public:
    AtcSoilSetup setup{};
    std::array<double,3> sinkageM{};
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
    void ClearContacts(){for(auto& w:wheel_)w.contacts.clear();sinkageM={};}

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
        const auto footprints=Footprints(m.yaw,steer);
        for(unsigned i=0;i<footprints.size();++i){
            const auto& f=footprints[i];
            const double wx=vx+m.yawRate*f.offset.y,wz=vz-m.yawRate*f.offset.x;
            const double dx=std::cos(f.heading),dz=std::sin(f.heading);
            const double omega=i==0?m.frontOmega:m.rearOmega;
            const double peripheral=omega*s.wheelRadiusM;
            auto r=Matter::StepSoilWheel(patch_,material_,wheel_[i],Center(m,f),f.heading,
                f.length,f.width,s.treadShearDepthM,f.normal,{wx,wz},peripheral,dt,mobility_);
            sinkageM[i]=r.sinkageM;
            // On a mixed footprint, the uncovered part still has ordinary
            // firm-tire traction; this is used only by the soft-contact path.
            const double firm=std::max(0.,f.normal-r.mudLoadN);
            const double sx=wx-dx*peripheral,sz=wz-dz*peripheral;
            const double slip=std::hypot(sx,sz);
            if(slip>0.){
                const double factor=-firm*s.firmFriction/std::max(s.firmSlipMps,slip);
                r.forceN.x+=factor*sx;r.forceN.y+=factor*sz;
            }
            fx+=r.forceN.x;fz+=r.forceN.y;
            moment+=f.offset.y*r.forceN.x-f.offset.x*r.forceN.y;
            const double torque=-(r.forceN.x*dx+r.forceN.y*dz)*s.wheelRadiusM;
            if(i==0)frontTorque+=torque;else rearTorque+=torque;
            // Reduced compaction resistance: normal load times the ratio of
            // penetration to rolling radius. It grows with lost bearing.
            rolling+=f.normal*r.sinkageM/s.wheelRadiusM;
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
        m.yawRate+=moment*dt/s.yawInertia;
        m.x+=vx*dt;m.z+=vz*dt;
        m.yaw=std::remainder(m.yaw+m.yawRate*dt,2.*std::numbers::pi);
        m.forwardMps=vx*std::sin(m.yaw)+vz*std::cos(m.yaw);
        m.lateralMps=vx*std::cos(m.yaw)-vz*std::sin(m.yaw);
    }
};

} // namespace OASIS::VehicleLab
