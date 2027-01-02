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
    Shape, Export=Shape+CharacterRecipe::Count, Library, Apply, Details,
    Generate, Faces, SaveFace, Iris, LipColour, Complexion, Elf, DeleteFace, Count, Mode
};
inline constexpr const char* rowNames[]={
    "ATTACHE","BOUFFANT","RELIEF","CHAOS","CORR CRANE","DENSITE","GUIDES","LONGUEUR","SEGMENT","DIAMETRE",
    "COULEUR","NUANCE","VARIATION","MOTIF","REFLET","CONTRASTE","BOUCHE","SOURCILS","SOUFFLE",
    "POSE","LIMITES","VENT","PLUIE","BOUGIES","INTENSITE"
};
static_assert(std::size(rowNames)==unsigned(Page::Shape));
inline std::atomic_int exportStatus{0},selectedCharacter{17};
inline std::atomic_bool showDetails{false};
inline constexpr const char* faceRows[]={
    "GENERER","VISAGES","ENREGISTRER","YEUX","LEVRES","PEAU","OREILLES ELFE","EFFACER"
};
static_assert(std::size(faceRows)==int(Page::Count)-int(Page::Generate));
inline const char* rowName(Page page){
    if(page>=Page::Generate)return faceRows[int(page)-int(Page::Generate)];
    if(page<Page::Shape)return rowNames[unsigned(page)];
    if(page<Page::Export)return CharacterRecipe::fields[int(page)-int(Page::Shape)].label;
    if(page==Page::Details)return "DETAILS";
    return page==Page::Export?"EXPORTER":page==Page::Library?"PERSONNAGE":"CHARGER";
}
inline Page adjacentPage(Page page,int step){
    if(page<Page::Mouth)return Page((int(page)+step+int(Page::Mouth))%int(Page::Mouth));
    if(page>=Page::Generate){
        constexpr int n=int(std::size(faceRows));
        return Page(int(Page::Generate)+(int(page)-int(Page::Generate)+step+n)%n);
    }
    // Stable profile IDs. Group the public fields by feature, then expose
    // independent adjustments in the same panel when Details is enabled.
    using R=CharacterRecipe;
    static constexpr auto order=[]{
        std::array<Page,int(Page::Generate)-int(Page::Mouth)-(R::Count-R::Jaw)> out{};
        unsigned i=0;
        auto field=[&](int k){out[i++]=Page(int(Page::Shape)+k);};
        for(int k:{R::Cup,R::Projection,R::Separation,R::Drop})field(k);
        out[i++]=Page::Details;
        for(int k=0;k<R::Jaw;k++)if(!R::primary(k))field(k);
        for(int k=int(Page::Mouth);k<int(Page::Shape);k++)out[i++]=Page(k);
        for(Page p:{Page::Apply,Page::Library,Page::Export})out[i++]=p;
        return out;
    }();
    constexpr int count=int(order.size());
    int row=int(std::find(order.begin(),order.end(),page)-order.begin());
    bool details=showDetails.load();
    int dir=step<0?-1:1;
    while(step){
        row=(row+dir+count)%count;
        auto p=order[row];
        if(!details&&p>=Page::Shape&&p<Page::Export&&!R::primary(int(p)-int(Page::Shape)))continue;
        step-=dir;
    }
    return order[row];
}
// Publish a coherent selection, value and slider position to both eyes.
struct Panel {
    Page page=Page::Count;
    uint8_t value=0,position=0,last=0;
};
static_assert(sizeof(Panel)==4);
inline float referencePosition(Panel p){
    if(!p.last)return -1.f;
    int n=0;
    if(p.page>=Page::Shape&&p.page<Page::Export){
        int k=int(p.page)-int(Page::Shape);
        n=CharacterRecipe{}.values[k]-CharacterRecipe::low(k);
    }else switch(p.page){
    case Page::Style:n=HairStyle::Classic;break;
    case Page::Puff:case Page::Length:case Page::Shade:case Page::Exposure:case Page::Light:n=p.last/2;break;
    case Page::Density:n=Scalp::middle;break;
    case Page::Guides:n=GuideBank::middle;break;
    case Page::Segment:n=p.last;break;
    case Page::Gauge:n=Scalp::normalGauge;break;
    case Page::Breath:n=2;break;
    case Page::Limits:n=1;break;
    case Page::Candles:n=Social::CandleSettings::Ballet;break;
    default:break;
    }
    return float(n)/p.last;
}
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
        if(p.page==Page::Shape)return int(a)==CharacterRecipe::reference-CharacterRecipe::low(0)?"JJ LARA17":CharacterRecipe::cups[a];
        int value=int(a)-CharacterRecipe::range;
        return value==0?"LARA17":(value>0?"PLUS ":"MOINS ")+to_string(std::abs(value));
    }
    switch(p.page){
    case Page::Generate:return p.value?"PREV   NOUVEAU":"DROITE";
    case Page::Faces:return a==255?"ESSAI":a?"VISAGE"+to_string(a):"LARA17";
    case Page::Iris:return FaceLook::eyes[a];
    case Page::LipColour:return FaceLook::mouths[a];
    case Page::Complexion:return FaceLook::skins[a];
    case Page::Elf:return percent();
    case Page::SaveFace:case Page::DeleteFace:{
        using enum FaceStatus;
        switch(FaceStatus(p.position)){
        case Saving:case Removing:return "EN COURS";
        case Saved:return "VISAGE"+to_string(a)+" OK";
        case Already:return a?"DEJA VISAGE"+to_string(a):"LARA17";
        case Removed:return "EFFACE";
        case Error:return "ERREUR";
        case Full:return "PLEIN";
        case Confirm:return "CONFIRMER "+to_string(a);
        case NoSlot:return "NON ENREGISTRE";
        default:return p.page==Page::SaveFace?"DROITE":a?"VISAGE"+to_string(a):"NON ENREGISTRE";
        }
    }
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
