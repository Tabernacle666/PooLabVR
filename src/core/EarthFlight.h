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
    static constexpr double ArrivalHeight=100000.,ArrivalSeconds=3.;
    static constexpr double Nadir=std::numbers::pi/2.;
private:
    enum class Mode { Flight, OpenHands, Ready, Held, Recoil, Landing };
    Mode mode_=Mode::Flight;
    unsigned held_{};
    WorldPoint last_{};
    double half_{},fit_{},exit_{},pitch_{},returnHeight_{};
    double pulse_{},time_{},recoilFrom_{};
    bool radial_{},returning_{};
    WorldPoint launch_{},touchdown_{};
    double eyeHeight_,riverLift_{};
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
    double Pitch()const{return pitch_;}
    float Heading()const{return float(heading_);}
    float NeutralPitch()const{return float(neutralPitch_);}
    float ViewPitch()const{return float(pitch_*(1.-neutralPitch_/Nadir));}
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
    double Fit()const{return fit_;}
    double Exit()const{return exit_;}
    double Reach(unsigned i)const{return reach_[i];}
    double GloveSide(double depth)const{return depth*.90*std::tan(half_);}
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
        radial_=returning_=false;
        pitch_=returnHeight_=pulse_=time_=recoilFrom_=0.;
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
    WorldPoint AfterTravel(const Planet& body,WorldPoint head,double clearance,double dt){
        const double h=body.Altitude(head);
        if(fit_>0.&&h>=fit_){
            mode_=Mode::OpenHands;returning_=false;
            pitch_=Nadir;
            return body.center+body.Up(head)*(Planet::Radius+fit_);
        }
        const double start=returnHeight_>0.?returnHeight_:fit_;
        const auto progress=[&](double hAboveGround){
            return std::log1p(std::max(0.,hAboveGround-eyeHeight_)/SlowHeight);
        };
        const double target=radial_&&start>eyeHeight_?Nadir*Smooth(progress(clearance)/progress(start)):0.;
        // An extreme two-hand pull can finish right above the surface.
        pitch_+=std::clamp(target-pitch_,-dt*2.,dt*2.);
        return head;
    }
    bool Returning()const{return returning_;}
    void CancelArrival(){returning_=false;Interrupt();}
    bool Landing()const{return mode_==Mode::Landing;}
    bool WantsLanding(double clearance)const{
        // Held registers the crossing before the last physical head delta.
        return returning_&&!Landing()&&(mode_==Mode::Held||clearance<=ArrivalHeight+.001);
    }
    void BeginLanding(const Planet& body,WorldPoint head,WorldPoint site){
        mode_=Mode::Landing;returning_=false;
        riverLift_=0.;launch_=head;touchdown_=site+body.Up(site)*eyeHeight_;
        held_=0;reach_={};time_=0.;pitch_=Nadir;
    }
    template<class Ground>
    void BeginRiverTrip(const Planet& body,WorldPoint head,WorldPoint site,Ground ground){
        BeginLanding(body,head,site);
        // Smooth parabolic clearance above the chord between banks. Sample
        // the real terrain before departure, including hills between bends.
        const double start=body.Altitude(head),end=body.Altitude(touchdown_);
        const int n=std::max(2,int(std::ceil((touchdown_-head).Length()/10.)));
        riverLift_=180.;
        for(int i=1;i<n;++i){
            const double u=double(i)/n;
            const auto p=head+(touchdown_-head)*u;
            const double need=ground(p)+eyeHeight_-std::lerp(start,end,u);
            riverLift_=std::max(riverLift_,need/(4.*u*(1.-u))+10.);
        }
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
        const double height=riverLift_>0.?std::lerp(start,end,progress)+4.*progress*(1.-progress)*riverLift_:
            end+std::expm1((1.-progress)*std::log1p(std::max(0.,start-end)));
        pitch_=Nadir*(1.-Smooth((t-.64)/.36));
        return body.Surface(launch_+(touchdown_-launch_)*progress,height);
    }
    // Hands are in the neutral tracking frame, before any locomotion or
    // virtual glove offsets. right and north are the transported screen axes.
    template<class Floor>
    WorldPoint Manipulate(const Planet& body,WorldPoint head,WorldPoint right,WorldPoint north,
                          const Hands& hands,double dt,Floor floor){
        double h=body.Altitude(head);
        auto up=body.Up(head);
        if(mode_==Mode::Flight||Landing())return head;
        if(mode_==Mode::OpenHands){
            if(hands[0].pressure<.06&&hands[1].pressure<.06)mode_=Mode::Ready;
            return head;
        }
        if(mode_!=Mode::Recoil){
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
                    pulse_=mask==3?.91:(first&&h>fit_*.975?fit_*.975/h:1.);
                }else{
                    mode_=Mode::Recoil;
                    reach_={};
                    recoilFrom_=h;
                }
            }
        }
        if(mode_==Mode::Recoil){
            time_+=dt;
            const double end=std::min(fit_,recoilFrom_*1.13);
            h=recoilFrom_+(end-recoilFrom_)*Smooth(time_/.20);
            if(time_>=.20){
                if(h<exit_){
                    mode_=Mode::Flight;returning_=true;
                    radial_=true;
                    returnHeight_=h-floor(head);
                }else mode_=Mode::OpenHands;
            }
        }else if(mode_==Mode::Held){
            const auto now=Center(hands,held_);
            const auto d=now-last_;
            last_=now;
            const auto tangent=right*(-d.x)+north*(-d.y);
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
            if(held_==3&&h<=bed+ArrivalHeight){
                h=std::min(body.Altitude(head),bed+ArrivalHeight);
                returning_=true;
            }
            h=std::max(h,bed+eyeHeight_);
        }else return head;
        return body.center+up*(Planet::Radius+h);
    }
};
}
