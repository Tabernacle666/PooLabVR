#pragma once
#include "WorldClock.h"
#include <array>
#include <cstddef>

namespace OASIS {
enum class SceneSet : size_t {Forest,Oasis,Curvature,Shadows,StreetLamp,Hydrant,Bike,BigRed,Shuttle,Fog,Count};
inline constexpr std::array<const char*,size_t(SceneSet::Count)> SceneSetLabels{
    "FORET","OASIS","COURBURE","OMBRES","LAMPADAIRE","BORNE","MOTO","BIG RED","VAISSEAU","BRUME"
};
inline constexpr std::array<const char*,SceneSetLabels.size()> SceneSetKeys{
    "forest","oasis","curvature","shadows","street_lamp","hydrant","bike","bigred","shuttle","fog"
};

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

struct FogSettings {
    int low{-12},high{48},density{22};
    std::array<int,3> color{140,169,187};
    bool operator==(const FogSettings&)const=default;
};
struct WorldSettings {
    ScenePresence presence;
    CycleSettings cycle;
    FogSettings fog;
    bool haptics{true};
    bool operator==(const WorldSettings&)const=default;
};

class PresenceMenu {
    WorldSettings settings_;
    size_t selected_{};
    bool open_{},verticalReady_{true},horizontalReady_{true};
public:
    static constexpr size_t Day=SceneSetLabels.size(), Night=Day+1, Dark=Day+2;
    static constexpr size_t Period=Day+3, Pause=Day+4, Haptics=Day+5, FogLow=Day+6, FogHigh=Day+7, FogDensity=Day+8, FogRed=Day+9, Count=Day+12;

    void Update(bool pagePressed,float stickY,float stickX,bool changePressed){
        if(pagePressed){open_=!open_;verticalReady_=horizontalReady_=false;return;}
        if(!open_)return;
        if(std::abs(stickY)<=.30f)verticalReady_=true;
        if(std::abs(stickX)<=.30f)horizontalReady_=true;
        if(verticalReady_&&std::abs(stickY)>.60f){
            if(stickY>.60f&&selected_>0)--selected_;
            if(stickY<-.60f&&selected_+1<Count)++selected_;
            verticalReady_=horizontalReady_=false;
        }
        if(horizontalReady_&&std::abs(stickX)>.60f){
            const int direction=stickX>0.f?1:-1;
            if(selected_>=Day&&selected_<=Dark)settings_.cycle.AdjustShare(selected_-Day,direction);
            if(selected_==Period)settings_.cycle.seconds=std::clamp(settings_.cycle.seconds+direction*30,30,86400);
            if(selected_==FogLow)settings_.fog.low=std::clamp(settings_.fog.low+direction,-500,settings_.fog.high-1);
            if(selected_==FogHigh)settings_.fog.high=std::clamp(settings_.fog.high+direction,settings_.fog.low+1,1000);
            if(selected_==FogDensity)settings_.fog.density=std::clamp(settings_.fog.density+direction,0,300);
            if(selected_>=FogRed){
                auto& channel=settings_.fog.color[selected_-FogRed];
                channel=std::clamp(channel+direction*5,0,255);
            }
            horizontalReady_=false;
        }
        if(!changePressed)return;
        if(selected_<Day)settings_.presence.enabled[selected_]=!settings_.presence.enabled[selected_];
        if(selected_==Pause)settings_.cycle.paused=!settings_.cycle.paused;
        if(selected_==Haptics)settings_.haptics=!settings_.haptics;
    }
    void SetSettings(const WorldSettings& settings){settings_=settings;}
    const WorldSettings& Settings()const{return settings_;}
    const ScenePresence& Presence()const{return settings_.presence;}
    size_t Selected()const{return selected_;}
    bool Open()const{return open_;}
    bool operator==(const PresenceMenu&)const=default;
};
}
