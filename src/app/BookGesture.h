#pragma once
#include <algorithm>
#include <cmath>
#include "BookFormat.h"

namespace OASIS {

struct BookGesture {
    Paper::Format format{};
    bool held{},reading{},gripReady{true},pageReady{};
    int spread{},direction{};
    float opening{},progress{},curl{},lift{};

    // Reach is horizontal: lowering the hand from eye level is not arm extension.
    static bool ArmExtended(float dx,float dz) noexcept {
        return std::hypot(dx,dz)>.50f;
    }

    bool EvaluateGrip(float grip,bool nearBook,bool inReadingZone,bool armExtended=false) {
        const bool canGrab=gripReady;
        if(grip<=.12f)gripReady=true;
        if(grip>=.72f)gripReady=false;
        if(!held){
            if(!nearBook||!canGrab||grip<.72f)return false;
            held=true;
            return true;
        }
        // A closed volume at full reach must not enter reading on release.
        if(armExtended&&opening<=0.f)reading=false;
        if(!reading&&inReadingZone&&!armExtended&&grip<.96f)reading=true;
        if(grip>=.96f){
            opening=0.f;
            if(!inReadingZone||armExtended)reading=false;
        }else if(reading){
            opening=1.f-grip;
        }else opening=0.f;
        // A loose reading grip cannot support the open book at full reach.
        // A closed book remains in the hand until the grip is released.
        if(reading&&opening>0.f&&armExtended){
            if(direction&&progress>=.5f)spread=targetSpread_;
            ClearTurn();
            held=false;reading=false;opening=1.f;gripReady=false;
            return false;
        }
        if(!reading&&grip<=.12f){held=false;opening=0.f;ClearTurn();}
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
               int forwardTarget,int backwardTarget,bool tearAllowed,bool firmPinch,float dt,float tearWork=.0035f) {
        if(!firmPinch||!pinched||!tracked||!tearAllowed)DisarmTear();
        constexpr float pi=3.14159265358979323846f;
        const float edge=format.Edge(),half=format.HalfHeight();
        // Hand tracking tolerances stay metric; only the paper extent changes.
        const bool within=tracked&&std::abs(y)<half+.0382f&&std::abs(z)<format.width+.049f&&std::abs(x)<format.width+.059f;
        const bool atEdge=within&&(!pinched||graspable)&&std::abs(z)<.055f&&
            std::abs(std::abs(x)-edge)<std::min(.035f,format.width*.32f)&&std::abs(y)<half+.0072f;
        if(!reading||opening<.76f||!held){ClearTurn();return Sound::None;}
        if(!direction){
            if(!atEdge){pageReady=true;return Sound::None;}
            if(!pageReady)return Sound::None;
            pageReady=false;
            const int side=x>0.f?1:-1;
            const int target=side>0?forwardTarget:backwardTarget;
            if(target<0||(side>0?target<=spread:target>=spread))return Sound::None;
            targetSpread_=target;
            direction=side;startX_=std::max(format.width*(.12f/.171f),std::abs(x));startY_=y;startZ_=z;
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
                    const float extension=std::max({0.f,std::hypot(x,z)-(format.width+.020f),
                        std::abs(y-startY_)-.070f});
                    stress_=std::max(0.f,stress_+dt*(std::max(0.f,extension-.020f)-
                        (extension<.020f?.04f:0.f)));
                    if(stress_>tearWork){
                        cancel_=true;stress_=0.f;grasped_=false;
                        return Sound::Tear;
                    }
                }
                if(within||grasped_){
                    const float target=std::acos(std::clamp(x*float(direction)/startX_,-1.f,1.f))/pi;
                    const float filter=1.f-std::exp(-dt*24.f);
                    progress+=(target-progress)*filter;
                    curl+=(std::clamp(-z/(format.width*(.13f/.171f)),-.5f,1.f)-curl)*filter;
                    lift+=(std::clamp((y-startY_)/(format.height*(.10f/.2356f)),-1.f,1.f)-lift)*filter;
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
