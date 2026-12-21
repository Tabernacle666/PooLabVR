#pragma once
#include "../core/Lamar.h"
#include "../core/Mg2Error.h"
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace OASIS::Lamar {
// Local metres, bull facing +X. Separate the heavy guard coat from the gait
// bank so that even the closest view only needs one copy of the long hair.
struct Vec {
    double x{},y{},z{};
    Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}
    Vec operator-(Vec b)const{return {x-b.x,y-b.y,z-b.z};}
    Vec operator*(double s)const{return {x*s,y*s,z*s};}
    Vec Cross(Vec b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    Vec Normal()const{return *this*(1./std::max(1.e-10,std::sqrt(x*x+y*y+z*z)));}
};
enum Pigment : unsigned { Hide, Chest, Forehead, Locks, Flax, Nose, Eye, Horn, Hoof, Hind, Ear, Glint, Dust, Leaf, Shade, Tip };
struct SkinPoint {Vec p,n;unsigned color;};
struct Model {
    std::vector<SkinPoint> vertices;
    std::vector<unsigned> indices;
    Vec offset{};double size=1.;
    unsigned Add(Vec p,Vec n,unsigned col){
        vertices.push_back({offset+p*size,n,col});
        return unsigned(vertices.size()-1);
    }
    void Face(unsigned a,unsigned b,unsigned c){indices.insert(indices.end(),{a,b,c});}
    void Stitch(unsigned first,unsigned count){
        for(unsigned i=0;i<count;++i){
            const auto a=first+i,b=first+(i+1)%count;
            Face(a,b,a+count);Face(b,b+count,a+count);
        }
    }
    void Shaft(Vec a,Vec b,double r,double end,unsigned sides,unsigned color){
        const auto d=(b-a).Normal(),u=d.Cross(std::abs(d.z)<.8?Vec{0,0,1}:Vec{0,1,0}).Normal(),v=d.Cross(u);
        unsigned first=unsigned(vertices.size());
        for(int j=0;j<2;++j)for(unsigned i=0;i<sides;++i){
            const double angle=tau*i/sides;
            const auto n=u*std::cos(angle)+v*std::sin(angle);
            Add((j?b:a)+n*(j?end:r),n,color);
        }
        Stitch(first,sides);
        for(unsigned i=1;i+1<sides;++i){
            Face(first,first+i+1,first+i);
            Face(first+sides,first+sides+i,first+sides+i+1);
        }
    }
    void Oval(Vec c,Vec r,unsigned sides,unsigned color){
        const auto a=Add(c-Vec{r.x,0,0},{-1,0,0},color);
        const unsigned rings=std::max(2u,sides/2u);
        for(unsigned j=1;j<rings;++j){
            const double h=tau*.5*j/rings;
            for(unsigned i=0;i<sides;++i){
                const double w=tau*i/sides;
                const Vec n{-std::cos(h),std::sin(h)*std::cos(w),std::sin(h)*std::sin(w)};
                Add(c+Vec{r.x*n.x,r.y*n.y,r.z*n.z},Vec{n.x/r.x,n.y/r.y,n.z/r.z}.Normal(),color);
            }
            if(j>1)Stitch(a+1+(j-2)*sides,sides);
        }
        const auto b=Add(c+Vec{r.x,0,0},{1,0,0},color);
        for(unsigned i=0;i<sides;++i){
            unsigned k=(i+1)%sides;
            Face(a,a+1+k,a+1+i);Face(b,b-sides+i,b-sides+k);
        }
    }
    // Top, belly and half breadth are independent profiles. Withers are
    // carried by the shoulder, then fall steeply into the lowered poll.
    struct Ring {double x,top,bottom,wide;};
    static constexpr Ring trunk[]={
        {-1.53,1.60,1.39,.09},{-1.43,1.86,1.09,.31},{-1.20,1.99,.94,.46},
        {-.90,2.01,.86,.51},{-.58,1.97,.79,.48},{-.32,2.06,.72,.525},
        {-.06,2.22,.67,.562},{.23,2.46,.64,.593},{.48,2.59,.60,.623},
        {.64,2.615,.60,.63},{.83,2.55,.61,.61},{1.04,2.37,.70,.56},
        {1.25,2.12,.86,.478},{1.40,1.85,1.04,.34},{1.47,1.67,1.30,.20}};
    static Vec Surface(Ring r,double a){
        return {r.x,(r.top+r.bottom)*.5+(r.top-r.bottom)*.5*std::cos(a),r.wide*std::sin(a)};
    }
    static Ring Section(double t){
        const int i=std::clamp(int(t),0,13);
        auto a=trunk[i],b=trunk[i+1];
        auto mix=[&](double x,double y){return std::lerp(x,y,t-i);};
        return {mix(a.x,b.x),mix(a.top,b.top),mix(a.bottom,b.bottom),mix(a.wide,b.wide)};
    }
    void Body(unsigned tier){
        const unsigned sides=tier==0?44:tier==1?18:tier==2?10:6;
        const unsigned sections=tier==0?42:tier==1?14:tier==2?8:5;
        unsigned first=unsigned(vertices.size());
        for(unsigned j=0;j<=sections;++j){
            double t=14.*j/sections;auto r=Section(t);
            for(unsigned i=0;i<sides;++i){
                double a=tau*i/sides;
                auto p=Surface(r,a);
                auto n=(Surface(r,a+.01)-Surface(r,a-.01)).Cross(
                    Surface(Section(std::min(14.,t+.55)),a)-Surface(Section(std::max(0.,t-.55)),a)).Normal();
                if(tier==0)p=p+n*(.007*std::sin(23*a+4*t)*std::sin(5*a-2*t));
                Add(p,n,r.x<-.56?Hind:r.x<-.14?Hide:Chest);
            }
            if(j)Stitch(first+(j-1)*sides,sides);
        }
        for(unsigned k=1;k+1<sides;++k){
            Face(first,first+k+1,first+k);
            const auto last=first+sections*sides;Face(last,last+k,last+k+1);
        }
        const unsigned n=tier==0?28:tier==1?16:tier==2?9:6;
        Oval({1.53,1.39,0},{.53,.587,.454},n,Forehead);
        Oval({1.887,1.112,0},{.37,.303,.308},n,Chest);
        Oval({2.115,1.026,0},{.201,.192,.29},n,Nose);
        Shaft({1.51,1.,0},{1.58,.48,0},.24,.035,n,Chest);
        for(double s:{-1.,1.}){
            Vec last{1.45,1.69,.333*s};
            const int steps=tier==0?12:tier==1?6:3;
            for(int j=1;j<=steps;++j){
                double t=double(j)/steps;
                Vec q{1.45+.134*t*t,1.69+.405*t*t-.08*std::sin(t*3.14),s*(.333+.39*std::sin(2.05*t))};
                Shaft(last,q,.115*(1.-(t-1./steps)*.976),.115*(1.-t*.976),std::max(4u,n/2),t>.80?Tip:Horn);
                last=q;
            }
            if(tier>=3)continue;
            Oval({1.196,1.575,.486*s},{.202,.102,.129},n,Ear);
            Oval({1.769,1.45,.381*s},{.136,.101,.075},n,Chest);
            Oval({1.797,1.448,.433*s},{.055,.042,.035},n,Eye);
            Oval({2.277,1.061,.131*s},{.032,.058,.066},n,Eye);
            if(tier<2){
                Oval({1.822,1.462,.461*s},{.008,.006,.006},10,Glint);
                Shaft({1.705,1.521,.432*s},{1.897,1.538,.362*s},.054,.038,10,Forehead);
                Shaft({2.015,.937,.24*s},{2.263,.918,.067*s},.013,.009,8,Eye);
            }
        }
    }
    void Coat(unsigned count){
        for(unsigned j=0;j<count;++j){
            const auto seed=j*37u;
            const double a=Unit(seed+3)*tau;
            double t=Unit(seed+2)*13.9;
            const auto r=Section(t);
            Vec p=Surface(r,a),n=Vec{0,std::cos(a)*.65,std::sin(a)}.Normal();
            double len=t<5?.042:.14+.17*Unit(seed+6);
            unsigned col=t<5?Hide:Unit(seed+7)<.22?Flax:Locks;
            if(j%4==0){
                const double b=Unit(seed+9)*2.-1.;
                const auto c=std::sqrt(1.-b*b);
                n={b,c*std::cos(a),c*std::sin(a)};
                p={1.53+.53*n.x,1.39+.587*n.y,.454*n.z};
                if(p.x>1.71&&p.y<1.61)continue;
                len=.093+.1*Unit(seed+10);col=Unit(seed+11)<.5?Forehead:Locks;
            }
            if(j%17==0){
                p={1.54+.207*std::cos(a),.94,.199*std::sin(a)};
                len=.33+.21*Unit(seed+8);col=Chest;
            }
            const double w=.004+.017*Unit(seed+12);
            Vec v={-.27-.32*Unit(seed+13),-1.,.14*std::sin(17*a)};
            const Vec side=n.Cross(v).Normal()*w;
            const auto root=p-n*.009,mid=p+(n*.24+v*.39)*len,end=p+(v+n*.16)*len;
            const auto k=Add(root-side,n,col);Add(root+side,n,col);
            Add(mid-side*.72,n,col);Add(mid+side*.72,n,col);Add(end,n,col);
            Face(k,k+1,k+2);Face(k+2,k+1,k+3);Face(k+2,k+3,k+4);
        }
    }
    void Legs(unsigned tier,double phase){
        const unsigned n=tier==0?12:tier==1?7:4;
        for(unsigned leg=0;leg<4;++leg){
            double u=Frac(phase-Lead(leg)),z=FootZ(leg,1.);
            bool fore=leg<2;
            Vec root{fore?.842:-.996,1.29+Bounce(phase),z};
            Vec toe{FootX(leg,1.,u),.102+Lift(u),z};
            const double flex=Lift(u)/.39;
            Vec joint=root*.49+toe*.51+Vec{fore?.055+.23*flex:-.195-.14*flex,.04*flex,0};
            Vec ankle=toe+Vec{-.092,.205,0};
            if(tier<2){
                Oval(root+Vec{0,-.072,0},{fore?.327:.36,.50,.246},n*2,fore?Chest:Hind);
                Vec elbow=root*.63+joint*.37+Vec{fore?-.14:.12,0,0};
                Shaft(root,elbow,.239,.19,n,fore?Chest:Hide);
                Shaft(elbow,joint,.20,.116,n,fore?Chest:Hide);
                Oval(joint,{.118,.136,.119},n,Chest);
                Shaft(joint,ankle,.117,.067,n,Chest);
                Shaft(ankle,toe,.076,.085,n,Chest);
                for(double s:{-.056,.056})Oval(toe+Vec{.018,-.013,s},{.149,.089,.058},n,Hoof);
                if(fore&&tier==0)for(unsigned j=0;j<70;++j){
                    const double a=Unit(j+561)*tau;
                    const Vec d{std::cos(a),0,std::sin(a)};
                    const auto p=elbow+d*.166;
                    Shaft(p,joint+d*(.132+.04*Unit(j+634))+Vec{-.08,-.09*Unit(j+335),0},.031,.001,3,Locks);
                }
            }else{
                Shaft(root,joint,.233,.116,n,Chest);
                Shaft(joint,toe-Vec{0,.08,0},.119,.101,n,Hoof);
            }
        }
        const auto tail=Vec{-1.82,.98+.22*std::cos(phase*tau),.31*std::sin(phase*tau)};
        Shaft({-1.39,1.77+Bounce(phase),0},tail,.041,.036,n,Hide);
        if(tier<2)Shaft(tail,tail+Vec{-.055,-.265,0},.088,.022,n,Chest);
    }
    // Instanced distance bank. The support stride and phase match individual limbs.
    void Distant(double phase,bool tiny){
        const double b=Bounce(phase);
        const auto origin=offset;
        offset.y+=b*size;
        if(tiny){
            Oval({.19,1.39,0},{1.93,1.12,.706},5,Hide);
        }else{
            Oval({-.26,1.39,0},{1.45,.748,.572},6,Hind);
            Oval({.638,1.574,0},{.873,1.046,.65},6,Chest);
            Oval({1.643,1.285,0},{.702,.677,.487},5,Forehead);
        }
        offset=origin;
        if(!tiny)for(unsigned leg=0;leg<4;++leg){
            const double u=Frac(phase-Lead(leg)),z=FootZ(leg,1.);
            const double x=FootX(leg,1.,u);
            auto k=Add({x,Lift(u),z},{1,0,0},Hoof);
            for(int j=0;j<3;++j){
                double a=j*tau/3.;
                Add({(leg<2?.86:-.89)+.285*std::cos(a),1.22,z+.232*std::sin(a)},{std::cos(a),0,std::sin(a)},Chest);
            }
            Face(k,k+1,k+2);Face(k,k+2,k+3);Face(k,k+3,k+1);
        }
    }
};
inline unsigned Detail(double depth,double focal){
    // Estimated displacement of the next coarser source, in metres.
    // These source errors are calibration estimates, not measured Hausdorff bounds.
    unsigned tier=0;
    for(double error:{.042,.115,.24,.51,1.12}){
        if(Mg2Refine(error,std::max(.01,depth),focal,1.1))break;
        ++tier;
    }
    return tier;
}
}
