#pragma once
#include "PhosphorOrbit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace OASIS::OrbitPreview {
// ORBIT-01: UI-only catalogue. Never write these drafts to the world or OrbitProfile.
enum Visual : uint32_t { Overview, Graph, Spatial, Wave, Optical, Geometry, Weather, Dial };
struct Entry {
    const char* label;
    OrbitFeature feature;
    float minimum, maximum, step, factory;
    Visual visual;
    const char* detail, *hint, *unit;
};
using F=OrbitFeature;
inline constexpr Entry perfGlobal[]={
    {"FRAMETIME",F::None,0,0,0,0,Graph,"FRAME INTERVAL","LIVE IN PHASE 2","MS"},
    {"FPS",F::None,0,0,0,0,Dial,"CADENCE RENDU","MESURE EXISTANTE",""},
    {"RENDER",F::None,0,0,0,0,Dial,"RENDU / CIBLE","MESURE EXISTANTE",""},
    {"HEADROOM",F::None,0,0,0,0,Dial,"MARGE RENDU","MESURE EXISTANTE",""}};
inline constexpr Entry perfGpu[]={
    {"GPU MS",F::None,0,0,0,0,Graph,"TEMPS GPU","NON CONNECTE","MS"},
    {"DIRECT COMPUTE",F::None,0,0,0,0,Graph,"FILES GPU","NON CONNECTE","MS"},
    {"VRAM",F::None,0,0,0,0,Overview,"MEMOIRE GPU","NON CONNECTE",""}};
inline constexpr Entry perfScene[]={
    {"OBJETS",F::None,0,0,0,0,Geometry,"OBJETS VISIBLES","NON CONNECTE",""},
    {"TRIANGLES",F::None,0,0,0,0,Geometry,"TRIANGLES","NON CONNECTE",""},
    {"INSTANCES",F::None,0,0,0,0,Geometry,"INSTANCES","NON CONNECTE",""}};
inline constexpr Entry resolution[]={
    {"DLSS SCALE",F::DlssScale,50,100,1,100,Optical,"RESOLUTION INTERNE","PIXELS VARIENT","%"}};
inline constexpr Entry image[]={
    {"ANTICRENELAGE",F::Antialiasing,0,3,1,0,Optical,"CONTOURS IMAGE","NATIF / FXAA",""},
    {"OMBRAGE PERIPH",F::PeripheralShading,0,1,1,0,Spatial,"CHAMP VISUEL","AUTO / 1X1",""}};
inline constexpr Entry lighting[]={
    {"REFLETS DE SCENE",F::SceneReflections,0,2,1,0,Optical,"REFLETS SURFACE","COMPLET A AMB",""},
    {"OMBRES SOLEIL",F::SolarVisibility,0,2,1,0,Spatial,"SOLEIL / OBJET","DXR OU ADAPT",""}};
inline constexpr Entry atmosphere[]={
    {"FOG DENSITY",F::FogDensity,0,.4f,.01f,.1f,Optical,"TRANSMISSION","DENSITE BRUME",""},
    {"BRUME FORET",F::ForestFog,0,100,5,20,Optical,"BRUME LOCALE","INTENSITE","%"},
    {"GRIS BRUME",F::ForestFogTone,0,100,5,50,Optical,"TEINTE BRUME","CLAIR / SOMBRE","%"},
    {"CONTRASTE BRUME",F::ForestFogContrast,0,100,5,75,Optical,"CONTRASTE","DOUX / MARQUE","%"},
    {"BRUME ALTITUDE",F::ForestFogAltitude,0,4,.1f,0,Spatial,"HAUTEUR AU SOL","COUPE VERTICALE","M"}};
inline constexpr Entry wind[]={
    {"METEO RAYON",F::WeatherRadius,3,112,1,42,Spatial,"RAYON PHYSIQUE","FONDU AUDIO","M"},
    {"METEO INTENSITE",F::WeatherIntensity,0,100,5,18,Weather,"CONSIGNE MAX","INTENSITE REELLE","%"},
    {"CYCLE",F::None,0,100,5,50,Wave,"PERIODE METEO","A RACCORDER","%"}};
inline constexpr Entry precipitation[]={
    {"PLUIE",F::WeatherRain,0,100,5,0,Weather,"DENSITE PLUIE","PRECIPITATION","%"},
    {"NEIGE",F::WeatherSnow,0,100,5,0,Weather,"DENSITE NEIGE","PRECIPITATION","%"}};
inline constexpr Entry forest[]={
    {"ROSEE",F::ForestDew,0,100,5,35,Optical,"HUMIDITE","FEUILLES","%"},
    {"MICROFAUNE",F::ForestInsects,0,100,5,40,Weather,"ACTIVITE","MICROFAUNE","%"},
    {"BARK SPECULAR",F::ForestBarkSpecular,0,100,5,20,Optical,"REFLET ECORCE","SEC / HUMIDE","%"}};
inline constexpr Entry sky[]={
    {"LUNE TEINTE",F::MoonTint,0,100,5,50,Optical,"CENDRE / BLEU","TEINTE LUNAIRE","%"},
    {"CYCLE JOUR NUIT",F::None,0,100,5,50,Wave,"CYCLE DU CIEL","A RACCORDER","%"},
    {"HEURE",F::None,0,24,.25f,12,Spatial,"HEURE DU MONDE","A RACCORDER","H"}};
inline constexpr Entry membrane[]={
    {"MOTIF SPEED",F::PatternSpeed,0,3,.1f,.8f,Wave,"VITESSE MOTIF","DEPLACEMENT","X"},
    {"OPACITY",F::Opacity,0,45,1,5,Optical,"TRANSMISSION","OPACITE","%"},
    {"DEFORMATION",F::Deformation,0,20,1,8,Geometry,"REFRACTION","DEFORMATION","PX"},
    {"SUN GLITTER",F::Glitter,0,200,5,155,Optical,"LOBE LUMINEUX","INTENSITE","%"},
    {"GLITTER WIDTH",F::GlitterWidth,5,35,1,28,Spatial,"ANGLE DU LOBE","OUVERTURE","DEG"},
    {"WAVE STRENGTH",F::WaveStrength,0,200,5,100,Wave,"AMPLITUDE","ONDE MEMBRANE","%"},
    {"WAVE SPEED",F::WaveSpeed,.25f,2.5f,.05f,1,Wave,"PROPAGATION","VITESSE ONDE","X"},
    {"WAVE DAMPING",F::WaveDuration,.25f,2,.05f,1.05f,Wave,"AMORTISSEMENT","DUREE DE VAGUE","S"}};
inline constexpr Entry audio[]={
    {"VOLUME VENT",F::None,0,100,5,100,Wave,"VOLUME VENT","A RACCORDER","%"},
    {"VOLUME PLUIE",F::None,0,100,5,100,Wave,"VOLUME PLUIE","A RACCORDER","%"},
    {"FONDU SPATIAL",F::None,0,30,1,17,Spatial,"PORTEE AUDIO","A RACCORDER","M"}};
inline constexpr Entry inspect[]={
    {"ASSET",F::None,0,0,0,0,Geometry,"IDENTITE ASSET","VISER UN OBJET",""},
    {"POS JOUEUR",F::None,0,0,0,0,Spatial,"POSITION JOUEUR","NON CONNECTE",""},
    {"POS ASSET",F::None,0,0,0,0,Spatial,"POSITION ASSET","NON CONNECTE",""},
    {"DISTANCE",F::None,0,0,0,0,Spatial,"DISTANCE CIBLE","NON CONNECTE","M"}};
inline constexpr Entry transform[]={
    {"POSITION X",F::None,-10,10,.1f,0,Geometry,"AXE X","ESPACE MONDE","M"},
    {"POSITION Y",F::None,-10,10,.1f,0,Geometry,"AXE Y","ESPACE MONDE","M"},
    {"POSITION Z",F::None,-10,10,.1f,0,Geometry,"AXE Z","ESPACE MONDE","M"},
    {"ROTATION X",F::None,-180,180,5,0,Geometry,"ROTATION X","PIVOT","DEG"},
    {"ROTATION Y",F::None,-180,180,5,0,Geometry,"ROTATION Y","PIVOT","DEG"},
    {"ROTATION Z",F::None,-180,180,5,0,Geometry,"ROTATION Z","PIVOT","DEG"},
    {"ECHELLE",F::None,.1f,3,.1f,1,Geometry,"ECHELLE OBJET","PIVOT","X"}};
inline constexpr Entry material[]={
    {"COULEUR",F::None,0,100,5,50,Optical,"TEINTE SURFACE","A RACCORDER","%"},
    {"RUGOSITE",F::None,0,100,5,50,Optical,"LOBE SPECULAIRE","A RACCORDER","%"},
    {"REFLEXION",F::None,0,100,5,50,Optical,"REFLET SURFACE","A RACCORDER","%"},
    {"EMISSIVITE",F::None,0,100,5,0,Optical,"EMISSION","A RACCORDER","%"}};
inline constexpr Entry building[]={
    {"SALLE",F::None,0,0,0,0,Geometry,"PORTEE SALLE","COLOR EXISTANT",""},
    {"ETAGE",F::None,0,0,0,0,Geometry,"PORTEE ETAGE","COLOR EXISTANT",""},
    {"EDIFICE",F::None,0,0,0,0,Geometry,"PORTEE EDIFICE","COLOR EXISTANT",""},
    {"REGENERER",F::None,0,0,0,0,Geometry,"REGENERATION","COLOR EXISTANT",""},
    {"CANNER",F::None,0,0,0,0,Geometry,"CANNER","COLOR EXISTANT",""},
    {"DECANNER",F::None,0,0,0,0,Geometry,"DECANNER","COLOR EXISTANT",""},
    {"VARIANTE",F::None,1,99,1,1,Geometry,"VARIANTE","COLOR EXISTANT",""},
    {"FIX ROOM",F::None,0,0,0,0,Geometry,"FIX ROOM","COLOR EXISTANT",""}};
inline constexpr Entry plaster[]={
    {"JOINT",F::None,0,0,0,0,Geometry,"INSPECTION","COLOR EXISTANT",""},
    {"QUALITE",F::None,1,3,1,2,Geometry,"QUALITE JOINT","COLOR EXISTANT",""},
    {"VALIDATION",F::None,0,0,0,0,Geometry,"VALIDER JOINT","COLOR EXISTANT",""}};
struct Group {const char* label;std::span<const Entry> entries;Visual visual;};
inline constexpr Group perfGroups[]={{"GLOBAL",perfGlobal,Dial},{"GPU",perfGpu,Graph},{"SCENE",perfScene,Geometry}};
inline constexpr Group graphicsGroups[]={{"RESOLUTION",resolution,Optical},{"IMAGE",image,Optical},{"LIGHTING",lighting,Spatial}};
inline constexpr Group weatherGroups[]={{"ATMOSPHERE",atmosphere,Optical},{"WIND",wind,Weather},{"PRECIPITATION",precipitation,Weather},{"FOREST",forest,Spatial},{"SKY",sky,Spatial},{"MEMBRANE",membrane,Wave},{"AUDIO",audio,Wave}};
inline constexpr Group editorGroups[]={{"INSPECT",inspect,Geometry},{"TRANSFORM",transform,Geometry},{"MATERIAL",material,Optical},{"BUILDING",building,Geometry},{"PLASTER",plaster,Geometry}};
struct Root {const char* label;std::span<const Group> groups;Visual visual;};
inline constexpr Root roots[]={{"PERFORMANCE",perfGroups,Dial},{"GRAPHICS",graphicsGroups,Optical},{"WEATHER",weatherGroups,Weather},{"EDITOR",editorGroups,Geometry}};
struct Draft {float live{};std::optional<float> custom;bool initialized{};int snap{};};
class Shell {
    unsigned level_{1},root_{},group_{},cursor_{},view_{};
    Draft drafts_[4][8][12]{};
public:
    unsigned Level()const{return level_;}
    unsigned RootIndex()const{return level_==1?cursor_:root_;}
    const Root& CurrentRoot()const{return roots[RootIndex()];}
    const Group* CurrentGroup()const{
        if(level_==1)return nullptr;
        const auto i=level_==2?cursor_:group_;
        return i<CurrentRoot().groups.size()?&CurrentRoot().groups[i]:nullptr;
    }
    const Entry* CurrentEntry()const{
        const auto* g=CurrentGroup();
        return level_==3&&g&&cursor_<g->entries.size()?&g->entries[cursor_]:nullptr;
    }
    unsigned Count()const{return level_==1?4u:level_==2?unsigned(CurrentRoot().groups.size()+1):unsigned(CurrentGroup()->entries.size()+1);}
    unsigned Cursor()const{return cursor_;}
    unsigned View()const{return view_;}
    Visual Kind()const{
        if(const auto* e=CurrentEntry())return e->visual;
        if(const auto* g=CurrentGroup())return g->visual;
        return CurrentRoot().visual;
    }
    unsigned ViewCount()const{
        return Kind()==Dial||Kind()==Graph?2u:RootIndex()==1u?3u:2u; // Views are context-owned; no hardcoded global AUX cycle.
    }
    const char* Label(unsigned i)const{
        if(level_==1)return roots[i].label;
        if(i==Count()-1)return "RETOUR";
        if(level_==2)return CurrentRoot().groups[i].label;
        return CurrentGroup()->entries[i].label;
    }
    void Move(int delta){
        const auto n=int(Count());cursor_=unsigned(((int(cursor_)+delta)%n+n)%n);view_=0;
    }
    void Click(){
        if(level_>1&&cursor_==Count()-1){
            cursor_=level_==3?group_:root_;--level_;view_=0;
        }else if(level_==1){root_=cursor_;level_=2;cursor_=view_=0;}
        else if(level_==2){group_=cursor_;level_=3;cursor_=view_=0;}
    }
    void NextView(){view_=(view_+1)%ViewCount();}
    Draft* CurrentDraft(){
        const auto* e=CurrentEntry();if(!e||e->step<=0)return nullptr;
        auto& d=drafts_[root_][group_][cursor_];
        if(!d.initialized){d.live=e->factory;d.initialized=true;}
        return &d;
    }
    void Drop(){if(auto* d=CurrentDraft())d->snap=0;}
    void Adjust(int delta){
        const auto* e=CurrentEntry();auto* d=CurrentDraft();if(!d||!delta)return;
        const int dir=delta>0?1:-1;
        const int count=std::abs(delta)-(d->snap==dir?1:0);
        d->snap=0;if(!count)return;
        const float target=std::clamp(e->minimum+(std::round((d->live-e->minimum)/e->step)+float(dir*count))*e->step,e->minimum,e->maximum);
        float next=target;
        auto crosses=[&](float v){return dir>0?d->live<v&&v<=target:d->live>v&&v>=target;};
        if(crosses(e->factory))next=e->factory;
        if(d->custom&&crosses(*d->custom)&&std::abs(*d->custom-d->live)<=std::abs(next-d->live))next=*d->custom;
        if(std::abs(next-target)>1e-5f)d->snap=dir;
        d->live=next;
    }
    void Set(int delta){if(auto* d=CurrentDraft()){if(delta>0)d->custom=d->live;else if(delta<0)d->custom.reset();}}
};
}
