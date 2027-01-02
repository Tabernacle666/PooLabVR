#pragma once
#include <atomic>
#include "Wardrobe.h"
#include <cstdint>
#include <string>

namespace OASIS::Hair02 {
// The two axes travel together between the input and render threads.
enum class Page : uint8_t { Style, Face, Weather, Posture, Breath, Count, Mode, Character };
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
inline Labels describe(Panel p){
    using std::to_string;
    const auto a=p.horizontal,b=p.vertical;
    switch(p.page){
    case Page::Style:{
        return {"HAUT",tops[a].label,"BAS",b?tops[bottomSource[b]].label:"BRUME"};
    }
    case Page::Breath:
        return {"","","SOUFFLE",b?to_string(b):"SILENCE"};
    case Page::Face:
        return {"BOUCHE",a?to_string(a):"AUTO","SOURCILS",b?to_string(b):"AUTO"};
    case Page::Weather:
        return {"VENT",a?"OUI":"NON","PLUIE",b?"OUI":"NON"};
    case Page::Posture:
        return {"POSE",to_string(a+1),"LIMITES",b?"OUI":"NON"};
    case Page::Character:
        return {"MODELE",a?"LARA18":b?"18 INDISPONIBLE":"LARA17","",""};
    case Page::Mode:
        return {"LARA",a?"MARCHE":"FREEZE","",""};
    default:return {};
    }
}
}
