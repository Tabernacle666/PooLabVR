#pragma once
#include "Anatomy.h"
namespace OASIS::Pelagic {
using M=Finish;
struct Section {double z,w,h,y;};
template<size_t N> inline V section(const Section (&p)[N],double z){
    size_t i=1;while(i<N-1&&p[i].z<z)i++;
    auto get=[&](size_t k){return V{p[k].w,p[k].h,p[k].y};};
    V a=get(i-1),b=get(i);
    double span=p[i].z-p[i-1].z,t=sat((z-p[i-1].z)/span);
    auto tangent=[&](size_t j){
        auto l=j?j-1:j,r=std::min(j+1,N-1);return (get(r)-get(l))*(span/(p[r].z-p[l].z));
    };
    return mix(a,b,smooth(t))+tangent(i-1)*(t*sq(1-t))-tangent(i)*(t*t*(1-t));
}
inline void eye(Form& f,V c,double r,double side,Blend w){
    f.pod(M::Lip,c,{r*.52,r,r*1.42},w,24);
    f.pod(M::Iris,c+X*(side*r*.32),{r*.38,r*.72,r*.91},w,24);
    f.pod(M::Pupil,c+X*(side*r*.53),{r*.25,r*.39,r*.67},w,24);
    f.pod(M::Nacre,c+V{side*.73,.18,.23}*r,{r*.06,r*.11,r*.12},w,12);
}
inline void humpback(Form& f){
    // Half breadth, half depth and centre of each transverse station (metres).
    static constexpr Section body[]={{-6.35,.008,.012,-.01},{-6.14,.32,.10,0},{-5.7,.225,.19,.01},
        {-5.17,.192,.29,.01},{-4.42,.247,.425,.047},{-3.62,.41,.62,.08},{-2.45,.69,.82,.075},
        {-1.13,.975,1.04,.023},{.38,1.155,1.18,-.06},{1.83,1.18,1.19,-.098},{2.92,1.12,1.05,-.11},
        {3.64,1.035,.86,-.085},{4.42,.925,.716,-.009},{5.23,.758,.566,.096},
        {5.81,.528,.409,.18},{6.10,.324,.261,.215},{6.23,.15,.116,.203},{6.26,.004,.005,.195}};
    int root=0;
    for(int i=0;i<=18;i++){
        double z=1.6-i*.42;
        root=f.joint({0,section(body,z).z,z},root,Action::Spine,i/18.);
    }
    const int jaw=f.joint({0,-.13,2.97},0,Action::Jaw);
    auto skin=[&](double,V q){
        if(q.z>2.97&&q.y<-.02)return Blend{0,jaw,smooth((q.z-2.97)*1.2)*smooth((-q.y-.02)*3.)};
        return between(0,root,(2.02-q.z)/7.98);
    };
    auto profile=[&](double z,double a){
        auto b=section(body,z);
        double s=std::sin(a),c=std::cos(a);
        double mask=smooth((z-.25)/1.4)*smooth((6.21-z)/.57)*smooth((-s-.12)*4.);
        // Long ventral pleats diverge from the chin towards the throat.
        double folds=.014*mask*std::pow(.5+.5*std::cos(86*a+3.*c*z),3.);
        double scar=.0035*std::sin(z*25+3*c)*std::cos(38*a+z*9)*smooth(b.x*5.);
        double ridge=.105*std::exp(-sq(c*5.))*smooth(s*4.)*std::exp(-sq((z+2.68)/.86));
        double x=b.x*c*(1.+scar)-folds*c;
        double y=b.z+s*(b.y-folds+scar*b.y)+ridge;
        if(z>3.)y-=.061*smooth((z-3.)*.8)*smooth(s*4.)*sq(std::sin(c*4.));
        return V{x,y,z};
    };
    f.loft(M::Hide,f.close?824:138,f.close?832:160,
        [&](double t,double a){return profile(-6.35+t*12.61,a);},skin);
    // Swept, scalloped pectorals. The leading-edge tubercles displace the foil itself.
    for(double side:{-1.,1.}){
        int base=0;
        auto arm=[&](double t){return V{side*(.97+3.24*t),-.36-1.17*t+.24*std::sin(pi*t),1.9-2.67*t+.33*std::sin(4*t)};};
        for(int i=0;i<=4;i++)base=f.joint(arm(i*.21),base,Action::Flipper,i*.25,side);
        auto wing=[&](double u,double a){
            const double b=std::sin(a),c=std::cos(a),taper=std::sqrt(std::max(.0001,1.-u*u));
            double chord=(.37+.161*std::sin(3.42*u)+.077*std::sin(11*u))*taper;
            double rim=c>0?.086*std::pow(sq(std::cos(37*u+.46*std::sin(u*12))),3.):.019*std::sin(111*u);
            return arm(u)+V{side*.61*c*chord,b*(.142-.072*u)*taper+.053*c,(chord+rim*taper)*c*.91};
        };
        auto fin=[&](double u,V){return between(base-4,base,u*1.14);};
        f.loft(M::Belly,f.close?304:54,f.close?196:36,wing,fin);
        for(int j=1;j<12;j++){
            double t=(j*pi-.46*std::sin(j*pi/37.*12.))/37.;
            auto q=wing(t,0);
            f.pod(M::Barnacle,q,{.037,.034,.036},fin(t,q),12);
        }
        // Horizontal flukes with a median notch and a flexible trailing edge.
        int tip=f.joint({0,0,-5.69},root,Action::Fluke,1,side);
        f.loft(M::Ink,f.close?278:52,f.close?174:32,[&](double u,double a){
            double mid=-6.12-.53*u-.38*u*u+.18*std::sin(pi*u);
            double w=(.35+.55*std::sin(pi*u*.92))*std::sqrt(std::max(.0001,1.-u));
            double c=std::cos(a);
            return V{side*2.13*u,.057*std::sin(5*u)+std::sin(a)*(.012+.235*w),
                mid+c*w+(c<0?.035*std::sin(87*u)*c+.31*std::exp(-sq(8*u)):0.)};
        },[&](double u,V){return Blend{root,tip,.36+.64*smooth(u*3.)};});
        // Paired blowholes, jaw margin, eye folds and raking scars.
        V blow=profile(3.38,pi*.5-.113*side);
        f.rim(M::Scar,blow,X*.084,Z*.173,.024);
        f.pod(M::Pupil,blow+Y*.013,{.076,.018,.158});
        V orbital=profile(3.21,side<0?pi+.021:-.021);
        eye(f,orbital,.092,side,{});
        auto mouth=[&](double u){
            double z=3.27+u*2.985;
            double a=.28*std::sin(pi*u)-.034+.04*u;
            return profile(z,side<0?pi-a:a)+X*(side*.006);
        };
        f.sweep(M::Lip,126,14,mouth,[](double u){return .033-.021*u;},skin);
        for(int i=0;i<4;i++){
            auto scratch=[&](double t){
                double a=.37+i*.039-.33*t;
                return profile(1.3+.85*t+.056*i,side<0?pi-a:a)+X*(.004*side);
            };
            f.sweep(M::Scar,27,6,scratch,[](double t){return .006*std::sin(t*pi)+.0001;},skin);
        }
        for(int i=0;i<15;i++){
            double z=3.9+.147*i;
            double a=.63+.14*std::sin(i*2.46);
            V q=profile(z,side<0?pi-a:a);
            f.pod(M::Hide,q,{.067,.056,.078},{},16);
            if(i%3==0)f.rim(M::Barnacle,q+V{side*.045,.036,0},Z*.022,V{side*-.012,.021,0},.009,{},16);
        }
    }
    for(int i=0;i<10;i++){
        V c=profile(4.01+i*.211,pi/2.);
        f.pod(M::Hide,c,{.06,.055,.08});
    }
    f.loft(M::Ink,50,34,[](double t,double a){
        return V{.145*(1.-.99*t)*std::cos(a),.79+.583*t,-2.53-.69*t+.814*(1.-.99*std::sqrt(t))*std::sin(a)};
    },skin);
}
enum class Fish {Reef,Tuna,Shark};
inline void swimmer(Form& f,Fish kind){
    const bool shark=kind==Fish::Shark,tuna=kind==Fish::Tuna;
    const double length=shark?3.25:tuna?1.46:.34;
    const double thick=shark?.087:tuna?.116:.193;
    auto local=[&](V q){return q*length;};
    int bone=0;
    for(int i=0;i<12;i++)bone=f.joint(local({0,0,.215-.061*i}),bone,shark?Action::Swim:Action::Dart,i/11.);
    auto skin=[&](double,V p){return between(0,12,(.276-p.z/length)/.732);};
    auto radius=[&](double t){
        return .001+std::sqrt(std::max(0.,t*(1.-t)))*thick*(.42+2.21*t)+.016*std::exp(-sq((t-.043)*11));
    };
    auto profile=[&](double t,double a){
        double r=radius(t);
        double snout=(shark?.09:tuna?.064:0.)*smooth((t-.763)/.24);
        return local({r*std::cos(a)*(shark?1.:tuna?.8:.45),r*std::sin(a)-.27*snout,t*.89-.405+snout});
    };
    f.loft(shark?M::Slate:tuna?M::Thunnus:M::Stripe,164,92,profile,skin);
    if(kind==Fish::Reef)for(double u:{.22,.55,.8})f.loft(M::Belly,13,64,[&](double t,double a){
        auto p=profile(u+(t-.5)*.061+.017*std::sin(a),a);p.x*=1.023;p.y*=1.017;return p;
    },skin);
    auto foil=[&](V base,V tip,double width,M m){
        f.loft(m,29,18,[&](double u,double a){
            auto c=mix(base,tip,u);double w=width*(1.-.992*std::pow(u,.65));
            return local(c+V{w*.23*std::cos(a),0,w*std::sin(a)});
        },skin);
    };
    for(double s:{-1.,1.}){
        auto c=profile(.863,s>0?.12:pi-.12);
        eye(f,c,length*.012*(shark?.91:tuna?1.33:1.85),s,{});
        for(int j=0;j<(shark?5:1);j++)
            f.sweep(M::Lip,18,7,[&](double u){
                double a=.41-1.09*u;
                return profile(.74-.018*j+.034*sq(u-.5),s>0?a:pi-a)+X*(s*.001*length);
            },[&](double){return .0026*length;},skin);
        auto q=profile(.64,s>0?-.26:pi+.26);
        int joint=f.joint(q,0,Action::Fin,0,s);
        f.loft(tuna?M::Ray:M::Ink,48,18,[&](double u,double a){
            double r=.001+.062*(1.-u);
            return q+local({s*(shark?.22:.124)*u,-.052*u+.19*r*std::cos(a),-.19*u+r*std::sin(a)});
        },[&](double t,V){return Blend{0,joint,smooth(t*3.)};});
        double span=shark?(s>0?.215:-.103):s*.165;
        foil({0,0,-.37},{0,span,-.556},.059,tuna?M::Ray:M::Ink);
        if(tuna)for(int j=0;j<8;j++){
            double z=-.14-j*.029,y=s*radius((z+.405)/.89);
            foil({0,y*.89,z},{0,y+.019*s,z-.028},.021,M::Ray);
        }
    }
    foil({0,thick*.69,.041},{0,thick+(shark?.108:.078),-.036},.116,tuna?M::Ray:M::Ink);
    foil({0,thick*.37,-.185},{0,thick*.87,-.231},.045,M::Ink);
    f.sweep(M::Lip,32,8,[&](double t){
        return profile(.916+.076*std::sin(t*pi),pi*(1+t))*1.004;
    },[&](double){return .0035*length;},skin);
}

}
