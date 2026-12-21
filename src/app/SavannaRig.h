#pragma once
#include "../core/Sweni.h"
#include <array>
#include <cstdint>

namespace OASIS::Sweni {
constexpr double pi=std::numbers::pi,tau=2.*pi;
inline double phase(double t){return t-std::floor(t);}
struct V {
    double x{},y{},z{};
    V operator+(V a)const{return {x+a.x,y+a.y,z+a.z};}
    V operator-(V a)const{return {x-a.x,y-a.y,z-a.z};}
    V operator*(double k)const{return {x*k,y*k,z*k};}
    V cross(V a)const{return {y*a.z-z*a.y,z*a.x-x*a.z,x*a.y-y*a.x};}
    double dot(V a)const{return x*a.x+y*a.y+z*a.z;}
    double length()const{return std::sqrt(dot(*this));}
    V normal()const{return *this*(1./std::max(1.e-10,length()));}
};
struct Transform {
    V x{1,0,0},y{0,1,0},z{0,0,1},p{};
    V vector(V a)const{return x*a.x+y*a.y+z*a.z;}
    V operator()(V a)const{return vector(a)+p;}
    Transform operator*(Transform b)const{return {vector(b.x),vector(b.y),vector(b.z),(*this)(b.p)};}
    static Transform At(V pivot,double pitch=0.,double yaw=0.,double roll=0.,V scale={1,1,1}){
        const double a=std::cos(pitch),b=std::sin(pitch),c=std::cos(yaw),d=std::sin(yaw),
            e=std::cos(roll),f=std::sin(roll);
        const V u{a*c,b,a*d},v{-b*c,a,-b*d},w{-d,0,c};
        Transform t{u*scale.x,(v*e+w*f)*scale.y,(w*e-v*f)*scale.z,{}};
        t.p=pivot-t.vector(pivot);
        return t;
    }
    // Map an anatomical segment to both solved end points. Transverse
    // axes stay orthogonal even on the steepest part of the bank.
    static Transform Segment(V r,V s,V a,V b){
        const V d=s-r,q=b-a;
        const double angle=std::atan2(q.y,q.x)-std::atan2(d.y,d.x);
        auto t=At({},angle);
        const V delta=(q-t.vector(d))*(1./std::max(.000001,d.dot(d)));
        t.x=t.x+delta*d.x;t.y=t.y+delta*d.y;t.z=t.z+delta*d.z;
        t.p=a-t.vector(r);return t;
    }
};
enum class Species:unsigned {Lioness,Lion,Elephant,Rhino,Hippo};
enum Joint:unsigned {Spine,Neck,Head,Jaw,EarL,EarR,Tail,Leg=10,Trunk=26,EyeL=38,EyeR,Chest,Tusks,JointCount};
struct Form {
    Species species;
    double height,length,stance,cycle,fore,back,track;
    V neck,head,ear,eye,mouth,rump;
    double tail;
    bool cat()const{return species==Species::Lion||species==Species::Lioness;}
    bool bull()const{return species==Species::Elephant;}
    bool hippo()const{return species==Species::Hippo;}
    bool rhino()const{return species==Species::Rhino;}
    double trunkLength()const{return 2.29;}
    static constexpr double hippoWaterline=1.522;
    static V hippoNostril(double side){return {2.044,1.299,.211*side};}
    // The same map must move the facial features and their rig pivots.
    V profile(V p)const{
        if(!cat())return p;
        const double h=smooth((p.x-.64)/.171);
        const bool female=species==Species::Lioness;
        const double chin=smooth((.86-p.y)/.082)*smooth((p.x-.925)/.19);
        const double muzzle=smooth((p.x-1.013)/.092);
        return {p.x-(p.x-.804)*h*(female?.072:.032)-chin*(female?.021:.011),
                p.y-(p.y-.951)*h*(female?.114:.053)-h*(female?.043+.141*(p.x-.80):.008+.054*(p.x-.80)),
                p.z*(1.-h*(female?.101+.081*muzzle:.037+.027*muzzle))};
    }
    V eyeAtRest()const{return profile(eye);}
    static Form For(Species s){
        if(s==Species::Elephant)return {s,2.89,4.6,.66,2.68,1.01,-1.,.446,
            {1.12,2.18,0},{1.61,2.26,0},{1.49,2.51,.35},{1.986,2.252,.369},
            {2.055,1.806,0},{-1.478,2.32,0},1.88};
        if(s==Species::Rhino)return {s,1.76,3.62,.64,2.01,.76,-.80,.365,
            {.78,1.39,0},{1.29,1.07,0},{1.319,1.372,.258},{1.619,1.015,.300},
            {2.083,.542,0},{-1.204,1.39,0},.83};
        if(s==Species::Hippo)return {s,1.43,3.39,.59,1.22,.685,-.756,.388,
            {.81,1.06,0},{1.221,1.048,0},{1.182,1.294,.232},{1.478,1.275,.311},
            {1.972,.893,0},{-1.269,1.103,0},.465};
        return {s,1.02,1.96,.63,1.525,.45,-.478,.172,
            {.404,.84,0},{.754,.92,0},{.791,1.064,.123},{1.027,.981,.096},
            {1.106,.837,0},{-.733,.871,0},.96};
    }
    std::array<V,5> limb(unsigned i)const{
        bool front=i<2;double x=front?fore:back,z=(i%2?1.:-1.)*track;
        if(cat())return {{{x,.838,z*.79},{x+(front?-.115:.154),.526,z},
            {x+(front?.021:-.073),.205,z},{x,.068,z},{x+.072,.028,z}}};
        if(bull())return {{{x,1.97,z},{x+(front?-.168:.213),1.249,z},
            {x+(front?.046:-.099),.545,z},{x,.216,z},{x+.112,.095,z}}};
        if(rhino())return {{{x,1.267,z},{x+(front?-.136:.172),.752,z},
            {x+(front?.024:-.114),.381,z},{x,.13,z},{x+.085,.061,z}}};
        return {{{x,.951,z},{x+(front?-.071:.098),.531,z},
            {x+(front?.025:-.071),.246,z},{x,.109,z},{x+.088,.052,z}}};
    }
    double trunkU(double y)const{return (2.23-y)/2.08;}
    V trunk(unsigned j)const{return trunkAt(j/12.);}
    V trunkAt(double u)const{
        return {2.11+.30*std::sin(u*pi*.81)+.16*std::pow(u,5.),2.23-2.08*u,0};
    }
    V tailAt(double t)const{return rump+V{-((cat()?.31:.19)*std::sin(1.56*t)+.054*t)*tail,-.84*tail*t,0};}
};
struct Action {
    double time{},cycle{},moving{},run{},gaze{},turn{},tilt{},drink{},rest{},breath{},low{},calf{},bob{};
    std::array<double,4> floors{};
    double water{},random{};
};
struct Skeleton {
    std::array<Transform,JointCount> bone{};
    std::array<V,4> soles{};
    std::array<bool,4> down{};
    static double order(const Form& f,unsigned i,double run){
        constexpr double walk[]{.24,.74,0.,.5},trot[]{.5,0.,0.,.5},charge[]{.47,.60,.00,.13};
        return f.hippo()?trot[i]:f.bull()?walk[i]:mix(walk[i],charge[i],run);
    }
    static double duty(const Form& f,double run){return mix(f.stance,f.bull()?.50:f.hippo()?.414:.266,run);}
    void pose(const Form& f,const Action& a){
        const double t=a.time,w=tau*a.cycle,g=a.moving,r=a.rest,d=a.drink;
        const double stride=f.cycle*(1.+a.run*(f.cat()?1.3:.58));
        // In deep water the feet keep cycling under a buoyant torso.
        // Dampen the stride at the spine without changing contacts or speed.
        const double immersed=f.hippo()?a.breath:0.;
        const double sway=g*(1.-.94*immersed);
        const double rise=(f.cat()?.027:.024)*sway*std::cos(w*2.)+.007*f.height*std::sin(t*1.9);
        const double h=rise+a.bob-.022*immersed-(f.cat()?.421*r+.136*a.low:0.)-d*(f.bull()?.072:f.hippo()?.047:.074);
        auto root=Transform::At({0,f.height*.7,0},-.02*sway*std::sin(w*2.)-.025*d,
            .023*sway*std::sin(w),.019*sway*std::cos(w),{1.,1.+.009*std::sin(t*2.07),1.});
        root.p.y+=h;
        bone[Spine]=root;
        bone[Chest]=root*Transform::At({0,f.height*.65,0},.025*std::sin(w)*sway,0,0,{1.,1.+.012*std::sin(t*2.),1.+.014*std::sin(t*2.)});
        double nod=.015*std::sin(t*1.13)+.023*std::sin(2*w)*g;
        if(f.rhino())nod-=.137*d;
        if(f.hippo())nod=mix(nod,-.032+.005*std::sin(t),a.breath);
        if(f.bull())nod-=.095*d;
        if(f.cat())nod+=-.098*a.low-.26*r+.07*std::sin(t*.47)*r;
        const double yaw=a.turn*a.gaze+.12*std::sin(.71*t)*(1.-a.gaze)*(1.-r);
        bone[Neck]=bone[Chest]*Transform::At(f.neck,nod,.36*yaw);
        bone[Neck].p.y+=immersed*.358;
        bone[Head]=bone[Neck]*Transform::At(f.profile(f.head),a.tilt*a.gaze*(1.-immersed)+nod*.73,.64*yaw,-.032*std::sin(.73*t));
        if(f.bull()&&a.calf>0.){
            const double c=a.calf;
            bone[Head]=bone[Head]*Transform::At(f.head,0.,0.,0.,{1.+.125*c,1.+.14*c,1.+.15*c});
        }
        bone[Jaw]=bone[Head]*Transform::At(f.profile(f.head),-.018-.013*std::sin(t*4.)-.03*a.run);
        for(unsigned j=0;j<2;++j){
            double sign=j?1.:-1.;
            V p=f.profile(f.ear);p.z*=sign;
            const double flick=std::pow(std::max(0.,std::sin(t*1.71+j*2.3)),18.);
            bone[EarL+j]=bone[Head]*Transform::At(p,flick*.30,sign*(f.bull()?.169*std::sin(t*1.26+j*.3):flick*.38),sign*(f.hippo()?.45:.16)*flick);
            p=f.eyeAtRest();p.z*=sign;
            const double blink=std::max(r*.975,std::pow(std::max(0.,std::cos(t*1.43)),620.));
            bone[EyeL+j]=bone[Head]*Transform::At(p,0.,std::clamp(a.turn-yaw,-.30,.30),0.,{1.,1.-.96*blink,1.});
        }
        for(unsigned i=0;i<4;++i){
            const double s=i%2?1.:-1.;
            const bool front=i<2;
            const auto rest=f.limb(i);
            const double u=phase(a.cycle-order(f,i,a.run)),stand=duty(f,a.run);
            const double swing=std::clamp((u-stand)/(1.-stand),0.,1.);
            const double dx=g*stride*stand*(u<stand?.5-u/stand:smooth(swing)-.5);
            const double lift=g*std::pow(std::sin(pi*swing),2.)*(f.cat()?.123:f.bull()?.145:.108)*(1.+.8*a.run);
            V hip=root(rest[0]);
            hip.x+=dx*(f.cat()?.192:.144);
            hip.y+=front?lift*.25:0.;
            V foot=rest[3]+V{dx+((front?.415:.226)+s*.035)*r,lift+a.floors[i],r*s*.061};
            if(f.cat())foot.y-=.013*r;
            const double upper=(rest[1]-rest[0]).length(),lower=(rest[2]-rest[1]).length();
            const auto ankle=foot+V{(rest[2].x-rest[3].x)-dx*(f.cat()?.237:.273),(rest[2].y-rest[3].y)*(1.-.54*r),0};
            const auto axis=ankle-hip;
            const double span=std::max(.01,axis.length());
            const double along=std::clamp((upper*upper-lower*lower+span*span)/(2.*span),0.,upper);
            const double bend=std::min(f.height*(f.cat()?.265:.137),std::sqrt(std::max(.0001,upper*upper-along*along)));
            const auto normal=V{-axis.y,axis.x,0}.normal();
            V knee=hip+axis*(along/span)+normal*((front?-1.:1.)*bend);
            // The shoulder translates with the scapula. Distribute lateral
            // reach into the carpus instead of locking a straight knee.
            const V guided=root(rest[1])+V{dx*.32,(lift-h)*.42,0};
            const double flex=f.cat()?.56:f.hippo()?.25:.45;
            knee=guided*(1.-flex)+knee*flex;
            if(f.cat()&&r>0.){
                const V folded=foot+V{front?-.438:.032,.057,s*.046};
                knee=knee*(1.-r)+folded*r;
            }
            const unsigned b=Leg+4*i;
            bone[b]=Transform::Segment(rest[0],rest[1],hip,knee);
            bone[b+1]=Transform::Segment(rest[1],rest[2],knee,ankle);
            bone[b+2]=Transform::Segment(rest[2],rest[3],ankle,foot);
            bone[b+3]=Transform::At(rest[3],-.4*std::sin(swing*tau)*g);
            bone[b+3].p=bone[b+3].p+(foot-rest[3]);
            soles[i]={foot.x,foot.y-rest[3].y,foot.z};down[i]=u<stand;
        }
        V tail=root(f.rump);
        for(unsigned j=0;j<4;++j){
            const auto p=f.tailAt(j*.25),q=f.tailAt((j+1)*.25);
            const double swing=.34*std::sin(t*2.05-.55*j)+.21*std::sin(.73*t);
            auto delta=Transform::At({},-g*(f.cat()?.28:.085)-r*(-.19+.316*j),0.,swing*(1.-r*.72)+.61*r).vector(q-p);
            auto next=tail+delta;next.y=std::max(.092,mix(next.y,.071,r*smooth((j+.25)/1.65)));
            bone[Tail+j]=Transform::Segment(p,q,tail,next);tail=next;
        }
        if(f.bull()){
            const double size=std::max(.035,1.-a.calf);
            bone[Tusks]=bone[Head]*Transform::At({2.08,1.96,0},0,0,0,{size,size,size});
            // Carry the root with the forehead. Curl the free part beyond it.
            bone[Trunk]=bone[Head];
            const auto base=bone[Head](f.trunk(1)),mouth=bone[Head](f.mouth);
            const double curl=d*(.5-.5*std::cos(t*tau/6.5));
            const double heading=std::atan2(bone[Head].x.z,bone[Head].x.x);
            const auto frame=Transform::At({},0.,heading);
            auto tip=base+frame.x*(.562-.19*a.calf+.14*std::sin(t))
                         +frame.z*(.29*std::sin(w+.6)*g+.11*std::sin(t));
            tip.y=mix(.27+.40*a.calf,a.water-.052,d);
            // Keep the curl distributed from base to tip. Directly pulling
            // the last segment to the mouth would buckle the last few rings.
            const V target=tip*(1.-curl)+mouth*curl;
            const auto length=[&](unsigned j){return (f.trunk(j+1)-f.trunk(j)).length()*(1.-.184*a.calf);};
            std::array<double,13> arc{};
            for(unsigned j=1;j<12;++j)arc[j+1]=arc[j]+length(j);
            std::array<V,61> path{},bow{},line{};
            std::array<double,61> distance{};
            for(int j=0;j<=60;++j){
                double u=j/60.;
                line[j]=base*(1.-u)+target*u;
                bow[j]=frame.vector({.54+(.36+.139*curl)*std::cos(pi*u),-.91*curl,.11*std::sin(t-u*2.)*(1.-curl)})*std::sin(pi*u);
            }
            double lo=0.,hi=2.;
            for(unsigned k=0;k<14;++k){
                double amplitude=.5*(lo+hi);
                for(int j=0;j<=60;++j){
                    path[j]=line[j]+bow[j]*amplitude;
                    if(j)distance[j]=distance[j-1]+(path[j]-path[j-1]).length();
                }
                if(distance.back()<arc.back())lo=amplitude;else hi=amplitude;
            }
            std::array<V,13> chain{bone[Head](f.trunk(0)),base};
            unsigned pos=1;
            for(int j=2;j<=12;++j){
                const double at=arc[j]*distance.back()/arc.back();
                while(pos<60&&distance[pos]<at)++pos;
                const double u=(at-distance[pos-1])/std::max(.00001,distance[pos]-distance[pos-1]);
                chain[j]=path[pos-1]*(1.-u)+path[pos]*u;
            }
            for(unsigned j=1;j<12;++j){
                V q=chain[j+1]-chain[j];
                auto segment=frame*Transform::Segment(f.trunk(j),f.trunk(j+1),{},
                    {q.dot(frame.x),q.y,q.dot(frame.z)});
                segment.p=chain[j]-segment.vector(f.trunk(j));
                bone[Trunk+j]=segment;
            }
        }
    }
};
}
