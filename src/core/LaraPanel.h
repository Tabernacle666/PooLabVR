#pragma once
#include "HairGuides.h"
#include "HairStyle.h"
#include "CandleSettings.h"
#include "HairColour.h"
#include <atomic>
#include <cstdint>
#include <string>

namespace OASIS::Hair02 {
enum class Page : uint8_t {
    Style, Puff, Lift, Chaos, CurlCorrection, Density, Guides, Length, Segment, Gauge,
    Colour, Shade, Variation, Pattern, Gloss, Exposure, Mouth, Brow, Breath,
    Pose, Limits, Wind, Rain, Candles, Light, Count, Mode
};
inline constexpr const char* rowNames[]={
    "ATTACHE","BOUFFANT","RELIEF","CHAOS","CORR CRANE","DENSITE","GUIDES","LONGUEUR","SEGMENT","DIAMETRE",
    "COULEUR","NUANCE","VARIATION","MOTIF","REFLET","CONTRASTE","BOUCHE","SOURCILS","SOUFFLE",
    "POSE","LIMITES","VENT","PLUIE","BOUGIES","INTENSITE"
};
static_assert(std::size(rowNames)==unsigned(Page::Count));
inline Page adjacentPage(Page page,int step){
    constexpr int count=int(Page::Count);
    return Page((int(page)+step+count)%count);
}
// Publish a coherent selection, value and slider position to both eyes.
struct Panel {
    Page page=Page::Count;
    uint8_t value=0,position=0,last=0;
};
static_assert(sizeof(Panel)==4);
inline std::atomic<Panel> notice{Panel{}};
inline void dismiss(){notice.store(Panel{});}
inline std::string describe(Panel p,const Scalp& scalp,int length){
    using std::to_string;
    auto tenth=[](double x){
        auto n=std::lround(x*10);
        return std::to_string(n/10)+"."+std::to_string(n%10);
    };
    auto exposure=[&](int ev,int thirds){
        return !ev?std::string("NEUTRE"):(ev<0?"-":"")+tenth(double(std::abs(ev))/thirds)+" EV";
    };
    unsigned a=p.value;
    auto percent=[&](){return to_string(100*p.position/p.last)+"%";};
    using C=Social::CandleSettings;
    switch(p.page){
    case Page::Style:return HairStyle::choices[a].label;
    case Page::Chaos:return HairStyle::shapes[a];
    case Page::CurlCorrection:return a?percent():"OFF";
    case Page::Lift:{
        auto n=std::lround(100*HairStyle::reliefScale(a));
        return "X"+to_string(n/100)+"."+to_string((n/10)%10)+to_string(n%10);
    }
    case Page::Puff:case Page::Variation:return percent();
    case Page::Density:return to_string(a+1)+"/"+to_string(Scalp::levels)+" "+to_string(scalp.drawCount(a));
    case Page::Guides:return to_string(a+1)+"/"+to_string(GuideBank::levels)+" "+to_string(GuideBank::sizes[a]);
    case Page::Length:return tenth(100*scalp.cut(int(a)-scalp.cutRange()))+" CM";
    case Page::Segment:return tenth(1000*scalp.cut(length)/(Scalp::grids[a]-1))+" MM";
    case Page::Gauge:return to_string(Scalp::gauges[a])+" UM";
    case Page::Breath:return a?to_string(a):"SILENCE";
    case Page::Colour:return HairColour::ramps[a].name;
    case Page::Shade:return a==HairColour::neutral?"NATUREL":a<HairColour::neutral?"FONCE "+to_string(HairColour::neutral-a):"CLAIR "+to_string(a-HairColour::neutral);
    case Page::Pattern:return !a?"CHAOS":a==HairColour::steps?"VAGUES":percent()+" VAGUE";
    case Page::Gloss:return !a?"MAT":a==HairColour::steps?"GLOSSY":percent();
    case Page::Exposure:return exposure(int(a)-HairColour::zeroEV,HairColour::thirds);
    case Page::Mouth:case Page::Brow:return a?to_string(a):"AUTO";
    case Page::Pose:return to_string(a+1);
    case Page::Candles:return C::labels[a];
    case Page::Light:return exposure(int(a)-C::neutral,C::thirds);
    case Page::Mode:return a==2?"MARCHE":a==1?"FREEZE":"RAGDOLL";
    default:return a?"ON":"OFF";
    }
}
}
