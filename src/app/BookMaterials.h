#pragma once
#include <array>
#include <cmath>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace OASIS::Paper {
enum class Grain { Authored, Papyrus, Fine, Newsprint, Coated, Board, Weave };
struct Stock {
    float grammage=.085f; // kg/m²
    float caliper=.019f/171.f,flexibility=1.f,tearWork=.0035f,roughness=.87f;
    float normalDrag=1.17f,edgeDrag=.065f,airDensity=1.225f;
    // Linear RGB multiplication of the printed image. Transmission is
    // diffuse backlighting, NOT alpha coverage or transparent geometry.
    std::array<float,3> tint{1.f,1.f,1.f};
    float transmission=0.f,relief=0.f,fibreScale=1.f;
    float soundPitch=1.f,soundGain=1.f;
    Grain grain=Grain::Authored;
};
struct Binding {
    std::array<float,3> tint{1.f,1.f,1.f};
    float boardThickness=.0065f,roughness=.73f,relief=1.f;
    bool authoredLeather=true,gilt=true;
    Grain grain=Grain::Authored;
};
inline constexpr std::array StockNames{
    "laid-rag","papyrus","bible","newsprint","coated","card"};
inline constexpr std::array BindingNames{
    "leather-havana","leather-green","leather-burgundy","leather-black",
    "cloth-green","cloth-blue","cardboard"};
// Starting recipes for sensorimotor tuning. These are not measurements
// of a particular historical specimen. Overrides belong to the edition.
inline std::optional<Stock> StockRecipe(std::string_view name){
    Stock s;
    if(name=="laid-rag")return s;
    if(name=="papyrus"){
        s.grammage=.140f;s.caliper=.00024f;s.flexibility=.48f;s.tearWork=.0048f;s.roughness=.94f;
        s.tint={.92f,.81f,.66f};s.transmission=.025f;s.relief=.6f;
        s.fibreScale=1.8f;s.soundPitch=.83f;s.soundGain=1.15f;s.grain=Grain::Papyrus;
    }else if(name=="bible"){
        s.grammage=.032f;s.caliper=.000043f;s.flexibility=1.42f;s.tearWork=.0022f;s.roughness=.76f;
        s.tint={1.10f,1.24f,1.54f};s.transmission=.24f;s.relief=.12f;
        s.fibreScale=.48f;s.soundPitch=1.32f;s.soundGain=.62f;s.grain=Grain::Fine;
    }else if(name=="newsprint"){
        s.grammage=.047f;s.caliper=.000069f;s.flexibility=1.18f;s.tearWork=.0020f;s.roughness=.95f;
        s.tint={.80f,.89f,1.13f};s.transmission=.10f;s.relief=.24f;
        s.fibreScale=1.22f;s.soundPitch=1.12f;s.soundGain=.92f;s.grain=Grain::Newsprint;
    }else if(name=="coated"){
        s.grammage=.115f;s.caliper=.00010f;s.flexibility=.76f;s.tearWork=.0040f;s.roughness=.30f;
        s.tint={1.13f,1.29f,1.72f};s.transmission=.03f;s.relief=.04f;
        s.fibreScale=.28f;s.soundPitch=.92f;s.soundGain=.85f;s.grain=Grain::Coated;
    }else if(name=="card"){
        s.grammage=.260f;s.caliper=.00034f;s.flexibility=.24f;s.tearWork=.012f;s.roughness=.88f;
        s.tint={.90f,.83f,.72f};s.transmission=0.f;s.relief=.35f;
        s.fibreScale=1.12f;s.soundPitch=.66f;s.soundGain=1.28f;s.grain=Grain::Board;
    }else return std::nullopt;
    return s;
}
inline std::optional<Binding> BindingRecipe(std::string_view name){
    Binding b;
    if(name=="leather-havana")return b;
    if(name=="leather-green"){b.tint={.26f,1.42f,.52f};b.roughness=.69f;}
    else if(name=="leather-burgundy"){b.tint={1.18f,.38f,.68f};b.roughness=.71f;}
    else if(name=="leather-black"){b.tint={.18f,.26f,.42f};b.roughness=.66f;}
    else if(name=="cloth-green"||name=="cloth-blue"){
        b.authoredLeather=b.gilt=false;b.grain=Grain::Weave;
        b.tint=name=="cloth-green"?std::array{.045f,.12f,.065f}:std::array{.045f,.073f,.18f};
        b.boardThickness=.0028f;b.roughness=.90f;b.relief=.72f;
    }else if(name=="cardboard"){
        b.authoredLeather=b.gilt=false;b.grain=Grain::Board;b.tint={.34f,.20f,.105f};
        b.boardThickness=.0016f;b.roughness=.94f;b.relief=.50f;
    }else return std::nullopt;
    return b;
}
inline bool ValidStock(const Stock& s){
    return std::isfinite(s.caliper)&&s.caliper>0.f&&
           std::isfinite(s.grammage)&&s.grammage>0.f&&
           std::isfinite(s.flexibility)&&s.flexibility>0.f&&
           std::isfinite(s.tearWork)&&s.tearWork>0.f&&
           std::isfinite(s.roughness)&&s.roughness>=0.f&&s.roughness<=1.f;
}
// Five optional edition-specific overrides in the original order. A dash
// retains the named recipe's value. No silent fallback for invalid recipes.
inline bool OverrideStock(Stock& stock,std::string_view values){
    Stock candidate=stock;
    std::istringstream input{std::string(values)};input.imbue(std::locale::classic());
    for(float* field:{&candidate.caliper,&candidate.grammage,&candidate.flexibility,
                      &candidate.tearWork,&candidate.roughness}){
        std::string token;
        if(!(input>>token))return false;
        if(token=="-")continue;
        std::istringstream number(token);number.imbue(std::locale::classic());
        char extra;
        if(!(number>>*field)||(number>>extra))return false;
    }
    std::string extra;
    if(input>>extra||!ValidStock(candidate))return false;
    stock=candidate;return true;
}
inline float BlockDepth(const Stock& stock,unsigned leaves){
    // The two endpapers remain even when all the printed leaves are removed.
    return stock.caliper*(float(leaves)+2.f);
}
}
