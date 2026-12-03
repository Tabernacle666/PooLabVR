#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace Oasis::XL500R82 {

inline constexpr double Pi = 3.14159265358979323846;
inline constexpr double ChainPitch = .015875;
inline constexpr int ChainLinks = 100;
inline constexpr double PinionRadius = 15 * ChainPitch / (2 * Pi);
inline constexpr double CrownRadius = 43 * ChainPitch / (2 * Pi);
inline constexpr double FrontTireRadius = .343;
inline constexpr double RearTireRadius = .323;

struct Vec {
    double x{}, y{}, z{};
    Vec operator+(Vec other) const { return {x+other.x,y+other.y,z+other.z}; }
    Vec operator-(Vec other) const { return {x-other.x,y-other.y,z-other.z}; }
    Vec operator*(double scalar) const { return {x*scalar,y*scalar,z*scalar}; }
    double length() const { return std::sqrt(x*x+y*y+z*z); }
    Vec unit() const { const auto n=length(); return n>1.e-8 ? *this*(1/n) : Vec{}; }
};

inline constexpr Vec AxisX{1,0,0}, AxisUp{0,1,0};
inline double Dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec Cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }

struct Quat {
    double x{}, y{}, z{}, w{1};
    Quat unit() const {
        const double n=std::sqrt(x*x+y*y+z*z+w*w);
        return n>1.e-8 ? Quat{x/n,y/n,z/n,w/n} : Quat{};
    }
    Quat inv() const { return {-x,-y,-z,w}; }
    Quat operator*(Quat b) const {
        return {w*b.x+x*b.w+y*b.z-z*b.y, w*b.y-x*b.z+y*b.w+z*b.x,
                w*b.z+x*b.y-y*b.x+z*b.w, w*b.w-x*b.x-y*b.y-z*b.z};
    }
    Vec apply(Vec v) const {
        const Vec u{x,y,z};
        const Vec uv=Cross(u,v);
        return v + uv*(2*w) + Cross(u,uv)*2;
    }
};

inline Quat Around(Vec unitAxis, double angle) {
    const Vec v=unitAxis*std::sin(angle*.5);
    return {v.x,v.y,v.z,std::cos(angle*.5)};
}
inline double SignedTwist(Quat from, Quat to, Vec unitAxis) {
    const Quat q=(to.unit()*from.unit().inv()).unit();
    return std::remainder(2*std::atan2(Dot({q.x,q.y,q.z},unitAxis),q.w),2*Pi);
}

struct Pose { Vec position; Quat orientation; };
struct Hand {
    Pose grip;
    bool trackingValid{};
    bool gripHeld{};
    double indexTrigger{};
    double stickY{};
};
struct GripRest {
    std::array<Pose,2> grips;  // GRIP_L_ANCHOR and GRIP_R_ANCHOR in neutral, relative to MOTO_ROOT.
    Vec steeringAxis{0,.8746197071,.4848096202};
};
struct Inputs {
    std::array<Hand,2> hands;
    bool focused{};
    bool mounted{};
    bool calibrate{};
    bool gripSteering{};
};
struct RideCommand {
    double steeringRad{}, throttle{}, clutch{}, frontBrake{}, rearBrake{};
    int shiftStep{};
};
struct Feedback {
    double rearWheelRadiansAdvanced{}; // Positive for forward rolling, signed for reverse.
    double speedKmh{}, rpm{}, frontTravelM{}, rearTravelM{};
    bool lighting{}, highBeam{}, neutral{}, braking{};
    bool separateHeadlamp{}, headlampOn{};
    bool turnLeftLit{}, turnRightLit{}; // Blinker timing belongs to the host.
};

// Deltas are applied after the bind TRS. The host resolves node names once.
struct RigSink {
    virtual ~RigSink()=default;
    virtual void LocalRotation(std::string_view node, Quat delta)=0;
    virtual void LocalOffset(std::string_view node, Vec bindRelativeOffset)=0;
    virtual void LocalScale(std::string_view node, Vec bindRelativeScale)=0;
    virtual void RootPose(std::string_view node, Pose pose)=0;
};

class Controls {
    std::array<Quat,2> neutral_{};
    std::array<bool,2> ready_{};
    int shiftLatch_{};
    double steering_{};
    Vec steeringNeutral_{};

    static Vec InPlane(Vec v, Vec axis) { return (v-axis*Dot(v,axis)).unit(); }
    static double Throttle(double degrees) {
        constexpr double deadZone=3, full=40;
        return std::clamp((degrees-deadZone)/(full-deadZone),0.0,1.0);
    }
public:
    RideCommand Update(const Inputs& input, const GripRest& rest) {
        RideCommand command;
        if (!input.focused || !input.mounted) {
            ready_={};
            shiftLatch_=0;
            steering_=0.;
            steeringNeutral_={};
            return command;
        }
        const auto& left=input.hands[0];
        const auto& right=input.hands[1];
        const Vec axis=rest.steeringAxis.unit();
        const bool bothTracked=left.trackingValid && right.trackingValid;
        const bool bothHeld=left.gripHeld && right.gripHeld;
        const Vec span=InPlane(right.grip.position-left.grip.position,axis);
        const Vec bindSpan=InPlane(rest.grips[1].position-rest.grips[0].position,axis);
        if (input.gripSteering && input.calibrate) {
            steeringNeutral_=bothTracked ? span : Vec{};
            steering_=0.;
        }
        if (bothTracked && (!input.gripSteering || bothHeld) && span.length()>.9) {
            if (input.gripSteering && steeringNeutral_.length()<.9) steeringNeutral_=span;
            const Vec baseline=input.gripSteering ? steeringNeutral_ : bindSpan;
            if (baseline.length()>.9)
                steering_=std::clamp(std::atan2(Dot(axis,Cross(baseline,span)),Dot(baseline,span)),-.65,.65);
        } else if (!input.gripSteering || (!left.gripHeld && !right.gripHeld)) {
            steering_=0.;
        }
        command.steeringRad=steering_;
        const Quat steering=Around(axis,command.steeringRad);
        for (std::size_t i=0; i<input.hands.size(); ++i) {
            const auto& hand=input.hands[i];
            if (!hand.trackingValid) {
                ready_[i]=false;
                continue;
            }
            const Quat gripFrame=(steering*rest.grips[i].orientation).unit();
            const Quat relative=(gripFrame.inv()*hand.grip.orientation).unit();
            if (input.calibrate || !ready_[i]) {
                neutral_[i]=relative;
                ready_[i]=true;
                continue;
            }
            if (input.gripSteering && !hand.gripHeld) continue;
            const double sign=i==0 ? -1. : 1.;
            const double degrees=SignedTwist(neutral_[i],relative,AxisUp)*sign*180/Pi;
            command.throttle=std::max(command.throttle,Throttle(degrees));
        }
        if (left.trackingValid) {
            command.clutch=std::clamp(left.indexTrigger,0.0,1.0);
            if (std::abs(left.stickY)<.30) shiftLatch_=0;
            if (shiftLatch_==0 && std::abs(left.stickY)>.66) {
                shiftLatch_=left.stickY>0 ? 1 : -1;
                command.shiftStep=shiftLatch_;
            }
        }
        if (right.trackingValid) {
            command.frontBrake=std::clamp(right.indexTrigger,0.0,1.0);
            command.rearBrake=std::clamp((-right.stickY-.13)/.87,0.0,1.0);
        }
        return command;
    }
};

class FuelCap {
    static constexpr Pose Rest{{0,1.030,-.131},Quat{}};
    static constexpr double Unscrew=2.6;
    Pose pose_=Rest, heldOffset_{}, handStart_{};
    int held_=-1;
    bool detached_{};
    double turn_{}, lastTwist_{};

    void SnapIfSeated() {
        if ((pose_.position-Rest.position).length()<.027 &&
            Dot(pose_.orientation.apply(AxisUp),AxisUp)>.86) {
            pose_=Rest;
            detached_=false;
            turn_=0;
        }
    }
    void CaptureOffset(const Pose& hand) {
        heldOffset_.position=hand.orientation.inv().apply(pose_.position-hand.position);
        heldOffset_.orientation=(hand.orientation.inv()*pose_.orientation).unit();
    }

public:
    Pose Update(const Inputs& input) {
        if (held_>=0) {
            const Hand& hand=input.hands[held_];
            if (!input.focused || !hand.trackingValid || !hand.gripHeld) {
                held_=-1;
                SnapIfSeated();
                return pose_;
            }
            const Pose grip{hand.grip.position,hand.grip.orientation.unit()};
            if (!detached_) {
                const double twist=SignedTwist(handStart_.orientation,grip.orientation,AxisUp);
                turn_=std::clamp(turn_+std::remainder(twist-lastTwist_,2*Pi),0.0,Unscrew);
                lastTwist_=twist;
                pose_.position=Rest.position+AxisUp*(.008*turn_/Unscrew);
                pose_.orientation=Around(AxisUp,turn_);
                if (turn_>=Unscrew) {
                    detached_=true;
                    CaptureOffset(grip);
                }
            } else {
                pose_.position=grip.position+grip.orientation.apply(heldOffset_.position);
                pose_.orientation=(grip.orientation*heldOffset_.orientation).unit();
            }
        } else if (input.focused) {
            for (std::size_t i=0; i<input.hands.size(); ++i) {
                const auto& hand=input.hands[i];
                if (!hand.trackingValid || !hand.gripHeld ||
                    (hand.grip.position-(pose_.position+AxisUp*.016)).length()>.052) continue;
                held_=static_cast<int>(i);
                handStart_={hand.grip.position,hand.grip.orientation.unit()};
                lastTwist_=0;
                CaptureOffset(handStart_);
                break;
            }
        }
        return pose_;
    }
};

class ChainPath {
    static constexpr Vec RestRear{-.111,.323,.7025};
    static constexpr Vec SwingPivot{0,.416,.174};
    Vec rear_, front_;
    double upper_{}, lower_{}, straight_{}, frontArc_{}, rearArc_{};

    static Vec AlongCircle(Vec center,double r,double angle) {
        return center+Vec{0,r*std::sin(angle),-r*std::cos(angle)};
    }
    static double SpanLength(double centerDistance) {
        const double wrap=2*std::acos((CrownRadius-PinionRadius)/centerDistance);
        return 2*std::sqrt(centerDistance*centerDistance-std::pow(CrownRadius-PinionRadius,2))+
            PinionRadius*wrap+CrownRadius*(2*Pi-wrap);
    }
    static double RestPinionZ() {
        double low=.03, high=.26;
        for (int i=0; i<42; ++i) {
            const double z=(low+high)*.5;
            if (SpanLength(std::hypot(RestRear.z-z,.426-RestRear.y))>ChainLinks*ChainPitch) low=z;
            else high=z;
        }
        return (low+high)*.5;
    }

public:
    explicit ChainPath(double swingAngle) {
        rear_=SwingPivot+Around(AxisX,swingAngle).apply(RestRear-SwingPivot);
        static const double pinionZ=RestPinionZ();
        front_={-.111,.426,pinionZ};
        const Vec d=front_-rear_;
        const double centerDistance=std::hypot(d.y,d.z);
        const double lineAngle=std::atan2(d.y,-d.z);
        const double radiusDelta=CrownRadius-PinionRadius;
        const double contact=std::acos(radiusDelta/centerDistance);
        upper_=lineAngle+contact;
        lower_=lineAngle-contact;
        straight_=std::sqrt(centerDistance*centerDistance-radiusDelta*radiusDelta);
        frontArc_=PinionRadius*(2*contact);
        rearArc_=CrownRadius*(2*Pi-2*contact);
    }
    double Length() const { return 2*straight_+frontArc_+rearArc_; }
    Vec At(double meters) const {
        double s=meters-std::floor(meters/Length())*Length();
        if (s<straight_) {
            const Vec from=AlongCircle(rear_,CrownRadius,upper_);
            return from+(AlongCircle(front_,PinionRadius,upper_)-from)*(s/straight_);
        }
        s-=straight_;
        if (s<frontArc_) return AlongCircle(front_,PinionRadius,upper_-s/PinionRadius);
        s-=frontArc_;
        if (s<straight_) {
            const Vec from=AlongCircle(front_,PinionRadius,lower_);
            return from+(AlongCircle(rear_,CrownRadius,lower_)-from)*(s/straight_);
        }
        s-=straight_;
        return AlongCircle(rear_,CrownRadius,lower_-s/CrownRadius);
    }
    double RollerTurn(double start,double travel) const {
        const auto turnAt=[&](double distance) {
            const double full=std::floor(distance/Length());
            const double s=distance-full*Length();
            const double atFront=std::clamp(s-straight_,0.0,frontArc_);
            const double atRear=std::clamp(s-(2*straight_+frontArc_),0.0,rearArc_);
            return 2*Pi*full+atFront/PinionRadius+atRear/CrownRadius;
        };
        return turnAt(start+travel)-turnAt(start);
    }
};

class Rig {
    Controls controls_;
    FuelCap cap_;
    double rearAngle_{}, pedalShift_{};

    static double SwingAngle(double travel) {
        constexpr double dy=-.093, dz=.5285;
        const double radius=std::hypot(dy,dz);
        const double target=dy+std::clamp(travel,0.0,.190);
        return std::asin(dy/radius)-std::asin(target/radius);
    }
    static void Turn(RigSink& sink,std::string_view node,double angle) {
        sink.LocalRotation(node,Around(AxisUp,angle));
    }
    static void Glow(RigSink& sink,std::string_view node,bool on) {
        const double s=on ? 1.0 : .001;
        sink.LocalScale(node,{s,s,s});
    }

public:
    RideCommand Update(const Inputs& input,const GripRest& rest,const Feedback& vehicle,double dt,RigSink& sink) {
        const RideCommand command=controls_.Update(input,rest);
        Apply(input,command,vehicle,dt,sink);
        return command;
    }

    void Apply(const Inputs& input,const RideCommand& command,const Feedback& vehicle,double dt,RigSink& sink) {
        const double frontTravel=std::clamp(vehicle.frontTravelM,0.0,.215);
        const double swing=SwingAngle(vehicle.rearTravelM);
        rearAngle_+=vehicle.rearWheelRadiansAdvanced;
        const double chainTravel=rearAngle_*CrownRadius;
        if (command.shiftStep) pedalShift_=.22*command.shiftStep;
        Turn(sink,"STEERING",command.steeringRad);
        Turn(sink,"THROTTLE",.72*command.throttle);
        Turn(sink,"CLUTCH_LEVER",.32*command.clutch);
        Turn(sink,"FRONT_BRAKE_LEVER",-.31*command.frontBrake);
        Turn(sink,"FRONT_BRAKE_ARM",-.29*command.frontBrake);
        Turn(sink,"REAR_BRAKE_PEDAL",-.34*command.rearBrake);
        Turn(sink,"REAR_BRAKE_ARM",-.28*command.rearBrake);
        Turn(sink,"GEAR_PEDAL",pedalShift_);
        pedalShift_*=std::exp(-std::clamp(dt,0.0,.25)*20.);
        Turn(sink,"WHEEL_FRONT",-rearAngle_*RearTireRadius/FrontTireRadius);
        Turn(sink,"WHEEL_REAR",-rearAngle_);
        Turn(sink,"COUNTERSHAFT",-chainTravel/PinionRadius);
        Turn(sink,"SWINGARM",swing);
        Turn(sink,"PRO_LINK_ROCKER",-.65*swing);
        const Vec shockTop{0,.735,.190}, shockRestHook{0,.433,.326};
        const Vec shockPivot{0,.416,.174}, shockBase=shockTop-shockRestHook;
        const Vec shockHook=shockPivot+Around(AxisX,swing).apply(shockRestHook-shockPivot);
        const Vec shockNow=shockTop-shockHook;
        const double shockDelta=std::atan2(Dot(AxisX,Cross(shockBase,shockNow)),Dot(shockBase,shockNow));
        sink.LocalRotation("REAR_SHOCK_ROD",Around(AxisX,shockDelta));
        sink.LocalScale("REAR_SHOCK_ROD",{1,shockNow.length()/shockBase.length(),1});
        sink.LocalOffset("FORK_SLIDE",AxisUp*frontTravel);
        const Vec gaiter{1,1-frontTravel/.315,1};
        sink.LocalScale("FORK_BOOT_L",gaiter);
        sink.LocalScale("FORK_BOOT_R",gaiter);
        for (auto node : {"FRONT_BEARING_L_CAGE","FRONT_BEARING_R_CAGE"})
            Turn(sink,node,-rearAngle_*.45*RearTireRadius/FrontTireRadius);
        for (auto node : {"REAR_BEARING_L_CAGE","REAR_BEARING_R_CAGE"})
            Turn(sink,node,-rearAngle_*.45);
        Turn(sink,"SPEEDOMETER_NEEDLE",-260*Pi/180*std::clamp(vehicle.speedKmh/160,0.0,1.0));
        Turn(sink,"TACHOMETER_NEEDLE",-260*Pi/180*std::clamp(vehicle.rpm/8000,0.0,1.0));
        Glow(sink,"SPEEDOMETER_AMBER_BACKLIGHT_GLOW",vehicle.lighting);
        Glow(sink,"TACHOMETER_AMBER_BACKLIGHT_GLOW",vehicle.lighting);
        Glow(sink,"NEUTRAL_PILOT_LAMP_GLOW",vehicle.neutral);
        Glow(sink,"HIGH_BEAM_PILOT_LAMP_GLOW",vehicle.highBeam);
        Glow(sink,"TURN_TELLTALE_PILOT_LAMP_GLOW",vehicle.turnLeftLit||vehicle.turnRightLit);
        Glow(sink,"HEADLAMP_GLOW",(vehicle.separateHeadlamp ? vehicle.headlampOn : vehicle.lighting)||vehicle.highBeam);
        Glow(sink,"HEADLAMP_HIGH_FILAMENT_GLOW",vehicle.highBeam);
        Glow(sink,"TAIL_AND_STOP_GLOW",(vehicle.separateHeadlamp ? vehicle.headlampOn : vehicle.lighting)||vehicle.braking);
        Glow(sink,"TAIL_AND_STOP_HIGH_FILAMENT_GLOW",vehicle.braking);
        Glow(sink,"FRONT_L_TURN_SIGNAL_GLOW",vehicle.turnLeftLit);
        Glow(sink,"REAR_L_TURN_SIGNAL_GLOW",vehicle.turnLeftLit);
        Glow(sink,"FRONT_R_TURN_SIGNAL_GLOW",vehicle.turnRightLit);
        Glow(sink,"REAR_R_TURN_SIGNAL_GLOW",vehicle.turnRightLit);
        sink.RootPose("FUEL_CAP",cap_.Update(input));
        const ChainPath chain(swing);
        const double spacing=chain.Length()/ChainLinks;
        for (int i=0; i<ChainLinks; ++i) {
            const double base=i*spacing;
            const Vec p=chain.At(base+chainTravel);
            const Vec d=chain.At(base+chainTravel+spacing)-p;
            char link[24], roller[24];
            std::snprintf(link,sizeof(link),"CHAIN_LINK_%03d",i);
            std::snprintf(roller,sizeof(roller),"CHAIN_ROLLER_%03d",i);
            sink.RootPose(link,{p,Around(AxisX,std::atan2(d.y,-d.z))});
            sink.RootPose(roller,{p,Around(AxisX,-chain.RollerTurn(base,chainTravel))});
        }
    }
};

} // namespace Oasis::XL500R82
