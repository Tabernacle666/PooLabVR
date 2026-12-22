#pragma once
#include "Fauna.h"
namespace OASIS::Pelagic {
// A single gorgonian. Fans fork preferentially in the light-facing plane.
// Calyces are instanced from three growth stages along the exposed branches.
inline void coral(Form& f){
    auto grow=[&](auto&& self,V start,V direction,double reach,double r,int order,unsigned seed)->void{
        V d=norm(direction),x=lateral(d),y=cross(d,x);
        V bow=(x*(noise(seed+1)-.5)+y*(noise(seed+2)-.5))*.41;
        auto path=[&](double u){return start+(d*u+bow*(u*(1.-u))+
            x*(.034*std::sin(7*u)*u)+y*(.031*std::sin(11*u)*u))*reach;};
        auto radius=[&](double u){return r*(1.-.36*u+.061*std::cos(16*u+seed));};
        f.sweep(order<2?M::Coral:M::Fan,order>2?27:14,order>2?20:12,path,radius,
            [](double,V){return Blend{};},.066);
        for(int j=0;j<4;j++)f.anchors.push_back({path(j*.25),path((j+1)*.25),radius(j*.25)});
        if(order<=2){
            int count=order?5:7;
            for(int j=0;j<count;j++){
                double t=(j+.38)/count;
                V n=norm(ring(x,y,seed+j*2.39996)+d*.28);
                V b=path(t)+n*radius(t);
                double size=.010+.008*noise(7*seed+j);
                f.buds.push_back({b,n,size,int((seed+j)%3)});
            }
        }
        if(order==0){
            f.ell(M::Gold,path(1),x*r*.68,y*r*.68,d*r*1.36,{},12);
            return;
        }
        for(int j=0;j<2;j++){
            const unsigned id=seed*19+7*j;
            V bend{(j?1.:-1.)*(.34+.46*noise(id)),.22+.1*noise(id+3),.53*(noise(id+7)-.5)};
            self(self,path(j?.79:.99),d*.8+bend,.74*reach*(.91+.21*noise(id+4)),r*.702,order-1,id);
        }
    };
    for(int i=0;i<5;i++){
        double a=tau*i/5;
        grow(grow,{.09*std::cos(a),-.14,.09*std::sin(a)},{.72*std::cos(a),1,.42*std::sin(a)},.55+.06*std::cos(3*a),.085,4,i+6);
    }
    f.loft(M::Fan,34,88,[](double t,double a){
        double r=(.31-.15*t)*(.9+.089*std::sin(13*a+7*t)+.083*std::sin(9*a));
        return V{r*std::cos(a),-.22+.36*t,r*std::sin(a)};
    },[](double,V){return Blend{};});
}
inline void polyp(Form& f,int form){
    f.loft(M::Coral,9,24,[](double t,double a){
        double r=.39+.11*std::sin(4*t)+.06*std::cos(10*a);
        return V{r*std::cos(a),t*.78-.29,r*std::sin(a)};
    },[](double,V){return Blend{};});
    f.rim(M::Gold,Y*.46,X*.36,Z*.36,.076,{},18);
    f.pod(M::Fan,Y*.4,{.32,.092,.32},{},12);
    for(int i=0;i<8;i++){
        double a=tau*i/8;
        f.sweep(M::Polyp,14,9,[&](double t){
            return Y*(.44+(.28+form*.13)*std::sin(2.*t))+ring(X,Z,a+t*.28)*(.28+t*(.53+.22*std::cos(i+form)));
        },[](double t){return .086-.07*t;},[](double,V){return Blend{};},.08);
    }
}
// Bake one complete colony into one mesh per material. Every patch
// references those same buffers, including all the small calyces.
inline void openPolyps(Form& f){
    std::array<Form,3> buds;
    for(int i=0;i<3;i++)polyp(buds[i],i);
    for(const auto& b:f.buds){
        const auto x=lateral(b.axis),z=cross(x,b.axis);
        auto map=[&](V p){return x*p.x+b.axis*p.y+z*p.z;};
        for(auto& [m,s]:buds[b.form].surfaces){
            auto& dst=f.surfaces[m];
            const auto base=uint32_t(dst.v.size());
            for(auto v:s.v){v.p=b.p+map(v.p)*b.size;v.n=map(v.n);dst.v.push_back(v);}
            for(auto index:s.i)dst.i.push_back(base+index);
        }
    }
}
inline void kelp(Form& f,double height,bool abyss){
    // Each blade is joined to its own articulated stipe. Roots never move.
    for(int i=0;i<(abyss?13:17);++i){
        double angle=i*2.399963,h=height*(.53+.47*noise(913+i));
        V out=ring(X,Z,angle),side=ring(X,Z,angle+pi/2);
        auto stem=[&](double u){return out*(.026*i+.26*u+.07*std::sin(u*9+i))+
            Y*(u*h-.16)+side*(.117*u*std::sin(u*7+angle));};
        int parent=0;
        for(int k=0;k<7;k++)parent=f.joint(stem(.11+k*.129),parent,Action::Kelp,k/6.,angle);
        auto skin=[&](double u,V){auto b=between(parent-7,parent,u*1.1);if(b.a==parent-7)b.a=0;return b;};
        f.sweep(abyss?M::Glow:M::Vein,68,7,stem,[](double t){return .008-.007*t;},skin);
        f.loft(abyss?M::Ice:M::Kelp,116,12,[&](double u,double a){
            double w=(.065+.021*std::sin(31*u+angle)+.009*std::sin(79*u)+.004*std::sin(159*u+i))*
                std::pow(std::max(.00001,std::sin(pi*u)),.48)+.002;
            double b=2.6*u+.67*std::sin(7*u+angle);
            return stem(u)+ring(side,out,b)*(w*std::cos(a))+
                ring(side,out,b+pi*.5)*(.003*std::sin(a)+.023*sq(std::cos(a))*std::sin(u*42+angle)+.006*std::sin(12*std::cos(a)+6*u));
        },skin);
        for(int j=0;j<4;j++){
            double t=.12+j*.123;V c=stem(t);
            f.ell(abyss?M::Glow:M::Vein,c,side*.014,out*.019,Y*.035,skin(t,c),12);
        }
    }
}
inline void octopus(Form& f){
    int head=f.joint({0,.23,0},0,Action::Mantle);
    f.loft(M::Cuttle,87,106,[](double u,double a){
        double r=.002+.204*std::sqrt(std::max(0.,std::sin(u*pi)))*(.81+.26*u+.049*std::cos(9*u)+.021*std::cos(27*a+11*u));
        return V{r*std::cos(a),.08+.588*u,.19*u*u+r*std::sin(a)};
    },[&](double u,V){return Blend{0,head,smooth(1.55*u)};});
    for(double s:{-1.,1.}){
        V pos{s*.15,.335,-.079};
        f.pod(M::Cuttle,pos,{.087,.081,.095},{head},22);
        orbit(f,pos+X*(s*.058),.05,s,{head},M::Cuttle);
    }
    for(int i=0;i<8;i++){
        const double a=tau*i/8,l=.66+.27*noise(i+111);
        auto path=[&](double u){
            auto d=ring(X,Z,a+.24*std::sin(5*u+i));
            return d*(.092+l*u-.124*std::pow(u,6.))+Y*(.064+.18*sq(1.-u)+
                .034*std::sin(i+u*7)+.104*std::pow(u,5.)*(1+std::sin(i*.91)));
        };
        int end=0;
        for(int j=0;j<9;j++)end=f.joint(path(j/9.),end,Action::Arm,j/8.,a);
        auto skin=[&](double u,V){return between(end-8,end,u);};
        auto radius=[](double u){return .005+.094*std::pow(1.-u,1.52);};
        f.sweep(M::Cuttle,104,26,path,radius,skin,.039);
        for(int j=0;j<19;j++)for(int k:{-1,1}){
            double u=.063+j*.045+.012*k,r=radius(u);
            V lateral=ring(X,Z,a+pi*.5),n=norm(lateral*(k*.57)-Y);
            V c=path(u)+n*(.94*r);
            V tangent=norm(cross(n,lateral));
            f.rim(M::Pad,c,tangent*(r*.26),norm(cross(n,tangent))*(r*.26),r*.084,skin(u,c),12);
        }
    }
}
inline void jelly(Form& f){
    int crown=f.joint({},0,Action::Bell);
    auto cap=[](double u,double a){
        double r=.001+.298*std::sin(1.82*u)*(1.+.036*std::cos(a*22)*u);
        return V{r*std::cos(a),.238*std::cos(1.82*u)+.014*std::sin(22*a)*u,r*std::sin(a)};
    };
    f.loft(M::Ice,56,156,cap,[&](double,V){return Blend{crown};});
    for(int i=0;i<24;i++){
        double a=tau*i/24;
        auto path=[&](double t){
            return cap(1,a)+Y*(-t*(.41+.55*noise(i+101)))+
                ring(X,Z,a+7*t)*(.056*std::sin(9*t+a)*t);
        };
        int j=crown;
        for(int k=0;k<5;k++)j=f.joint(path(.20*k),j,Action::Tendril,k*.25,a);
        auto skin=[&](double t,V){return between(j-4,j,t);};
        f.sweep(i%4?M::Ice:M::Glow,44,8,path,[&](double t){return (.004+.008*(i%4==0))*(1.-.86*t);},skin);
        if(i%3==0)f.sweep(M::Glow,35,7,[&](double u){return cap(u,a)+Y*.002;},
            [](double){return .003;},[&](double,V){return Blend{crown};});
    }
}
inline void crab(Form& f,bool hadal){
    auto shell=hadal?M::Nacre:M::Crab;
    f.loft(shell,32,72,[](double t,double a){
        double r=(.001+std::sin(t*pi))*(1.+.067*std::sin(a*19)*std::sin(t*pi));
        return V{.121*r*std::cos(a),.067+.046*std::cos(pi*t),.084*r*std::sin(a)};
    },[](double,V){return Blend{};});
    for(double s:{-1.,1.}){
        V c{s*.041,.095,-.067};
        f.rod(shell,c,c+Y*.035,.009);
        f.pod(hadal?M::Glow:M::Pupil,c+Y*.035,{.014,.012,.014});
        for(int i=0;i<5;i++){
            V hip{s*.086,.064,.077-i*.035},knee=hip+V{s*.081,.017,.07-i*.03};
            V end=knee+V{s*.048,i==4?.019:-.077,.025-i*.015};
            int j=f.joint(hip,0,Action::Leg,i*2.+s);
            f.rod(shell,hip,knee,.019,.012,12,false,{j});
            f.rod(shell,knee,end,.014,.004,12,false,{j});
            f.pod(shell,knee,{.014,.016,.016},{j});
            if(i==4){
                f.pod(shell,end,{.042,.032,.047},{j},24);
                for(double k:{-1.,1.})f.rod(M::Pad,end+X*(.024*k),end+V{k*.013,.024,-.089},.019,.002,14,false,{j});
            }
        }
    }
}
inline void shell(Form& f){
    // Fluted scallop, hinges and thin rolled margins.
    for(double s:{-1.,1.})f.loft(s>0?M::Shell:M::Nacre,76,304,[&](double u,double a){
        double r=.0001+.067*u*(1.+.048*std::cos(22*a));
        return V{std::sin(a)*r,.002*s+s*(1.-u*u)*(.019+.003*std::cos(22*a)*u)+
            .0016*s*u*std::sin(22*a),std::cos(a)*r*(1.+.24*std::cos(a))};
    },[](double,V){return Blend{};});
    for(double s:{-1.,1.})f.rod(M::Nacre,{0,0,-.049},{s*.042,0,-.057},.007,.003);
}
inline void relic(Form& f,bool bottle){
    if(!bottle){
        f.loft(M::Rust,106,90,[](double t,double a){
            double r=.06+.0015*std::cos(111*t)-.016*std::exp(-sq(8*(t-.68)))*std::pow(.5+.5*std::cos(a+.97),9.);
            return V{r*std::cos(a),.162*(t-.5)+.004*t*std::sin(a*6),r*std::sin(a)};
        },[](double,V){return Blend{};});
        for(double y:{-.08,.08})f.rim(M::Steel,Y*y,X*.061,Z*.061,.003);
        f.rod(M::Steel,Y*-.081,Y*-.078,.06,.06,52);
        f.ell(M::Rust,{0,.105,.023},X*.056,V{0,.034,.038},Y*.002);
        for(double y:{-.051,.043})f.rim(M::Red,Y*y,X*.06,Z*.06,.002);
    }else{
        f.loft(M::Bottle,66,54,[](double t,double a){
            double w=.014+.029*(1.-smooth((t-.56)*4.));
            return V{w*std::cos(a),.28*(t-.5),w*std::sin(a)};
        },[](double,V){return Blend{};});
        f.rim(M::Bottle,Y*.135,X*.015,Z*.015,.004);
        f.rod(M::Brass,Y*.137,Y*.146,.017,.017,26);
        f.rod(M::Baleen,Y*-.058,Y*.009,.0438,.0438,36);
    }
}
inline void stone(Form& f){
    f.loft(M::Rock,52,94,[](double t,double a){
        double h=t*pi,r=.001+std::sin(h)*(.181+.018*std::cos(5*a+1.6*h)+.007*std::sin(11*a+13*h)+.005*std::sin(32*a+19*h));
        return V{r*std::cos(a),.14*std::cos(h)+.026*std::sin(a*3)*r,r*std::sin(a)*1.32};
    },[](double,V){return Blend{};});
}
}
