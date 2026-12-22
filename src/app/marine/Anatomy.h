#pragma once
#include "../../core/WorldCoordinates.h"
#include "../../core/Mg2Error.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <vector>

// Geometry and skinning inputs have no DirectX dependency. The same recipes
// are inspected by the geometry tests and uploaded by MarineLife.
namespace OASIS::Pelagic {
using V=WorldPoint;
constexpr double pi=std::numbers::pi,tau=2*pi;
constexpr V X{1,0,0},Y{0,1,0},Z{0,0,1};
inline double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V norm(V a){return a*(1./std::sqrt(std::max(1.e-28,dot(a,a))));}
inline double sat(double a){return std::clamp(a,0.,1.);}
inline double smooth(double a){a=sat(a);return a*a*(3.-2.*a);}
inline double sq(double a){return a*a;}
inline V mix(V a,V b,double f){return a+(b-a)*f;}
inline double noise(unsigned a){
    a^=a>>16;a*=0x7feb352du;a^=a>>15;a*=0x846ca68bu;a^=a>>16;
    return double(a)/4294967296.;
}
inline V lateral(V d){return norm(cross(d,std::abs(d.y)<.92?Y:Z));}
inline V ring(V x,V y,double a){return x*std::cos(a)+y*std::sin(a);}
enum class Finish {Hide,Belly,Lip,Pupil,Iris,Baleen,Barnacle,Coral,Gold,Polyp,Fan,
    Kelp,Vein,Rock,Rust,Brass,Steel,Enamel,Cobalt,Teak,Rubber,Bottle,Shell,Nacre,
    Cuttle,Pad,Ice,Glow,Silver,Ink,Stripe,Ray,Crab,Silt,Scar,Red,Slate,Thunnus,MantleRed,Web,Glass,Cartilage,WhaleIris,SharkIris,Count};
struct Pigment {unsigned rgb;float rough,metal=0,light=0;};
inline constexpr Pigment palette[]={
    {0x304659,.53f},{0xe4e0d3,.55f},{0x181524,.4f},{0x070d13,.14f},{0xc88b43,.2f},{0x857b58,.78f},
    {0xc1ab89,.8f},{0xe34539,.7f},{0xfbc154,.52f},{0xffb5a5,.53f,0,.12f},{0xad1355,.63f},
    {0x618127,.31f},{0xb5aa3a,.36f},{0x515358,.85f},{0x994528,.82f,.27f},{0xbc813f,.36f,.73f},
    {0x60747a,.48f,.82f},{0xebece6,.44f,.24f},{0x254faa,.34f,.3f},{0x764428,.82f},{0x18181a,.73f},
    {0x0d7052,.13f,.22f},{0xd49165,.51f},{0xffddce,.24f,.25f},{0xb35029,.42f},{0xefad89,.33f},
    {0x64b2d0,.17f,.09f,.16f},{0x45ffd6,.28f,0,1.53f},{0xabc2ca,.33f,.46f},{0x193454,.3f,.16f},
    {0xf48318,.33f,.23f},{0xe5bd32,.32f,.16f},{0xa83622,.57f},{0xc4ac84,.86f},{0x748992,.51f},
    {0xcb2524,.45f,.16f},{0x607587,.48f},{0x14325c,.29f,.31f},
    {0x9e1f1a,.29f},{0xd84f34,.36f},{0x060a12,.045f,.16f},{0xf0dfbd,.19f},
    {0x385471,.18f},{0x9bb4b2,.24f}};
static_assert(sizeof(palette)/sizeof(Pigment)==size_t(Finish::Count));

enum class Action {Fixed,Spine,Fluke,Flipper,Jaw,Swim,Dart,Fin,Arm,Mantle,Kelp,Bell,Tendril,Leg,Hook,Gaze,Club};
struct Joint {V pivot;int parent;Action drive;double phase,side;};
struct Blend {int a=0,b=0;double t=0;};
inline Blend between(int lo,int hi,double f){
    double at=sat(f)*(hi-lo);int k=lo+int(at);return {k,std::min(hi,k+1),at-int(at)};
}
struct Vertex {V p,n;float u,v;Blend w;};
struct Surface {std::vector<Vertex> v;std::vector<uint32_t> i;};
// Joint zero is the rigid root, carried by WorldObject. A complete surface
// with no other influence can follow the animal without a skin dispatch.
inline bool needsSkin(const Surface& s){
    return std::any_of(s.v.begin(),s.v.end(),[](const Vertex& v){
        return (v.w.a!=0&&v.w.t<1.)||(v.w.b!=0&&v.w.t>0.);
    });
}
struct Segment {V a,b;double r;};
struct Bud {V p,axis;double size;int form;};
struct Form {
    using M=Finish;
    std::map<M,Surface> surfaces;
    std::vector<Segment> anchors;
    std::vector<Joint> skeleton{{{},-1,Action::Fixed,0,0}};
    std::vector<Bud> buds;
    int joint(V p,int parent,Action a,double phase=0,double side=0){
        skeleton.push_back({p,parent,a,phase,side});return int(skeleton.size()-1);
    }
    size_t triangles()const{
        size_t n=0;for(auto& [m,s]:surfaces)n+=s.i.size()/3;return n;
    }
    // Closed section swept along u. Keep both sides of the UV seam, but
    // differentiate across the seam. Winding comes from the outward normal.
    template<class Point,class Skin>
    void loft(M m,int steps,int sides,Point position,Skin skin,double tile=1.){
        auto& s=surfaces[m];auto& v=s.v;
        const uint32_t start=uint32_t(v.size()),stride=sides+1;
        v.resize(start+(steps+1)*stride);
        std::vector<V> centre(steps+1);
        for(int j=0;j<=steps;j++){
            const double u=double(j)/steps;
            for(int i=0;i<=sides;i++){
                const double h=double(i)/sides;
                const auto p=position(u,h*tau);
                v[start+j*stride+i]={p,{},float(h*tile),float(u*tile),skin(u,p)};
                if(i<sides)centre[j]=centre[j]+p*(1./sides);
            }
        }
        bool flip=false;
        for(int j=0;j<=steps;j++)for(int i=0;i<=sides;i++){
            uint32_t k=start+j*stride+i;
            auto& b=v[k];V radial=b.p-centre[j];
            V a=v[k+(i==sides?1-sides:1)].p-v[k+(i==0?sides-1:-1)].p;
            V d=v[k+(j==steps?0:stride)].p-v[k-(j?stride:0)].p;
            auto n=cross(a,d);
            if(j==0&&i==0)flip=dot(n,radial)<0;
            b.n=norm(n)*(flip?-1.:1.);
            if(dot(b.n,b.n)<.99)b.n=norm(radial);
            if(!i||!j)continue;
            auto x=k-stride-1,y=k-stride,z=k-1;
            if(flip)s.i.insert(s.i.end(),{x,z,y,y,z,k});
            else s.i.insert(s.i.end(),{x,y,z,y,k,z});
        }
    }
    template<class Path,class Radius,class Skin>
    void sweep(M m,int steps,int sides,Path path,Radius radius,Skin skin,double ribs=0){
        V axis=lateral(norm(path(.001)-path(0))),other{};
        loft(m,steps,sides,[&](double u,double a){
            if(a==0){
                V tangent=norm(path(std::min(1.,u+.001))-path(std::max(0.,u-.001)));
                other=norm(cross(tangent,axis));axis=cross(other,tangent);
            }
            return path(u)+ring(axis,other,a)*(std::max(.00003,radius(u))*(1.+ribs*std::cos(7*a+4*u)));
        },skin);
    }
    void rod(M m,V a,V b,double r,double end=-1,int sides=10,bool grip=false,Blend w={}){
        if((a-b).Length()<.00001)return;
        if(end<0)end=r;
        sweep(m,3,sides,[&](double t){return mix(a,b,.0001*t+.9999*sat(3*t-1));},
            [&](double t){return t==0||t==1?.00004:t<.5?r:end;},[&](double,V){return w;});
        if(grip)anchors.push_back({a,b,r});
    }
    void ell(M m,V c,V x,V y,V z,Blend w={},int n=16){
        loft(m,n/2,n,[&](double u,double a){
            double b=(u-.5)*(pi-.0002);return c+ring(x,y,a)*std::cos(b)+z*std::sin(b);
        },[&](double,V){return w;});
    }
    void pod(M m,V c,V size,Blend w={},int n=16){ell(m,c,X*size.x,Y*size.y,Z*size.z,w,n);}
    void rim(M m,V c,V x,V y,double r,Blend w={},int n=28){
        const V normal=norm(cross(x,y));
        loft(m,n,8,[&](double t,double a){
            V radial=ring(x,y,t*tau);
            return c+radial+ring(norm(radial),normal,a)*r;
        },[&](double,V){return w;});
    }
    void plank(M m,V c,V x,V y,V z){
        // Bevel the corners of each timber, plate and structural extrusion.
        loft(m,3,16,[&](double t,double a){
            auto round=[](double h){return std::copysign(std::pow(std::abs(h),.19),h);};
            return c+(x*round(std::cos(a))+y*round(std::sin(a)))*(t==0||t==1?.001:1.)+z*(t<.5?-1.:1.);
        },[](double,V){return Blend{};});
    }
};
// Anatomical channels, evaluated on the same session clock as the root motion.
// Local rotations in radians. Rear joints lag the preceding one.
inline V drive(const Joint& j,double t,double thrust,V flow){
    const double f=j.phase,s=j.side,p=1.19*t-4.2*f;
    switch(j.drive){
    case Action::Spine:return {.074*thrust*std::sin(p)*(.25+f),.008*std::sin(.75*p),.004*std::sin(p+.4)};
    case Action::Fluke:return {.27*std::sin(p+.37)*thrust,.025*s*std::sin(p),s*.055*std::cos(p)};
    case Action::Flipper:return {.076*std::cos(t*.72+f),s*.091*std::sin(.7*t+f),s*.135*std::sin(.81*t-f)};
    case Action::Jaw:return {.038*(1.+std::sin(t*.4)),0,0};
    case Action::Swim:return {.008*std::sin(p),(.027+.085*f)*thrust*std::sin(t*2.25-f*5.1),0};
    case Action::Dart:return {0,(.016+.15*f)*thrust*std::sin(t*6.-f*4.75),0};
    case Action::Fin:return {s*.06*std::sin(2*t),s*.27*std::sin(4.1*t+f),s*.14*std::cos(2*t)};
    case Action::Arm:return {.083*std::sin(t*1.37+2*s-4*f)+flow.z*.16,.077*std::sin(t*1.72+3*s-5*f),
        .096*std::cos(t*1.35+s+5*f)-flow.x*.16};
    case Action::Mantle:return {.09*std::sin(t*2.6),.045*std::cos(t*1.8),0};
    case Action::Kelp:return {.047*std::sin(t*1.51+s-2*f)+flow.z*.20,.055*std::sin(t*.7+s),
        .065*std::cos(t*1.22+s-f*2.6)-flow.x*.22};
    case Action::Bell:return {0,.12*std::sin(2.25*t),0};
    case Action::Tendril:return {.10*std::cos(1.7*t+s-4*f)+flow.z*.11,0,.13*std::sin(1.7*t+s-4*f)-flow.x*.11};
    case Action::Hook:return {0,0,f+(.63+.17*std::sin(f))*t+.38*std::sin(2.2*t+s)};
    case Action::Club:return {.045*std::sin(t*.86+2*s-3*f)+flow.z*.06,.044*std::cos(t*.76+s-3*f)-flow.x*.06,.017*std::sin(t+s)};
    case Action::Leg:return {.22*std::sin(t*7+s),.11*std::sin(t*7+s),0};
    default:return {};
    }
}
}
