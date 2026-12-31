#pragma once
#include "HairScalp.h"
#include "HairStyle.h"
#include "CandleSettings.h"
#include "HairColour.h"
#include <atomic>
#include <cstdint>
#include <string>

namespace OASIS::Hair02 {
// The two axes travel together between the input and render threads.
enum class Page : uint8_t { Hair, Style, Fibre, Colour, Pattern, Finish, Face, Weather, Posture, Candles, Count, Mode };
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
inline Labels describe(Panel p,const Scalp& scalp,int length,unsigned style=HairStyle::Classic){
    auto tenth=[](double x){
        auto n=std::lround(x*10);
        return std::to_string(n/10)+"."+std::to_string(n%10);
    };
    using std::to_string;
    const auto a=p.horizontal,b=p.vertical;
    switch(p.page){
    case Page::Hair:
        return {"DENSITE",to_string(scalp.drawCount(a)*HairStyle::fibres(style)),"LONGUEUR",tenth(100*scalp.cut(int(b)-scalp.cutRange()))+" CM"};
    case Page::Fibre:
        return {"SEGMENT",tenth(1000*scalp.cut(length)/(Scalp::grids[a]-1))+" MM","DIAMETRE",to_string(Scalp::gauges[b])+" UM"};
    case Page::Style:{
        return {"ATTACHE",HairStyle::choices[a].label,"SOUFFLE",b?to_string(b):"SILENCE"};
    }
    case Page::Colour:
        return {"COULEUR",HairColour::ramps[a].name,"NUANCE",
            b==HairColour::neutral?"NATUREL":b<HairColour::neutral?"FONCE "+to_string(HairColour::neutral-b):"CLAIR "+to_string(b-HairColour::neutral)};
    case Page::Pattern:
        return {"VARIATION",to_string(100*a/HairColour::steps)+"%","MOTIF",
            !b?"CHAOS":b==HairColour::steps?"VAGUES":to_string(100*b/HairColour::steps)+"% VAGUE"};
    case Page::Finish:{
        int ev=int(b)-HairColour::zeroEV;
        return {"REFLET",!a?"MAT":a==HairColour::steps?"GLOSSY":to_string(100*a/HairColour::steps)+"%",
            "CONTRASTE",!ev?"NEUTRE":(ev<0?"-":"")+tenth(double(std::abs(ev))/HairColour::thirds)+" EV"};
    }
    case Page::Face:
        return {"BOUCHE",a?to_string(a):"AUTO","SOURCILS",b?to_string(b):"AUTO"};
    case Page::Weather:
        return {"VENT",a?"OUI":"NON","PLUIE",b?"OUI":"NON"};
    case Page::Posture:
        return {"POSE",to_string(a+1),"LIMITES",b?"OUI":"NON"};
    case Page::Candles:{
        using C=Social::CandleSettings;
        int ev=int(b)-C::neutral;
        return {"BOUGIES",C::labels[a],"INTENSITE",!ev?"NEUTRE":
            (ev<0?"-":"+")+tenth(double(std::abs(ev))/C::thirds)+" EV"};
    }
    case Page::Mode:
        return {"LARA",a==2?"MARCHE":a==1?"FREEZE":"RAGDOLL","",""};
    default:return {};
    }
}
}
