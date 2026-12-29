#pragma once
#include "WorldCoordinates.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace OASIS {
// All coordinates are metres. The only output of an orbit is a new observer
// position on the original planet. No alternate Earth, projection or scale.
class EarthFlight {
public:
    struct Hand { WorldPoint position{}; double pressure{}; bool tracked{}; };
    using Hands=std::array<Hand,2>;
    static constexpr double SlowHeight=200.;
    static constexpr double ArrivalHeight=20000.,ArrivalSeconds=3.;
    static constexpr double Nadir=std::numbers::pi/2.;
private:
    enum class Mode { Flight, OpenHands, Ready, Held, Landing };
    Mode mode_=Mode::Flight;
    unsigned held_{};
    WorldPoint last_{};
    double half_{},fit_{},exit_{},pitch_{},returnHeight_{};
    double pulse_{},time_{},twist_{};
    WorldPoint span_{};
    bool radial_{},returning_{},oblique_{};
    WorldPoint launch_{},touchdown_{};
    double eyeHeight_,landingPitch_{Nadir};
    double heading_{},neutralPitch_{};
    std::array<double,2> reach_{};

    static double Smooth(double t){
        t=std::clamp(t,0.,1.);
        return t*t*(3.-2.*t);
    }
    static WorldPoint Center(const Hands& hands,unsigned mask){
        if(mask==3)return (hands[0].position+hands[1].position)*.5;
        return hands[mask==1?0:1].position;
    }
public:
    explicit EarthFlight(double eyeHeight):eyeHeight_(eyeHeight){}
    bool Active()const{return mode_!=Mode::Flight;}
    double Twist()const{return twist_;}
    double Pitch()const{return pitch_;}
    float Heading()const{return float(heading_);}
    float NeutralPitch()const{return float(neutralPitch_);}
    float ViewPitch()const{
        if(oblique_)return float(pitch_-neutralPitch_);
        return float(pitch_*(1.-neutralPitch_/Nadir));
    }
    bool Oblique()const{return oblique_;}
    double HalfAngle()const{return half_;}
    double EyeHeight()const{return eyeHeight_;}
    // At nadir, a yaw about the planet normal would be pure screen roll.
    float TurnGain()const{return float(std::cos(pitch_));}

    // Tracking space is +Z forward, +Y up. Match the current gaze ray
    // without baking the headset's roll into the horizon or hand axes.
    // Return the opposite yaw for the level rig to keep screen north fixed.
    float CenterOn(WorldPoint front,double fraction=1.){
        const double horizontal=std::hypot(front.x,front.z);
        const double yaw=horizontal>1.e-6?std::atan2(front.x,front.z):heading_;
        const double delta=std::remainder(yaw-heading_,2.*std::numbers::pi)*fraction;
        heading_=std::remainder(heading_+delta,2.*std::numbers::pi);
        neutralPitch_+=(std::atan2(-front.y,horizontal)-neutralPitch_)*fraction;
        return float(-delta);
    }
    // Use only the remaining ascent to close any change of gaze since
    // takeoff. Freeze the reference once framed, including during a grab.
    float FrameAscent(WorldPoint front,double previousPitch){
        // Called once per flight step, including the transition into orbit.
        // A second climb after a close release can already be at nadir.
        if(Active())return CenterOn(front);
        if(previousPitch>=Nadir||pitch_<=previousPitch)return 0.f;
        return CenterOn(front,(pitch_-previousPitch)/(Nadir-previousPitch));
    }
    bool HoldingGlobe()const{return mode_==Mode::Held;}
    double TourClearance(double span)const{return std::max(eyeHeight_,span/(2.*std::tan(half_)));}
    void BeginTour(){
        Interrupt();
        mode_=Mode::OpenHands;
        returning_=radial_=false;
        time_=twist_=returnHeight_=0.;
    }
    void TourPitch(double angle,bool oblique=false){pitch_=angle;oblique_=oblique;}
    void ReleaseTourView(){
        if(!oblique_)return;
        // Return control to the existing continuous pitch integrator.
        const double scale=1.-neutralPitch_/Nadir;
        pitch_=scale>0.?std::clamp(double(ViewPitch())/scale,0.,Nadir):Nadir;
        oblique_=false;
    }
    double Fit()const{return fit_;}
    double Exit()const{return exit_;}
    double Reach(unsigned i)const{return reach_[i];}
    double GloveSide(double depth)const{return depth*.90*std::tan(half_);}
    WorldPoint GripAxis()const{
        const double length=span_.Length();
        return held_==3&&length>0.?span_*(1./length):WorldPoint{1,0,0};
    }
    // Common inscribed disc, using positive angular extents of BOTH eyes.
    template<class Eyes>
    void SetFov(const Eyes& eyes,unsigned count){
        if(count<2||Active())return;
        double common=Nadir;
        for(unsigned i=0;i<count;++i){
            const auto& eye=eyes[i];
            for(double a:{-double(eye.angleLeft),double(eye.angleRight),-double(eye.angleDown),double(eye.angleUp)}){
                if(!(a>0.&&a<Nadir))return;
                common=std::min(common,a);
            }
        }
        SetHalfAngle(common);
    }
    void SetHalfAngle(double angle){
        if(Active()||!(angle>0.&&angle<Nadir))return;
        if(angle==half_)return;
        half_=angle;
        fit_=Planet::Radius*(1./std::sin(std::atan(.90*std::tan(angle)))-1.);
        exit_=Planet::Radius*(1./std::sin(angle)-1.);
    }
    void Reset(){
        mode_=Mode::Flight;
        held_=0;reach_={};last_={};
        radial_=returning_=oblique_=false;
        pitch_=returnHeight_=pulse_=time_=twist_=0.;
        heading_=neutralPitch_=0.;
    }
    void Interrupt(){
        if(mode_==Mode::Held||mode_==Mode::Ready)mode_=Mode::OpenHands;
        held_=0;reach_={};
    }
    static double Speed(double h,double left,double right){
        return (10.+90.*left)/3.6+1.7*h*right*right*Smooth((h-SlowHeight)/20.);
    }
    // OpenXR stick Y is negative when pulled towards the player. Reverse
    // starts the climb even at rest with a level headset and both grips open.
    // Keep the axis on descent until the stick is centred near the ground.
    struct Motion {
        double side{},forward{};
        bool radial{};
        WorldPoint Displacement(WorldPoint up,WorldPoint facing,WorldPoint right)const{
            return right*side+(radial?up*(-1.):facing)*forward;
        }
    };
    Motion Travel(double clearance,double x,double y,double left,double right,double dt){
        if(Active())return {};
        if(y<0.)radial_=true;
        else if(clearance<=SlowHeight&&y==0.){radial_=false;returnHeight_=0.;}
        const double step=Speed(clearance,left,right)*dt;
        double forward=step*y;
        if(radial_&&forward>0.)forward=std::min(forward,std::max(0.,clearance-eyeHeight_));
        return {step*x,forward,radial_};
    }
    WorldPoint OpenGlobe(const Planet& body,WorldPoint head){
        mode_=Mode::OpenHands;returning_=false;
        pitch_=Nadir;
        return body.Surface(head,fit_);
    }
    WorldPoint AfterTravel(const Planet& body,WorldPoint head,double clearance,double dt){
        const double h=body.Altitude(head);
        if(fit_>0.&&h>=fit_)return OpenGlobe(body,head);
        const double start=returnHeight_>0.?returnHeight_:fit_;
        const auto progress=[&](double hAboveGround){
            return std::log1p(std::max(0.,hAboveGround-eyeHeight_)/SlowHeight);
        };
        const double target=radial_&&start>eyeHeight_?Nadir*Smooth(progress(clearance)/progress(start)):0.;
        // An extreme two-hand pull can finish right above the surface.
        pitch_+=std::clamp(target-pitch_,-dt*2.,dt*2.);
        return head;
    }
    void ResumeDescent(double clearance){
        if(mode_!=Mode::Ready||clearance>=exit_)return;
        mode_=Mode::Flight;returning_=radial_=true;
        returnHeight_=clearance;
    }
    bool Returning()const{return returning_;}
    void CancelArrival(){returning_=false;Interrupt();}
    bool Landing()const{return mode_==Mode::Landing;}
    bool WantsLanding(double clearance)const{
        // Held registers the crossing before the last physical head delta.
        return returning_&&!Landing()&&(mode_==Mode::Held||clearance<=ArrivalHeight+.001);
    }
    void BeginLanding(const Planet& body,WorldPoint head,WorldPoint site){
        const bool fromTour=oblique_;
        ReleaseTourView();
        landingPitch_=fromTour?pitch_:Nadir;
        mode_=Mode::Landing;returning_=oblique_=false;
        launch_=head;touchdown_=site+body.Up(site)*eyeHeight_;
        held_=0;reach_={};time_=0.;pitch_=landingPitch_;
    }
    WorldPoint Descend(const Planet& body,double dt){
        time_=std::min(ArrivalSeconds,time_+dt);
        const double t=time_/ArrivalSeconds;
        if(time_>=ArrivalSeconds-1.e-9){
            const auto eye=touchdown_;
            Reset();
            return eye;
        }
        // Equal ratios of remaining distance, with zero endpoint velocity.
        // Keep the ground in view until the last part of the approach.
        const double progress=Smooth(t);
        const double start=body.Altitude(launch_),end=body.Altitude(touchdown_);
        const double height=end+std::expm1((1.-progress)*std::log1p(std::max(0.,start-end)));
        pitch_=landingPitch_*(1.-Smooth((t-.64)/.36));
        return body.Surface(launch_+(touchdown_-launch_)*progress,height);
    }
    // Hands are in the neutral tracking frame, before any locomotion or
    // virtual glove offsets. right and north are the transported screen axes.
    template<class Floor>
    WorldPoint Manipulate(const Planet& body,WorldPoint head,WorldPoint right,WorldPoint north,
                          const Hands& hands,double dt,Floor floor,bool inspect=false){
        twist_=0.;
        double h=body.Altitude(head);
        auto up=body.Up(head);
        if(mode_==Mode::Flight||Landing())return head;
        if(mode_==Mode::OpenHands){
            if(hands[0].pressure<.06&&hands[1].pressure<.06)mode_=Mode::Ready;
            return head;
        }
        {
            unsigned mask=0;
            for(unsigned i=0;i<2;++i){
                const auto& hand=hands[i];
                const bool held=(held_&(1u<<i))!=0;
                if(!hand.tracked&&(held||hand.pressure>=.55)){Interrupt();return head;}
                reach_[i]=hand.tracked?Smooth(hand.pressure/.55):0.;
                if(hand.tracked&&hand.pressure>=(held?.35:.55))mask|=1u<<i;
            }
            if(mask!=held_){
                // Rebase at each handover. Never consume the position of the
                // newly attached hand as a movement of the original hand.
                const bool first=!held_;
                held_=mask;
                time_=0.;
                if(mask){
                    mode_=Mode::Held;
                    last_=Center(hands,mask);
                    span_=hands[1].position-hands[0].position;
                    pulse_=h<exit_?1.:mask==3?.91:(first&&h>fit_*.975?fit_*.975/h:1.);
                }else{
                    // Release freezes the chosen distance, including below
                    // the old recoil threshold. A re-grip establishes a new origin.
                    mode_=Mode::Ready;
                    reach_={};
                }
            }
        }
        if(mode_==Mode::Held){
            const auto now=Center(hands,held_);
            const auto d=now-last_;
            last_=now;
            auto tangent=right*(-d.x)+north*(-d.y);
            if(held_==3){
                const auto span=hands[1].position-hands[0].position;
                const double prev=std::hypot(span_.x,span_.y),next=std::hypot(span.x,span.y);
                if(prev>0.&&next>0.){
                    twist_=std::atan2(span_.x*span.y-span_.y*span.x,span_.x*span.x+span_.y*span.y);
                    const double tilt=std::atan2(span.z,next)-std::atan2(span_.z,prev);
                    tangent=tangent-(right*span.x+north*span.y)*(tilt/(6.*next));
                }
                span_=span;
            }
            const double length=tangent.Length();
            if(length>0.){
                // A small aiming correction should not sweep a continent
                // when the player has pulled the surface up to their face.
                const double angle=6.*length*h/fit_;
                up=up*std::cos(angle)+tangent*(std::sin(angle)/length);
                up=up*(1./up.Length());
            }
            const auto pulse=[&](double t){return 1.+(pulse_-1.)*Smooth(t/.18);};
            h*=pulse(time_+dt)/pulse(time_);
            time_+=dt;
            if(held_==3)h*=std::exp(32.*d.z);
            h=std::min(fit_,h);
            const auto point=body.center+up*(Planet::Radius+h);
            const double bed=floor(point);
            // A fast pull may cross the entire atmosphere in one input sample.
            if(!inspect&&held_==3&&h<=bed+ArrivalHeight){
                h=std::min(body.Altitude(head),bed+ArrivalHeight);
                returning_=true;
            }
            h=std::max(h,bed+eyeHeight_);
        }else return head;
        return body.center+up*(Planet::Radius+h);
    }
};
}
