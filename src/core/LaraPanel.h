#pragma once
#include "HairScalp.h"
#include <atomic>
#include <cstdint>
#include <string>

namespace OASIS::Hair02 {
// The two axes travel together between the input and render threads.
enum class Page : uint8_t { Hair, Style, Fibre, Face, Weather, Posture, Count, Mode };
enum class Axis : uint8_t { Both, Horizontal, Vertical };
struct Panel {
    Page page;
    Axis active;
    uint8_t horizontal,vertical;
};
static_assert(sizeof(Panel)==4);
inline std::atomic<Panel> notice{Panel{Page::Count,Axis::Both,0,0}};
inline void dismiss(){notice.store({Page::Count,Axis::Both,0,0});}
struct Labels {
    std::string lr,valueLR,ud,valueUD;
};
inline Labels describe(Panel p,const Scalp& scalp,int length){
    auto tenth=[](double x){
        auto n=std::lround(x*10);
        return std::to_string(n/10)+"."+std::to_string(n%10);
    };
    using std::to_string;
    const auto a=p.horizontal,b=p.vertical;
    switch(p.page){
    case Page::Hair:
        return {"DENSITE",to_string(scalp.drawCount(a)),"LONGUEUR",tenth(100*scalp.cut(int(b)-scalp.cutRange()))+" CM"};
    case Page::Fibre:
        return {"SEGMENT",tenth(1000*scalp.cut(length)/(Scalp::grids[a]-1))+" MM","DIAMETRE",to_string(Scalp::gauges[b])+" UM"};
    case Page::Style:{
        return {"ATTACHE",a==1?"CLASSIQUE":a==2?"CYBER":"LIBRE","SOUFFLE",b?to_string(b):"SILENCE"};
    }
    case Page::Face:
        return {"BOUCHE",a?to_string(a):"AUTO","SOURCILS",b?to_string(b):"AUTO"};
    case Page::Weather:
        return {"VENT",a?"OUI":"NON","PLUIE",b?"OUI":"NON"};
    case Page::Posture:
        return {"POSE",to_string(a+1),"LIMITES",b?"OUI":"NON"};
    case Page::Mode:
        return {"LARA",a==2?"MARCHE":a==1?"FREEZE":"RAGDOLL","",""};
    default:return {};
    }
}
}
