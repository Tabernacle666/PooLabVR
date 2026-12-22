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
    static constexpr Ring skull[]={
        {1.14,1.75,1.01,.263},{1.29,1.92,.86,.395},{1.44,2.02,.794,.47},
        {1.61,2.01,.75,.468},{1.73,1.955,.739,.419},{1.86,1.83,.728,.356},
        {1.938,1.621,.736,.323},{2.013,1.413,.763,.289},{2.113,1.298,.797,.269},
        {2.183,1.229,.815,.272},{2.259,1.184,.835,.244},{2.31,1.132,.908,.194},
        {2.33,1.061,.945,.122}};
    static Ring HeadRing(double t){
        const auto i=std::clamp(int(t),0,11);const auto a=skull[i],b=skull[i+1];
        const auto f=t-i;
        return {std::lerp(a.x,b.x,f),std::lerp(a.top,b.top,f),
                std::lerp(a.bottom,b.bottom,f),std::lerp(a.wide,b.wide,f)};
    }
    static Vec Head(double t,double a){
        const auto r=HeadRing(t);
        auto p=Surface(r,a);
        // Broad nasal pad, angular jaw and recessed eyes.
        const auto groove=std::exp(-120.*(p.x-1.78)*(p.x-1.78)-170.*(p.y-1.457)*(p.y-1.457));
        p.z*=1.-.067*groove;
        if(t>8.)p.z*=1.+.16*std::abs(std::cos(a));
        return p;
    }
    void Skull(unsigned n){
        const unsigned first=unsigned(vertices.size()),steps=n>20?36:12;
        for(unsigned j=0;j<=steps;++j){
            const double t=12.*j/steps;
            for(unsigned i=0;i<n;++i){
                const double angle=tau*i/n;
                const auto p=Head(t,angle);
                const auto normal=(Head(t,angle+.01)-Head(t,angle-.01)).Cross(
                    Head(std::min(12.,t+.46),angle)-Head(std::max(0.,t-.46),angle)).Normal();
                Add(p,normal,t>8.6?Nose:t>6.7?Chest:Forehead);
            }
            if(j)Stitch(first+(j-1)*n,n);
        }
        for(unsigned i=1;i+1<n;++i){
            auto k=first+steps*n;Face(k,k+i,k+i+1);
        }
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
        Skull(n);
        Shaft({1.58,1.,0},{1.53,.48,0},.215,.018,n,Forehead);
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
            Shaft({1.32,1.61,.378*s},{1.028,1.538,.681*s},.103,.035,n,Ear);
            Oval({1.784,1.448,.364*s},{.062,.031,.031},n,Eye);
            Oval({2.302,1.069,.157*s},{.024,.047,.062},n,Eye);
            if(tier<2){
                Oval({1.791,1.456,.394*s},{.004,.003,.003},8,Glint);
                Shaft({1.657,1.491,.425*s},{1.88,1.528,.316*s},.055,.024,10,Forehead);
                Shaft({2.006,.906,.251*s},{2.21,.905,.226*s},.009,.011,8,Eye);
                Shaft({2.21,.905,.226*s},{2.314,.93,.105*s},.011,.008,8,Eye);
                Shaft({2.314,.93,.105*s},{2.329,.94,0},.008,.009,8,Eye);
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
            double len=t<5?.052:.128+.196*Unit(seed+6);
            unsigned col=t<5?Hide:Unit(seed+7)<.22?Flax:Locks;
            if(j%4==0){
                double ht=.2+Unit(seed+9)*6.52;
                p=Head(ht,a);
                n=(Head(ht,a+.01)-Head(ht,a-.01)).Cross(Head(ht+.1,a)-Head(ht-.1,a)).Normal();
                if(p.x>1.71&&p.y>1.38&&p.y<1.6&&std::abs(p.z)>.26)continue;
                len=.073+.102*Unit(seed+10);col=Unit(seed+11)<.7?Forehead:Chest;
            }
            if(j%17==0){
                p={1.62+.184*std::cos(a),.91,.17*std::sin(a)};
                n={std::cos(a),0,std::sin(a)};
                len=.26+.27*Unit(seed+8);col=Forehead;
            }
            const double w=.004+.017*Unit(seed+12);
            Vec v={-.06-.51*Unit(seed+13),-.82,.18*std::sin(17*a)};
            if(p.x>1.16&&p.y>1.6)v.x=.21;
            if(j%17==0)v.x=-.22+.22*Unit(seed+1);
            const double radial=v.x*n.x+v.y*n.y+v.z*n.z;
            if(radial<0.)v=v-n*radial;
            v=v+n*(.23+.24*Unit(seed+16));
            const Vec side=v.Cross(n).Normal()*w;
            const auto root=p-n*.006,mid=p+(n*.20+v*.38)*len,end=p+(v+n*.075)*len;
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
        const Vec root{-1.39,1.77+Bounce(phase),0};
        const auto middle=(root+tail)*.5+Vec{-.084,.071,.031};
        Shaft(root,middle,.048,.035,n,Hide);Shaft(middle,tail,.038,.036,n,Hide);
        if(tier<2){
            Oval(tail+Vec{-.039,-.104,0},{.061,.173,.068},n,Chest);
            for(unsigned j=0;j<(tier==0?88u:12u);++j){
                const auto a=Unit(j+89)*tau;
                const Vec o{std::cos(a)*.048,0,std::sin(a)*.057};
                Shaft(tail+o*.6,tail+o*1.14+Vec{-.12,-.239-.123*Unit(j+35),-.069*std::sin(phase*tau)},.021,.002,3,Chest);
            }
        }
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
inline unsigned Detail(double depth,double focal,double target=1.1){
    // Estimated displacement of the next coarser source, in metres.
    // These source errors are calibration estimates, not measured Hausdorff bounds.
    unsigned tier=0;
    for(double error:{.042,.115,.24,.51,1.12}){
        if(Mg2Refine(error,std::max(.01,depth),focal,target))break;
        ++tier;
    }
    return tier;
}
}
