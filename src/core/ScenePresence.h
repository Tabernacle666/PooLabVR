#pragma once
#include <array>
#include <cstddef>

namespace OASIS {
enum class SceneSet : size_t {Forest,Oasis,Curvature,Count};
inline constexpr std::array<const char*,size_t(SceneSet::Count)> SceneSetLabels{"FORET","OASIS","COURBURE"};

struct ScenePresence {
    std::array<bool,SceneSetLabels.size()> enabled=[]{
        std::array<bool,SceneSetLabels.size()> values{};
        values.fill(true);
        values[size_t(SceneSet::Curvature)]=false;
        return values;
    }();
    bool Has(SceneSet set)const{return enabled[size_t(set)];}
    bool operator==(const ScenePresence&)const=default;
};

class PresenceMenu {
    ScenePresence presence_;
    size_t selected_{};
    bool open_{},stickReady_{true};
public:
    void Update(bool pagePressed,float stickY,bool changePressed){
        if(pagePressed){open_=!open_;stickReady_=false;return;}
        if(!open_)return;
        if(stickY>=-.30f&&stickY<=.30f)stickReady_=true;
        if(stickReady_&&(stickY<-.60f||stickY>.60f)){
            if(stickY>.60f&&selected_>0)--selected_;
            if(stickY<-.60f&&selected_+1<presence_.enabled.size())++selected_;
            stickReady_=false;
        }
        if(changePressed)presence_.enabled[selected_]=!presence_.enabled[selected_];
    }
    const ScenePresence& Presence()const{return presence_;}
    size_t Selected()const{return selected_;}
    bool Open()const{return open_;}
    bool operator==(const PresenceMenu&)const=default;
};
}
