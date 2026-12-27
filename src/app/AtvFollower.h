#pragma once
#include "VehicleBigRedDynamics.h"
#include "../core/WorldCoordinates.h"
#include <random>
#include <deque>

namespace OASIS::VehicleLab {
// Delay the observed motion and vary the following distance smoothly.
class AtvFollower {
    std::mt19937 random_;
    struct Sighting {double time;WorldPoint point,course;double speed;};
    std::deque<Sighting> history_;
    static constexpr double minDelay=.2,maxDelay=2.;
    double now_{},elapsed_{},duration_{},from_{10.},to_{10.},lag_{},nextLag_{},trim_{};
    WorldPoint attemptOrigin_{};
    double attemptSeconds_{};
    bool waiting_{};
    double RandomDelay(){return std::uniform_real_distribution<double>(minDelay,maxDelay)(random_);}
    double Fraction()const{return duration_>0.?elapsed_/duration_:0.;}
    static double Dot(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
public:
    explicit AtvFollower(unsigned seed):random_(seed){}
    void Reset(){
        history_.clear();waiting_=false;attemptSeconds_=0.;
        now_=elapsed_=duration_=lag_=nextLag_=trim_=0.;
        from_=to_=10.;
    }
    bool Waiting()const{return waiting_;}
    // Measure chassis progress, not wheel spin. Use the existing maximum
    // reaction interval and one tread pitch as the observation window.
    void ObserveProgress(WorldPoint position,double gas,double dt,double pitch){
        if(waiting_)return;
        if(gas<=0.){attemptSeconds_=0.;return;}
        if(attemptSeconds_==0.||(position-attemptOrigin_).Length()>=pitch){
            attemptOrigin_=position;attemptSeconds_=0.;
        }
        attemptSeconds_+=dt;
        if(attemptSeconds_>=maxDelay){waiting_=true;trim_=0.;history_.clear();}
    }
    double Gap()const{return std::lerp(from_,to_,Fraction());}
    double Delay()const{return std::lerp(lag_,nextLag_,Fraction());}
    AtcCommand Control(double dt,WorldPoint position,WorldPoint leader,WorldPoint course,double leaderSpeed,
                       WorldPoint right,WorldPoint forward,double speed,const AtcSoilSetup& setup){
        if(waiting_)return {};
        now_+=dt;elapsed_+=dt;
        if(elapsed_>=duration_){
            lag_=duration_>0.?nextLag_:RandomDelay();
            nextLag_=RandomDelay();
            // Keep observation time monotone even while reaction time grows.
            duration_=std::max(RandomDelay(),nextLag_-lag_);
            elapsed_=0.;
            from_=to_;to_=std::uniform_real_distribution<double>(9.,11.)(random_);
        }
        history_.push_back({now_,leader,course,leaderSpeed});
        while(history_.size()>1&&history_[1].time<=now_-maxDelay)history_.pop_front();
        const double seen=now_-Delay();
        if(seen<history_.front().time)return {0.,0.,1.,1.};
        const auto next=std::upper_bound(history_.begin(),history_.end(),seen,
            [](double time,const Sighting& s){return time<s.time;});
        const auto& a=*(next-1);
        const auto& b=*next;
        const double u=(seen-a.time)/(b.time-a.time);
        const auto observedCourse=a.course+(b.course-a.course)*u;
        const double observedSpeed=std::lerp(a.speed,b.speed,u);
        // Constant-velocity prediction from the delayed observation only.
        // A sudden brake or turn remains unknown until the reaction delay expires.
        const auto separation=a.point+(b.point-a.point)*u+observedCourse*(observedSpeed*Delay())-position;
        const double gap=Gap(),distance=separation.Length();
        const double wheelbase=setup.frontOffsetM-setup.rearOffsetM;
        // Aim behind the lead ATV, with one wheelbase of steering preview.
        const auto aim=separation-observedCourse*std::min(gap-wheelbase,distance-wheelbase);
        const double x=Dot(aim,right),z=Dot(aim,forward);
        const double steering=std::clamp(std::atan2(x,z),-.65,.65);
        const double decel=(1400.+850.)/setup.massKg; // same brakes as Resolve()
        const double error=distance-gap;
        const double along=std::max(0.,observedSpeed*Dot(observedCourse,forward));
        const double target=std::sqrt(std::max(0.,along*along+2.*decel*error));
        const double scale=std::sqrt(decel*gap);
        // Learn the throttle needed to overcome the current surface and
        // pumping losses. Close the throttle first when braking becomes necessary.
        if(target==0.)trim_=0.;
        else trim_=Clamp(trim_+(target-speed)*dt/gap,0.,1.);
        const double demand=target==0.?-1.:Clamp(trim_+2.*(target-speed)/scale,-1.,1.);
        const double brake=target==0.&&speed<=AtcAutomatic::stopped?1.:std::max(0.,-demand);
        const double gas=brake>0.?0.:std::max(0.,demand);
        ObserveProgress(position,gas,dt,setup.treadPitchM);
        if(waiting_)return {};
        return {steering,gas,brake,brake};
    }
};
}
