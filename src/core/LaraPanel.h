#pragma once
#include <atomic>
#include <cstdint>
#include <string>

namespace OASIS::Hair02 {
// The two axes travel together between the input and render threads.
enum class Page : uint8_t { Hair, Style, Face, Weather, Posture, Count, Mode };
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
inline Labels describe(Panel p,unsigned roots){
    using std::to_string;
    const auto a=p.horizontal,b=p.vertical;
    switch(p.page){
    case Page::Hair:
        return {"DENSITE",to_string(roots),"LONGUEUR",b==0?"COURT":b==1?"REFERENCE":"LONG"};
    case Page::Style:{
        const char* const outfit[]={"COTON","CLASSIQUE","NOEL","PRUNE","DENIM","SAPHIR"};
        return {"TENUE",outfit[a-1],"SOUFFLE",b?to_string(b):"SILENCE"};
    }
    case Page::Face:
        return {"BOUCHE",a?to_string(a):"AUTO","SOURCILS",b?to_string(b):"AUTO"};
    case Page::Weather:
        return {"VENT",a?"OUI":"NON","PLUIE",b?"OUI":"NON"};
    case Page::Posture:
        return {"POSE",to_string(a+1),"LIMITES",b?"OUI":"NON"};
    case Page::Mode:
        return {"LARA",a==2?"MARCHE":a==1?"PAUSE":"RAGDOLL","",""};
    default:return {};
    }
}
}
