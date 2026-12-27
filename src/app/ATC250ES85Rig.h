#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace OASIS::BigRed85 {

// In the unmirrored glTF frame: +X right, +Y up, -Z forward. All distances are metres.
struct Vec {
    double x{}, y{}, z{};
    constexpr Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    constexpr Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    constexpr Vec operator*(double k) const { return {x*k,y*k,z*k}; }
    double length() const { return std::sqrt(x*x+y*y+z*z); }
    Vec unit() const {
        const double n=length();
        return n>1.e-9 ? *this*(1/n) : Vec{};
    }
};

inline constexpr double Pi=3.14159265358979323846;
inline constexpr double TireRadius=.3175, TetherLength=1.45;
inline constexpr int CordLinks=20;
inline constexpr Vec Right{1,0,0}, Up{0,1,0}, Forward{0,0,-1};
inline constexpr Vec SteerAxis{0,.9426414911,.3338068592};
inline constexpr Vec SteerPivot{0,.817,-.3191828276};
inline constexpr Vec Dock{0,.892,-.469}, HeadGrab{0,.089,.067};
inline constexpr Vec CordOutlet{-.100,.782,-.432}, CordEntry{-.081,-.034,.051};
inline constexpr Vec BeamOffset{0,0,-.052};
inline constexpr std::array<Vec,2> PinGrabs{Vec{-.125,.841,-.453},Vec{.125,.841,-.453}};
inline constexpr Vec CapRest{0,.868,-.156};
inline constexpr Vec SeatRelease{-.077,.639,.650}, ReverseGrab{-.115,.920849,-.321385};

inline double Dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec Cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}

struct Quat {
    double x{},y{},z{},w{1};
    Quat unit() const {
        const double n=std::sqrt(x*x+y*y+z*z+w*w);
        return n>1.e-9 ? Quat{x/n,y/n,z/n,w/n} : Quat{};
    }
    Quat inverse() const { return {-x,-y,-z,w}; }
    Quat operator*(Quat b) const {
        return {w*b.x+x*b.w+y*b.z-z*b.y,w*b.y-x*b.z+y*b.w+z*b.x,
                w*b.z+x*b.y-y*b.x+z*b.w,w*b.w-x*b.x-y*b.y-z*b.z};
    }
    Vec apply(Vec v) const {
        const Vec u{x,y,z};
        const Vec t=Cross(u,v)*2.;
        return v+t*w+Cross(u,t);
    }
};
inline Quat Around(Vec axis,double radians){
    const Vec v=axis*std::sin(radians*.5);
    return {v.x,v.y,v.z,std::cos(radians*.5)};
}
inline Quat Between(Vec from,Vec to){
    const double d=Dot(from,to);
    if (d<-.999999) return Around(Right,Pi); // Used for a cord initially pointing along +Y.
    const Vec n=Cross(from,to);
    return Quat{n.x,n.y,n.z,1.+d}.unit();
}
inline double SignedTwist(Quat q,Vec axis){
    q=q.unit();
    return std::remainder(2*std::atan2(Dot({q.x,q.y,q.z},axis),q.w),2*Pi);
}

struct Pose { Vec position; Quat orientation; };
inline Pose Relative(Pose a,Pose b) {
    const Quat inv=a.orientation.unit().inverse();
    return {inv.apply(b.position-a.position),(inv*b.orientation).unit()};
}
inline Pose Apply(Pose pose,Pose offset) {
    return {pose.position+pose.orientation.apply(offset.position),(pose.orientation*offset.orientation).unit()};
}

struct Hand {
    Pose grip;
    bool tracked{};
    bool onHandlebar{};
    bool grab{};
    double indexTrigger{};
    double stickY{};
};
struct Inputs {
    std::array<Hand,2> hands{};
    bool focused{};
    bool mounted{};
    bool calibrate{};
    bool serviceToggle{};
    bool reverseButton{};
    bool triggerDrive{};
};
struct Vehicle {
    double speedKmh{}, frontWheelDelta{}, rearAxleDelta{}, differentialDelta{};
    double frontTravelM{}, rearTravelM{}, localGroundYM{};
    std::array<double,3> tireSquashM{};
    bool handLampPowered{};
    bool neutral{}, reverse{}, ignition{}, headlampOn{}, highBeam{}, lighting{}, braking{}, parkingBrake{};
};
struct Driving {
    double steering{}, throttle{}, frontBrake{}, rearBrake{};
    int shiftStep{};
    bool selectReverse{};
};
struct State {
    Driving driving;
    bool lampOnMount{true};
    std::array<bool,2> lampPinsSeated{true,true};
    bool serviceOpen{};
};

struct Bind {
    std::array<Pose,2> handleGrips;
};

// Resolve names once in the host. RootSpace is absolute relative to ATC_ROOT. Local methods use bind-relative deltas.
struct RigSink {
    virtual ~RigSink()=default;
    virtual void LocalRotation(std::string_view node,Quat delta)=0;
    virtual void LocalOffset(std::string_view node,Vec offset)=0;
    virtual void LocalScale(std::string_view node,Vec multiplier)=0;
    virtual void RootSpace(std::string_view node,Pose absolute,Vec scale)=0;
    // Level: 0 off, 1 low, 2 high. Move the existing spot, even while the lamp is held.
    virtual void Headlamp(std::string_view light,Pose absolute,int level)=0;
};

class Rig {
    static constexpr double PinTravel=.027;
    static constexpr double Unscrew=2.5;
    struct Pin {
        int hand=-1;
        double offset{}, startOffset{}, startPos{};
    };
    std::array<Pin,2> pins_{};
    std::array<bool,2> previousGrab_{}, ready_{};
    std::array<Quat,2> neutral_{};
    bool lampOnMount_=true, capOpen_{}, serviceOpen_{}, lastService_{};
    int lampHand_=-1, capHand_=-1, lastShift_{};
    Pose lamp_{Dock,{}}, lampOffset_{}, cap_{CapRest,{}}, capOffset_{}, capStart_{};
    double capAngle_{}, capLastTwist_{}, serviceAmount_{}, steering_{}, frontAngle_{}, rearAngle_{}, differentialAngle_{},
           shiftPedal_{}, fallSpeed_{};

    static bool Active(const Inputs& input,int hand) {
        return hand>=0 && input.focused && input.hands[hand].tracked && input.hands[hand].grab;
    }

    bool HandOccupied(int hand) const {
        return hand==lampHand_ || hand==capHand_ || hand==pins_[0].hand || hand==pins_[1].hand;
    }

    static bool InRange(Pose hand,Vec point,double tolerance){
        return (point-hand.position).length()<tolerance;
    }

    static Vec AroundSteering(Quat q,Vec p){
        return SteerPivot+q.apply(p-SteerPivot);
    }

    Vec steeringNeutral_{};

    Driving drive(const Inputs& input,const Vehicle& vehicle,const Bind& bind) {
        Driving result{};
        if (!input.mounted || !input.focused) {
            ready_={};
            lastShift_=0;
            steering_=0.;
            steeringNeutral_={};
            return result;
        }
        const auto& left=input.hands[0];
        const auto& right=input.hands[1];
        const auto projected=[](Vec v){return (v-SteerAxis*Dot(v,SteerAxis)).unit();};
        const bool tracked=left.tracked && right.tracked;
        const Vec current=projected(right.grip.position-left.grip.position);
        if (input.triggerDrive && input.calibrate) {
            steeringNeutral_=tracked ? current : Vec{};
            steering_=0.;
        }
        if (tracked && left.onHandlebar && right.onHandlebar && current.length()>.9) {
            if (input.triggerDrive && steeringNeutral_.length()<.9) steeringNeutral_=current;
            const Vec neutral=input.triggerDrive ? steeringNeutral_ :
                projected(bind.handleGrips[1].position-bind.handleGrips[0].position);
            if (neutral.length()>.9) {
                steering_=std::clamp(std::atan2(Dot(SteerAxis,Cross(neutral,current)),Dot(neutral,current)),-.65,.65);
            }
        }
        if (input.triggerDrive && !left.onHandlebar && !right.onHandlebar) steering_=0.;
        result.steering=steering_;
        if (input.triggerDrive) return result;
        const Quat steer=Around(SteerAxis,steering_);
        for (int hand=0; hand<2; ++hand) {
            const auto& h=input.hands[hand];
            if (!h.tracked || !h.onHandlebar || HandOccupied(hand)) {
                ready_[hand]=false;
                continue;
            }
            const Quat frame=(steer*bind.handleGrips[hand].orientation).unit();
            const Quat local=(frame.inverse()*h.grip.orientation.unit()).unit();
            if (!ready_[hand] || input.calibrate) {
                ready_[hand]=true;
                neutral_[hand]=local;
            }
            const double sign=hand==0 ? -1. : 1.;
            const double degrees=sign*SignedTwist(local*neutral_[hand].inverse(),Up)*180/Pi;
            result.throttle=std::max(result.throttle,std::clamp((degrees-3)/37,0.0,1.0));
        }
        if (left.tracked && !HandOccupied(0)) result.rearBrake=std::clamp(left.indexTrigger,0.0,1.0);
        if (right.tracked && !HandOccupied(1)) result.frontBrake=std::clamp(right.indexTrigger,0.0,1.0);
        bool reverse=input.reverseButton;
        const Vec reverseGrab=AroundSteering(steer,ReverseGrab);
        for (int hand=0; hand<2; ++hand) {
            const auto& h=input.hands[hand];
            reverse=reverse || (!HandOccupied(hand) && Active(input,hand) && InRange(h.grip,reverseGrab,.055));
        }
        result.selectReverse=reverse && vehicle.neutral && std::abs(vehicle.speedKmh)<.5 && result.rearBrake>.25;
        if (left.tracked && !HandOccupied(0)) {
            if (std::abs(left.stickY)<.29) lastShift_=0;
            if (lastShift_==0 && std::abs(left.stickY)>.67) {
                lastShift_=left.stickY>0 ? 1 : -1;
                result.shiftStep=lastShift_;
            }
        }
        return result;
    }

    void WorkWithLight(const Inputs& input,const Vehicle& vehicle,Quat steer,const std::array<bool,2>& pressed,double dt) {
        const Pose docking{AroundSteering(steer,Dock),steer};
        const Vec cableStart=AroundSteering(steer,CordOutlet);
        const bool stopped=std::abs(vehicle.speedKmh)<.5;
        if (lampOnMount_) lamp_=docking;
        bool canGrabLamp=!lampOnMount_;
        const Vec sideAxis=steer.apply(Right);
        for (int side=0; side<2; ++side) {
            Pin& pin=pins_[side];
            const double sign=side==0 ? -1. : 1.;
            const Vec axis=sideAxis*sign;
            if (pin.hand>=0) {
                if (Active(input,pin.hand)) {
                    const double travelled=Dot(input.hands[pin.hand].grip.position,axis)-pin.startPos;
                    pin.offset=std::clamp(pin.startOffset+travelled,0.0,PinTravel);
                } else {
                    pin.offset=pin.offset>PinTravel*.52 ? PinTravel : 0.;
                    pin.hand=-1;
                }
            } else if (stopped) {
                const Vec p=AroundSteering(steer,PinGrabs[side])+axis*pin.offset;
                for (int hand=0; hand<2; ++hand) {
                    if (!pressed[hand] || HandOccupied(hand) || !InRange(input.hands[hand].grip,p,.046)) continue;
                    pin.hand=hand;
                    pin.startPos=Dot(input.hands[hand].grip.position,axis);
                    pin.startOffset=pin.offset;
                    break;
                }
            }
        }
        canGrabLamp=canGrabLamp || (stopped && pins_[0].offset>PinTravel*.96 && pins_[1].offset>PinTravel*.96);
        if (lampHand_>=0) {
            if (Active(input,lampHand_)) {
                const Pose candidate=Apply(input.hands[lampHand_].grip,lampOffset_);
                if (!lampOnMount_ || candidate.position.y>docking.position.y+.031) {
                    lampOnMount_=false;
                    lamp_=candidate;
                }
            } else {
                lampHand_=-1;
                if ((lamp_.position-docking.position).length()<.079 &&
                    Dot(lamp_.orientation.apply(Forward),steer.apply(Forward))>.80) {
                    lamp_=docking;
                    lampOnMount_=true;
                }
            }
        } else if (canGrabLamp) {
            const Vec handle=lamp_.position+lamp_.orientation.apply(HeadGrab);
            for (int hand=0; hand<2; ++hand) {
                if (!pressed[hand] || HandOccupied(hand) || !InRange(input.hands[hand].grip,handle,.084)) continue;
                lampHand_=hand;
                lampOffset_=Relative(input.hands[hand].grip,lamp_);
                break;
            }
        }
        if (lampOnMount_ || lampHand_>=0) {
            fallSpeed_=0.;
        } else {
            fallSpeed_=std::min(3.,fallSpeed_+9.81*dt);
            lamp_.position.y-=fallSpeed_*dt;
            const double ground=vehicle.localGroundYM+.077;
            if (lamp_.position.y<ground) {
                lamp_.position.y=ground;
                fallSpeed_=0.;
            }
        }
        if (!lampOnMount_) {
            const Vec span=lamp_.position+lamp_.orientation.apply(CordEntry)-cableStart;
            if (span.length()>TetherLength) {
                lamp_.position=lamp_.position+span.unit()*TetherLength-span;
                fallSpeed_=0.;
            }
        }
    }

    void WorkWithTank(const Inputs& input,const Vehicle& vehicle,const std::array<bool,2>& pressed) {
        if (capHand_>=0) {
            if (Active(input,capHand_)) {
                const Pose hand=input.hands[capHand_].grip;
                if (capOpen_) {
                    cap_=Apply(hand,capOffset_);
                } else {
                    const double change=SignedTwist(hand.orientation.unit()*capStart_.orientation.unit().inverse(),Up);
                    capAngle_=std::clamp(capAngle_+std::remainder(change-capLastTwist_,2*Pi),0.,Unscrew);
                    capLastTwist_=change;
                    cap_.position=CapRest+Up*(.008*capAngle_/Unscrew);
                    cap_.orientation=Around(Up,capAngle_);
                    if (capAngle_>=Unscrew) {
                        capOpen_=true;
                        capOffset_=Relative(hand,cap_);
                    }
                }
            } else {
                capHand_=-1;
                if ((cap_.position-CapRest).length()<.034 && Dot(cap_.orientation.apply(Up),Up)>.83) {
                    cap_={CapRest,{}};
                    capOpen_=false;
                    capAngle_=0.;
                }
            }
        } else if (std::abs(vehicle.speedKmh)<.5) {
            for (int hand=0; hand<2; ++hand) {
                if (!pressed[hand] || HandOccupied(hand) || !InRange(input.hands[hand].grip,cap_.position+Up*.017,.059))
                    continue;
                capHand_=hand;
                capStart_=input.hands[hand].grip;
                capOffset_=Relative(capStart_,cap_);
                capLastTwist_=0.;
                break;
            }
        }
    }

    void Service(const Inputs& input,const Vehicle& vehicle,const std::array<bool,2>& pressed,double dt) {
        bool toggle=input.focused && input.serviceToggle && !lastService_;
        lastService_=input.serviceToggle;
        for (int hand=0; hand<2; ++hand)
            toggle=toggle || (pressed[hand] && !HandOccupied(hand) && InRange(input.hands[hand].grip,SeatRelease,.053));
        if (toggle && std::abs(vehicle.speedKmh)<.5) serviceOpen_=!serviceOpen_;
        serviceAmount_=std::clamp(serviceAmount_+(serviceOpen_?1.:-1.)*dt/.82,0.,1.);
    }

    static void Turn(RigSink& sink,std::string_view node,Vec axis,double amount){
        sink.LocalRotation(node,Around(axis,amount));
    }
    static void Glow(RigSink& sink,std::string_view node,bool on){
        const double s=on?1.:.001;
        sink.LocalScale(node,{s,s,s});
    }
    static Vec CordAt(Vec start,Vec end,double t){
        const double distance=(end-start).length();
        const double sag=std::min({.155,distance*.37,std::max(0.,(TetherLength-distance)*.62)});
        const double side=-.064*std::max(0.,1-distance/.48);
        return start+(end-start)*t+Vec{side,-sag,0}*std::sin(Pi*t);
    }

    void ApplyLamp(RigSink& sink,const Vehicle& vehicle,Quat steer) const {
        sink.RootSpace("ATC_HEADLAMP",lamp_,{1,1,1});
        for (int side=0; side<2; ++side)
            sink.LocalOffset(side==0?"ATC_HEADLAMP_PIN_L":"ATC_HEADLAMP_PIN_R",
                             Right*((side==0?-1.:1.)*pins_[side].offset));
        const int level=(vehicle.ignition || vehicle.handLampPowered) && vehicle.headlampOn ? (vehicle.highBeam?2:1) : 0;
        Glow(sink,"ATC_HEADLAMP_FILAMENT_LOW",level==1);
        Glow(sink,"ATC_HEADLAMP_FILAMENT_HIGH",level==2);
        sink.Headlamp("ATC_HEADLAMP_BEAM",Apply(lamp_,{BeamOffset,{}}),level);
        const Vec a=AroundSteering(steer,CordOutlet), b=lamp_.position+lamp_.orientation.apply(CordEntry);
        double t=0.;
        Vec u=a;
        for (int i=0; i<CordLinks; ++i) {
            t=double(i+1)/CordLinks;
            const Vec v=CordAt(a,b,t), d=v-u;
            char label[24];
            std::snprintf(label,sizeof(label),"ATC_LAMP_CORD_%02d",i);
            sink.RootSpace(label,{u,Between(Up,d.unit())},{1,std::max(.0001,d.length()),1});
            u=v;
        }
    }

public:
    Driving ReadDrive(const Inputs& input,const Vehicle& vehicle,const Bind& bind) {
        return drive(input,vehicle,bind);
    }

    State ApplyFrame(const Inputs& input,const Vehicle& vehicle,const Driving& controls,double dt,RigSink& sink) {
        dt=std::clamp(dt,0.,.10);
        std::array<bool,2> pressed{};
        for (int hand=0; hand<2; ++hand) {
            const bool active=Active(input,hand);
            pressed[hand]=active && !previousGrab_[hand];
            previousGrab_[hand]=active;
        }
        const Quat steer=Around(SteerAxis,controls.steering);
        WorkWithLight(input,vehicle,steer,pressed,dt);
        WorkWithTank(input,vehicle,pressed);
        Service(input,vehicle,pressed,dt);
        const double fork=std::clamp(vehicle.frontTravelM,0.,.115);
        const double rear=std::clamp(vehicle.rearTravelM,0.,.110);
        constexpr double swingRadius=.4666;
        constexpr double initialAngle=.0955;
        const double swing=initialAngle-std::asin((std::sin(initialAngle)*swingRadius+rear)/swingRadius);
        frontAngle_=std::remainder(frontAngle_-vehicle.frontWheelDelta,2*Pi);
        rearAngle_=std::remainder(rearAngle_-vehicle.rearAxleDelta,2*Pi);
        differentialAngle_=std::remainder(differentialAngle_-vehicle.differentialDelta,2*Pi);
        Turn(sink,"ATC_STEERING",Up,controls.steering);
        Turn(sink,"ATC_SWINGARM",Up,swing);
        sink.LocalOffset("ATC_FORK_SLIDE",Up*fork);
        for (auto name : {"ATC_FORK_GAITER_L","ATC_FORK_GAITER_R"})
            sink.LocalScale(name,{1,1-fork/.155,1});
        for (auto name : {"ATC_WHEEL_FRONT","ATC_TIRE_SPIN_FRONT"}) Turn(sink,name,Up,frontAngle_);
        Turn(sink,"ATC_LIVE_REAR_AXLE",Up,rearAngle_);
        for(auto name:{"ATC_WHEEL_REAR_L","ATC_TIRE_SPIN_REAR_L"})Turn(sink,name,Up,rearAngle_-differentialAngle_);
        for(auto name:{"ATC_WHEEL_REAR_R","ATC_TIRE_SPIN_REAR_R"})Turn(sink,name,Up,rearAngle_+differentialAngle_);
        constexpr std::array<std::string_view,3> tires{"ATC_TIRE_FLEX_FRONT","ATC_TIRE_FLEX_REAR_L","ATC_TIRE_FLEX_REAR_R"};
        for (int i=0; i<3; ++i) {
            const double s=std::clamp(vehicle.tireSquashM[i],0.,.036);
            sink.LocalScale(tires[i],{1+s*1.7,1-s/TireRadius,1});
        }
        constexpr Vec shockTop{0,.593,.304},shockEye{0,.319,.526},swingPivot{0,.273,.164};
        const Vec baseline=shockTop-shockEye;
        const Vec deflected=shockTop-(swingPivot+Around(Right,swing).apply(shockEye-swingPivot));
        const double shockAngle=std::atan2(Dot(Right,Cross(baseline,deflected)),Dot(baseline,deflected));
        Turn(sink,"ATC_REAR_SHOCK",Right,shockAngle);
        sink.LocalScale("ATC_REAR_SHOCK",{1,deflected.length()/baseline.length(),1});
        Turn(sink,"ATC_THUMB_THROTTLE",Right,-.49*controls.throttle);
        Turn(sink,"ATC_FRONT_BRAKE_LEVER",Up,-.30*controls.frontBrake);
        Turn(sink,"ATC_REAR_BRAKE_LEVER",Up,.34*controls.rearBrake);
        Turn(sink,"ATC_REAR_BRAKE_PEDAL",Up,-.31*controls.rearBrake);
        Turn(sink,"ATC_FRONT_DRUM_ARM",Up,-.29*controls.frontBrake);
        Turn(sink,"ATC_REAR_DRUM_ARM",Up,.30*controls.rearBrake);
        Turn(sink,"ATC_PARKING_LATCH",Up,vehicle.parkingBrake?.38:0.);
        if (controls.shiftStep) shiftPedal_=.23*controls.shiftStep;
        Turn(sink,"ATC_GEAR_PEDAL",Up,shiftPedal_);
        shiftPedal_*=std::exp(-dt*22.);
        sink.LocalOffset("ATC_REVERSE_SELECTOR",Up*(controls.selectReverse?-.011:0.));
        Glow(sink,"ATC_NEUTRAL_FILAMENT_LOW",vehicle.ignition && vehicle.neutral);
        Glow(sink,"ATC_REVERSE_FILAMENT_LOW",vehicle.ignition && vehicle.reverse);
        Glow(sink,"ATC_TAIL_FILAMENT_LOW",vehicle.lighting);
        Glow(sink,"ATC_TAIL_FILAMENT_HIGH",vehicle.braking);
        sink.RootSpace("ATC_FUEL_CAP",cap_,{1,1,1});
        const double seat=std::clamp(serviceAmount_*2.2,0.,1.);
        const double panels=std::clamp((serviceAmount_-.24)*2.15,0.,1.);
        const double fender=std::clamp((serviceAmount_-.49)*1.97,0.,1.);
        sink.LocalOffset("ATC_SEAT",{.25*seat,.193*seat,.101*seat});
        Turn(sink,"ATC_SEAT",Right,-.16*seat);
        sink.LocalOffset("ATC_SIDE_PANEL_L",{-.123*panels,.056*panels,-.039*panels});
        sink.LocalOffset("ATC_SIDE_PANEL_R",{.123*panels,.056*panels,-.039*panels});
        Turn(sink,"ATC_REAR_FENDER",Up,1.27*fender);
        Turn(sink,"ATC_FENDER_PROP",Up,.48*fender);
        ApplyLamp(sink,vehicle,steer);
        return {controls,lampOnMount_,{pins_[0].offset<.001,pins_[1].offset<.001},serviceOpen_};
    }
};

} // namespace OASIS::BigRed85
