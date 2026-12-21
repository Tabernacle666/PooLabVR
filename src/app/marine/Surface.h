#pragma once
#include "Anatomy.h"
namespace OASIS::Pelagic {
// Continuous wrap in both UV directions, including the ventral/pigmented
// boundary. The same sampler is used for the source-geometry checks.
inline V pigment(Finish m,double u,double v){
    auto rgb=palette[size_t(m)].rgb;
    V base{double(rgb>>16),double((rgb>>8)&255),double(rgb&255)};
    auto field=[&](int n){
        double a=n*u,b=n*v;
        unsigned x=unsigned(int(a)),y=unsigned(int(b));
        auto h=[&](unsigned i,unsigned j){return noise((i%n)*7919u+(j%n)*1237u);};
        double t=smooth(a-x);
        return std::lerp(std::lerp(h(x,y),h(x+1,y),t),std::lerp(h(x,y+1),h(x+1,y+1),t),smooth(b-y));
    };
    double cloud=.46*field(9)+.31*field(33)+.16*field(127)+.07*field(254);
    double fleck=field(223),a=u*tau;
    if(m==Finish::Hide){
        double belly=smooth((-std::sin(a)-.41+.42*(cloud-.5)+.145*std::sin(37*v))*8.);
        base=mix(base,{207,214,203},belly*smooth(v*3));
        if(fleck>.84&&cloud>.58)base=mix(base,{211,219,209},.49);
    }
    if(m==Finish::MantleRed||m==Finish::Web||m==Finish::Cuttle){
        double spots=smooth((field(109)+.28*field(39)-.83)*9.);
        base=mix(base,{60,11,21},spots*.63);
        base=mix(base,{247,174,128},smooth((cloud-.63)*9.)*.42);
    }
    if(m==Finish::Hide)base=mix(base,{100,121,131},smooth((cloud-.61)*10.)*.28);
    if(m==Finish::Rust||m==Finish::Steel||m==Finish::Enamel||m==Finish::Cobalt){
        double patina=smooth((cloud+.19*fleck-(m==Finish::Rust?.45:.77))*14);
        base=mix(base,{132,56,23},patina);
    }
    if(m==Finish::Teak)base=base*(.85+.15*std::sin(a*24+11*cloud));
    if(m==Finish::Cuttle||m==Finish::Crab)base=mix(base,{246,152,71},smooth((field(43)+.4*cloud-.79)*6));
    if(m==Finish::Slate||m==Finish::Thunnus||m==Finish::Stripe){
        double belly=smooth((.04-std::sin(a)+.12*std::cos(7*v)+.19*(cloud-.5))*3.4);
        base=mix(base,{194,205,209},belly);
    }
    if(m==Finish::Ink||m==Finish::Silver||m==Finish::Thunnus){
        double scale=.5+.5*std::sin(tau*114*v+std::cos(a*42));
        base=base*(.9+.16*scale);
    }
    return base*(.56+.72*cloud+.16*fleck);
}
}
