#pragma once
#include "WorldCoordinates.h"
#include <algorithm>
#include <array>
#include <optional>
#include <vector>

// Units are metres, seconds, kilograms and radians. Callers choose their
// local tangent frame. No dependency on the renderer, a game mode or OpenXR.
namespace OASIS::Interaction {
using V=WorldPoint;
inline double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V unit(V a){return a*(1./std::max(1.e-10,a.Length()));}
inline V mix(V a,V b,double t){return a+(b-a)*t;}
struct Frame {
    V p{},x{1,0,0},y{0,1,0},z{0,0,1};
    V Dir(V v)const{return x*v.x+y*v.y+z*v.z;}
    V At(V v)const{return p+Dir(v);}
    V LocalDir(V d)const{return {dot(d,x),dot(d,y),dot(d,z)};}
    V Local(V v)const{return LocalDir(v-p);}
    static Frame Aim(V p,V f,V up={0,1,0}){
        const auto z=f.Length()<1.e-7?V{0,0,1}:unit(f);
        if(cross(up,z).Length()<.001)up=std::abs(z.y)<.9?V{0,1,0}:V{1,0,0};
        const auto x=unit(cross(up,z));
        return {p,x,cross(z,x),z};
    }
    static Frame Turn(V p,double yaw){return Aim(p,{std::sin(yaw),0,std::cos(yaw)});}
    Frame Blend(const Frame& to,double t)const{
        // Opposing axes (e.g. lifting a tool from a rack) need an
        // intermediate direction, otherwise normalized lerp flips at 50%.
        if(t<=0.)return *this;
        if(t>=1.)return to;
        const auto turn=[&](V a,V b,V via){
            if(dot(a,b)>-.94)return unit(mix(a,b,t));
            return unit(mix(a,b,t)+via*std::sin(3.141592653589793*t));
        };
        return Aim(mix(p,to.p,t),turn(z,to.z,x),turn(y,to.y,x));
    }
};
struct Edge {double mass{},hardness{},sharpness{},leverage{1.};};
struct Resistance {
    double toughness{},shear{},hardness{},bite{};
};
enum class Result { None, Break, Sever, Score, Join, Switch, Dig };
inline Result Contact(Edge e,Resistance r,double speed,bool pressed){
    const double energy=.5*e.mass*speed*speed;
    if(r.toughness>0&&energy*(.5+e.sharpness)>=r.toughness)return Result::Break;
    if(r.shear>0&&e.sharpness*e.leverage*(energy+(pressed?2.:0.))>=r.shear)return Result::Sever;
    if(r.hardness>0&&e.hardness>=r.hardness&&e.sharpness>=r.bite&&(pressed||speed>.045))return Result::Score;
    return Result::None;
}
struct Trace {
    unsigned surface{};V a{},b{},normal{};
};
class Strokes {
    std::optional<Trace> pending_;
public:
    // Commit only a turn or the end of a stroke. A straight line costs
    // one segment regardless of sample rate or time spent on the surface.
    template<class Emit>void Finish(Emit emit){
        if(pending_&&(pending_->b-pending_->a).Length()>.001)emit(*pending_);
        pending_.reset();
    }
    const auto& Current()const{return pending_;}
    template<class Emit>void Sample(unsigned id,V p,V n,Emit emit){
        if(pending_){
            auto& s=*pending_;
            const auto step=p-s.b;
            if(s.surface!=id||step.Length()>.055||dot(n,s.normal)<.91)Finish(emit);
            else if(step.Length()<.0016)return;
            else if((s.b-s.a).Length()>.003&&
                   (cross(unit(p-s.a),s.b-s.a).Length()>.00085||dot(step,s.b-s.a)<0||
                    (p-s.a).Length()>.038)){
                const auto last=s.b;Finish(emit);pending_=Trace{id,last,p,n};
            }
        }
        if(!pending_)pending_=Trace{id,p,p,n};
        pending_->b=p;
    }
};
enum class Constraint { Free, Twist, Door, Pull };
struct Body {
    Frame pose{};
    std::vector<V> handles;
    Edge edge{};
    V workingEnd{};
    Constraint joint{};
    double setting{},verticalSpeed{};
    bool moving{},enabled{true};
    int owner{-1};
    bool alignTool{};
    std::optional<V> tether;
    double length{};
};
struct Input {Frame palm;double grip{},roll{};bool tracked{};};
struct Hand {
    int focus{-1},held{-1},slot{};
    V target{},glove{};
    double travel{},distance{};
    Frame start{},filtered{},initial{};
    bool ready{},locked{};
    void Release(std::vector<Body>& bodies){
        if(held>=0)bodies[held].owner=-1;
        *this=Hand{};
    }
    void Step(std::vector<Body>& bodies,int side,Input in,double dt){
        if(!in.tracked){Release(bodies);return;}
        if(in.grip<.13){if(held>=0)Release(bodies);ready=true;}
        glove=in.palm.p;
        if(held<0){
            focus=-1;double best=1.e8;
            for(int i=0;i<int(bodies.size());++i){
                const auto& b=bodies[i];if(!b.enabled||b.owner>=0)continue;
                for(int j=0;j<int(b.handles.size());++j){
                    const auto p=b.pose.At(b.handles[j]),d=p-glove;
                    const auto r=d.Length(),along=dot(d,in.palm.z);
                    const auto miss=(d-in.palm.z*along).Length();
                    if(r>.28&&(along<0||along>1.35||miss>.075+.045*along))continue;
                    const double score=r<.115?r:miss+.115+r*.12;
                    if(score>=best)continue;
                    best=score;focus=i;slot=j;target=p;distance=r;
                }
            }
            if(focus<0||!ready||in.grip<.14)return;
            held=focus;bodies[held].owner=side;
            initial=bodies[held].pose;
            start=filtered=in.palm;
        }
        auto& b=bodies[held];
        const auto handle=b.handles[slot];
        const double response=1.-std::exp(-dt*(14.+std::min(24.,(in.palm.p-filtered.p).Length()*100.)));
        filtered=filtered.Blend(in.palm,response);
        locked|=in.grip>=.56;
        travel=std::min(travel+dt*5.8,locked?1.:std::clamp((in.grip-.13)/.43,0.,1.));
        const double t=travel*travel*(3.-2.*travel);
        const auto contact=initial.At(handle);
        if(b.joint==Constraint::Free){
            const auto reach=std::min(.56,std::max(0.,distance-.21));
            Frame goal=filtered;
            const auto axis=b.workingEnd-handle;
            if(b.alignTool||axis.Length()>.32){
                // Long tools may have been authored upright, sideways or inverted.
                const auto local=Frame::Aim({},axis,std::abs(unit(axis).y)>.91?V{0,0,1}:V{0,1,0});
                goal.x=filtered.Dir(local.LocalDir({1,0,0}));
                goal.y=filtered.Dir(local.LocalDir({0,1,0}));
                goal.z=filtered.Dir(local.LocalDir({0,0,1}));
            }
            goal.p=filtered.p+filtered.z*reach-goal.Dir(handle);
            if(b.tether&&(goal.p-*b.tether).Length()>b.length)
                goal.p=*b.tether+unit(goal.p-*b.tether)*b.length;
            b.pose=initial.Blend(goal,t);
            b.pose.p=mix(contact,goal.At(handle),t)-b.pose.Dir(handle);
            b.moving=true;b.verticalSpeed=0.;
        }else if(locked&&travel>=.99){
            const auto movement=filtered.p-start.p;
            if(b.joint==Constraint::Twist){
                b.setting=std::clamp(b.setting+in.roll*1.45+movement.x*3.,0.,1.);
                b.pose=Frame::Turn(initial.p,b.setting*1.57);
            }else if(b.joint==Constraint::Pull){
                b.setting=std::clamp(b.setting+movement.y*12.,0.,1.);
            }else{
                b.setting=std::clamp(b.setting-movement.z*2.3,0.,1.);
            }
            start=filtered;
        }
        target=b.pose.At(handle);
        glove=b.joint==Constraint::Free?mix(filtered.p,target,t):mix(in.palm.p,target,t);
    }
};
struct Link {
    V a{},b{};double cut{.5},turn{};bool joined{true};
    V Split()const{return mix(a,b,cut);}
    void Sever(V at){cut=std::clamp(dot(at-a,b-a)/dot(b-a,b-a),.085,.915);joined=false;turn=0.;}
    bool Twist(double radians){
        if(joined)return false;
        turn=std::clamp(turn+radians,-1.,1.);
        return joined=std::abs(turn)>=.98;
    }
};
struct Vessel {
    double capacity{},litres{},temperature{18.},cooked{};
    bool pasta{};
    double Fill(double amount,double temp){
        const double take=std::min(amount,capacity-litres);
        if(take>0.)temperature=(temperature*litres+temp*take)/(litres+take);
        litres+=take;return amount-take;
    }
    double Drain(double amount){const double v=std::min(amount,litres);litres-=v;return v;}
    void Heat(double dt,double watts){
        // Accelerated cooking clock. Thermal inertia includes the pan.
        temperature=std::clamp(temperature+dt*32.*(watts-4.*(temperature-18.))/(600.+4184.*litres),18.,100.);
        if(temperature>94.&&litres>.15&&pasta)cooked=std::min(1.,cooked+dt/12.);
    }
};
}
