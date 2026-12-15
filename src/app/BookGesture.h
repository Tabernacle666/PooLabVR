#pragma once
#include <algorithm>
#include <cmath>

namespace OASIS {

struct BookGesture {
    static constexpr int SpreadCount=4;
    bool held{},reading{},gripReady{true},pageReady{};
    int spread{},direction{};
    float opening{},progress{},curl{},lift{};

    bool EvaluateGrip(float grip,bool nearBook,bool inReadingZone) {
        const bool canGrab=gripReady;
        if(grip<=.12f)gripReady=true;
        if(grip>=.72f)gripReady=false;
        if(!held){
            if(!nearBook||!canGrab||grip<.72f)return false;
            held=true;
            return true;
        }
        if(!reading&&inReadingZone&&grip<.96f)reading=true;
        opening=reading?1.f-grip:0.f;
        if(reading&&!inReadingZone&&grip>=.96f){reading=false;opening=0.f;}
        if(!reading&&grip<=.12f){held=false;pageReady=false;}
        return false;
    }

    enum class Sound { None, LiftCorner, Settle, Tear };
    float GraspY()const noexcept{return startY_;}
    float GraspX()const noexcept{return startX_;}
    float PullNormal()const noexcept{return startZ_;}
    void DisarmTear(){stress_=0.f;}
    void ClearTurn(){
        direction=0;progress=curl=lift=stress_=0.f;
        landing_=cancel_=grasped_=pageReady=false;
    }
    Sound Turn(float x,float y,float z,bool tracked,bool pinched,bool graspable,
               int forwardTarget,int backwardTarget,bool tearAllowed,bool firmPinch,float dt) {
        if(!firmPinch||!pinched||!tracked||!tearAllowed)DisarmTear();
        constexpr float edge=.158f,pi=3.14159265358979323846f;
        const bool within=tracked&&std::abs(y)<.156f&&std::abs(z)<.22f&&std::abs(x)<.23f;
        const bool atEdge=within&&(!pinched||graspable)&&std::abs(z)<.055f&&std::abs(std::abs(x)-edge)<.035f&&std::abs(y)<.125f;
        if(!reading||opening<.76f||!held){ClearTurn();return Sound::None;}
        if(!direction){
            if(!atEdge){pageReady=true;return Sound::None;}
            if(!pageReady)return Sound::None;
            pageReady=false;
            const int side=x>0.f?1:-1;
            const int target=side>0?forwardTarget:backwardTarget;
            if(target<0||target>=SpreadCount||target==spread)return Sound::None;
            targetSpread_=target;
            direction=side;startX_=std::max(.12f,std::abs(x));startY_=y;startZ_=z;
            grasped_=pinched&&graspable;stress_=0.f;progress=curl=lift=0.f;
            return Sound::LiftCorner;
        }
        if(!landing_&&!cancel_){
            if(!tracked){cancel_=true;}
            else if(grasped_&&!pinched){
                landing_=progress>.42f;cancel_=!landing_;
            }else{
                if(pinched&&within&&graspable)grasped_=true;
                if(grasped_&&pinched&&firmPinch&&tearAllowed){
                    // A constrained paper corner cannot stretch indefinitely.
                    // Grip plus sustained excess reach builds tensile work;
                    // an ordinary fast swipe or brief tracking spike cannot tear.
                    const float extension=std::max({0.f,std::hypot(x,z)-.191f,
                        std::abs(y-startY_)-.070f});
                    stress_=std::max(0.f,stress_+dt*(std::max(0.f,extension-.020f)-
                        (extension<.020f?.04f:0.f)));
                    if(stress_>.0035f){
                        cancel_=true;stress_=0.f;grasped_=false;
                        return Sound::Tear;
                    }
                }
                if(within||grasped_){
                    const float target=std::acos(std::clamp(x*float(direction)/startX_,-1.f,1.f))/pi;
                    const float filter=1.f-std::exp(-dt*24.f);
                    progress+=(target-progress)*filter;
                    curl+=(std::clamp(-z/.13f,-.5f,1.f)-curl)*filter;
                    lift+=(std::clamp((y-startY_)/.10f,-1.f,1.f)-lift)*filter;
                    // Retain the original hands-free swipe in addition to an
                    // explicitly gripped corner that follows until release.
                    if(!grasped_&&progress>.43f)landing_=true;
                }else cancel_=true;
            }
        }
        if(cancel_||landing_){
            const float target=landing_?1.f:0.f;
            const float filter=1.f-std::exp(-dt*12.f);
            progress+=(target-progress)*filter;
            curl*=1.f-filter;lift*=1.f-filter;
            if(std::abs(progress-target)<.003f){
                const bool turned=landing_;
                if(turned)spread=targetSpread_;
                ClearTurn();
                return turned?Sound::Settle:Sound::None;
            }
        }
        return Sound::None;
    }
private:
    float startX_{},startY_{},startZ_{},stress_{};
    int targetSpread_{};
    bool landing_{},cancel_{},grasped_{};
};

}
