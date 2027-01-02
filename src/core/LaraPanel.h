#pragma once
#include "HairGuides.h"
#include "HairStyle.h"
#include "CharacterRecipe.h"
#include "CandleSettings.h"
#include "HairColour.h"
#include <atomic>
#include <cstdint>
#include <string>

namespace OASIS::Hair02 {
enum class Page : uint8_t {
    Style, Puff, Lift, Chaos, CurlCorrection, Density, Guides, Length, Segment, Gauge,
    Colour, Shade, Variation, Pattern, Gloss, Exposure, Mouth, Brow, Breath,
    Pose, Limits, Wind, Rain, Candles, Light,
    Shape, Export=Shape+CharacterRecipe::Count, Library, Apply, Count, Mode
};
inline constexpr const char* rowNames[]={
    "ATTACHE","BOUFFANT","RELIEF","CHAOS","CORR CRANE","DENSITE","GUIDES","LONGUEUR","SEGMENT","DIAMETRE",
    "COULEUR","NUANCE","VARIATION","MOTIF","REFLET","CONTRASTE","BOUCHE","SOURCILS","SOUFFLE",
    "POSE","LIMITES","VENT","PLUIE","BOUGIES","INTENSITE"
};
static_assert(std::size(rowNames)==unsigned(Page::Shape));
inline std::atomic_int exportStatus{0},selectedCharacter{17};
inline const char* rowName(Page page){
    if(page<Page::Shape)return rowNames[unsigned(page)];
    if(page<Page::Export)return CharacterRecipe::fields[int(page)-int(Page::Shape)].label;
    return page==Page::Export?"EXPORTER":page==Page::Library?"PERSONNAGE":"CHARGER";
}
inline Page adjacentPage(Page page,int step){
    if(page<Page::Mouth)return Page((int(page)+step+int(Page::Mouth))%int(Page::Mouth));
    // Keep the old IDs for profiles. Put Export one step above Bonnet.
    constexpr int count=int(Page::Count)-int(Page::Mouth);
    constexpr int sculpt=CharacterRecipe::Count,options=int(Page::Shape)-int(Page::Mouth);
    int row=page<Page::Shape?sculpt+int(page)-int(Page::Mouth):
            page<Page::Export?int(page)-int(Page::Shape):count-1-(int(page)-int(Page::Export));
    row=(row+step+count)%count;
    if(row<sculpt)return Page(int(Page::Shape)+row);
    if(row<sculpt+options)return Page(int(Page::Mouth)+row-sculpt);
    return Page(int(Page::Export)+count-1-row);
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
    if(p.page>=Page::Shape&&p.page<Page::Export){
        if(p.page==Page::Shape)return CharacterRecipe::cups[a];
        int value=int(a)-CharacterRecipe::steps;
        return value==0?"NEUTRE":(value>0?"PLUS ":"MOINS ")+to_string(std::abs(value));
    }
    switch(p.page){
    case Page::Library:return "LARA"+to_string(selectedCharacter.load());
    case Page::Apply:return a?"CHARGE":"DROITE";
    case Page::Export:{
        int id=exportStatus.load();
        if(id>0)return "LARA"+to_string(id)+" OK";
        return id==-1?"EN COURS":id<0?"ERREUR":"DROITE";
    }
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
