#pragma once
#include <algorithm>
#include <cmath>

namespace OASIS::Social::Review {
// Female volleyball CMJ, arm swing, pre-test, Table 2 and section 2.1.
// doi:10.3390/jfmk8030137. Times in seconds, displacement in metres.
// Source measures the centre of mass. Here it drives the pelvis and limb IK.
struct Jump {
    static constexpr float depth=.3951f,height=.3384f,takeoff=.99213f;
    static constexpr float braking=.20141f,push=.33659f;
    static constexpr float down=takeoff-push-braking;
    static constexpr float bottom=takeoff-push;
    static constexpr float entry=push; // raise arms into the trial's starting pose
    static constexpr float gravity=9.81f;
    static constexpr float brakingSpeed=96.46f/72.42f; // net impulse / mass
    static float launchSpeed(){return std::sqrt(2*gravity*height);}
    static float flight(){return 2*launchSpeed()/gravity;}
    static float duration(){return entry+2*takeoff+flight();}
    struct Pose {
        float body=0,air=0,point=0,arms=0,gather=0;
    };
    bool queued=false,active=false;
    float time=0;
    static float ease(float x){return x*x*(3-2*x);}
    // Cubic Hermite interpolation with endpoint velocities in m/s.
    static float path(float t,float span,float start,float end,float v0,float v1){
        const float u=t/span;
        return start+(end-start)*ease(u)+span*u*(1-u)*((1-u)*v0-u*v1);
    }
    static Pose sample(float clock,float heelLift,float heelSlope){
        float t=clock-entry;
        if(t<0){
            float raise=ease(std::clamp(clock/entry,0.f,1.f));
            return {0,0,0,raise,raise};
        }
        // In flight both feet follow the same ballistic translation.
        if(t>=takeoff&&t<=takeoff+flight()){
            float u=t-takeoff;
            float air=std::max(0.f,u*(launchSpeed()-gravity*u*.5f));
            return {heelLift+air,air,1,1,1};
        }
        // No landing curve was published with the force-plate summary.
        // Reverse the preparation for continuous landing velocity, then stand.
        bool landing=t>takeoff;
        if(landing)t=std::max(0.f,2*takeoff+flight()-t);
        if(t>=bottom){
            float u=t-bottom,rise=ease(u/push);
            // The tip of the foot stays grounded until launch. Match the
            // ankle speed to the pelvis at release to avoid snapping the knee.
            float point=heelSlope>0?std::pow(u/push,push*launchSpeed()/heelSlope):rise;
            return {path(u,push,-depth,heelLift,0,launchSpeed()),0,point,rise,1};
        }
        const float turn=-depth+brakingSpeed*braking*.5f;
        float body=t<down?path(t,down,0,turn,0,-brakingSpeed):
            path(t-down,braking,turn,-depth,-brakingSpeed,0);
        const float amount=ease(t/bottom);
        return {body,0,0,landing?0.f:1-amount,landing?amount:1.f};
    }
    // Calibration reference. Runtime motion uses the actual skinned thorax.
    // Unit inertial input, critical damping. Fit to 41 mm peak-to-peak on
    // the reference jump (sports support, PMC4519221, table 1). No clamp.
    struct Chest {
        static constexpr float omega=20.8714f; // rad/s, see Hair02.md
        float previous=0,speed=0,offset=0,relative=0;
        void step(float body,float dt,float rate=omega){
            if(dt<=0)return;
            float incoming=(body-previous)/dt;
            relative+=speed-incoming;
            speed=incoming;previous=body;
            float q=relative+rate*offset;
            float decay=std::exp(-rate*dt);
            offset=(offset+dt*q)*decay;
            relative=(relative-rate*dt*q)*decay;
        }
    };
    void advance(float dt,bool standing){
        if(queued&&standing&&!active){queued=false;active=true;time=0;}
        if(!active)return;
        time+=dt;
        if(time>=duration()){active=false;time=0;}
    }
};
}
