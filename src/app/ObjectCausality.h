#pragma once
#include "ObjectLabSite.h"
#include <array>
#include <utility>
#include <optional>
#include <vector>

namespace OASIS::Objects94 {
// Contact properties in SI units where applicable. Strength and bite are
// gameplay coefficients. No pairwise object/target dispatch.
struct Profile {
    double kg,hardness,edge,jawWork,reach;
    bool grip{},scoop{},vessel{},food{};
};
enum Tool { Hand, Spade, Pliers, Knife, Stone, Kettle, Dinner, Count };
inline constexpr Profile tools[]{
    {0,.1,0,0,.09,true},{2.1,.86,.73,0,1.38,false,true},
    {.32,.93,.97,2.6,.21},{.18,.95,1,0,.28},
    {.69,.84,.08,0,.145},{1.05,.71,.05,0,.26,false,false,true},
    {.24,.08,0,0,.18,false,false,false,true}
};
static_assert(std::size(tools)==Count);
struct Resistance {
    double fracture{},shear{},scratch{},minimumEdge{};
};
struct Effort {
    double energy{},bite{},abrasion{};
};
inline Effort Contact(Profile p,double speed,bool squeeze){
    const double work=.5*p.kg*speed*speed*p.hardness;
    return {work,work*p.edge+(squeeze?p.jawWork:0.),p.hardness*(.16+p.edge)*speed};
}
enum class Result { None, Break, Sever, Score, Join, Fill, Pour, Switch, Add, Drain, Serve, Dig };
inline Result Resolve(Resistance r,Profile p,Effort e){
    if(r.fracture>0.&&e.energy>=r.fracture)return Result::Break;
    if(r.shear>0.&&p.edge>=r.minimumEdge&&e.bite>=r.shear)return Result::Sever;
    if(r.scratch>0.&&p.edge>=r.minimumEdge&&e.abrasion>=r.scratch)return Result::Score;
    return Result::None;
}

// Only a topology edit wakes the network. Power and RF cannot propagate
// through each other's conductors. Recompute from sources even for cycles.
enum class Service { Power, RF };
struct Link {size_t a,b;Service kind;bool joined;};
template<size_t N,size_t M> struct Circuit {
    std::array<Link,M> edges;
    std::array<unsigned,N> sources{},live{};
    unsigned revisions{};
    static constexpr unsigned Bit(Service s){return 1u<<unsigned(s);}
    void Rebuild(){
        ++revisions;live=sources;
        bool changed;
        do{
            changed=false;
            for(auto e:edges)if(e.joined){
                const unsigned shared=(live[e.a]|live[e.b])&Bit(e.kind);
                if(shared&&(!(live[e.a]&shared)||!(live[e.b]&shared))){
                    live[e.a]|=shared;live[e.b]|=shared;changed=true;
                }
            }
        }while(changed);
    }
    bool Connect(size_t i,bool state){
        if(i>=M||edges[i].joined==state)return false;
        edges[i].joined=state;Rebuild();return true;
    }
    bool Has(size_t i,Service s)const{return (live[i]&Bit(s))!=0;}
};
enum Node { Grid,Panel,Lamp,Range,Aerial,Receiver,NodeCount };
enum Wire { Feed,Coax,LampCord,StoveCord,TVPower };
enum class Picture { Black,Snow,Bars };
struct Kitchen {
    double kettleLitres{1.},water{},degrees{20.},cooked{};
    bool burner{},pasta{},drained{},cheese{},served{};
    bool Heating(bool live)const{return live&&burner&&!drained;}
    void Tick(double seconds,bool live){
        if(seconds<=0.||water<=0.)return;
        // Accelerated kitchen time. Integrate just the fraction after boiling,
        // independent of display frequency. Thermal state survives outages.
        if(Heating(live)){
            const double rate=9./water;
            const double boil=std::max(0.,100.-degrees)/rate;
            degrees=std::min(100.,degrees+seconds*rate);
            if(pasta)cooked=std::min(1.,cooked+std::max(0.,seconds-boil)/12.);
        }else degrees=20.+(degrees-20.)*std::exp(-seconds/45.);
    }
    Result Use(Profile p){
        if(served)return Result::None;
        if(p.vessel&&kettleLitres>0.&&!water&&!drained){
            water=std::exchange(kettleLitres,0.);return Result::Pour;
        }
        if(p.food&&water>0.&&!pasta){pasta=true;return Result::Add;}
        if(p.grip&&cooked>=1.&&!drained){drained=true;water=0.;burner=false;return Result::Drain;}
        if(p.food&&drained&&!cheese){cheese=true;return Result::Add;}
        if(p.grip&&cheese){served=true;return Result::Serve;}
        if(p.grip&&!drained){burner=!burner;return Result::Switch;}
        return Result::None;
    }
};

enum class Role { Solid,Pane,Lead,Surface,Pot,Tap };
struct Target {
    Box bounds;Role role{};Resistance strength{};int wire{-1};
};
// The same volumes drive picking, contact sweeps and the visual recipe.
inline constexpr Target targets[]{
    {glass,Role::Pane,{2.35}},
    {{{1.53,1.34,2.81},{1.26,.078,.078}},Role::Lead,{0,1.7,0,.4},Feed},
    {{{.63,1.18,5.98},{.72,.07,.07}},Role::Lead,{0,1.05,0,.4},Coax},
    {trunk,Role::Surface,{0,0,1.6,.82}},
    {drive,Role::Surface,{0,0,.61,.04}},
    {{{-1.24,1.03,6.39},{.54,.32,.56}},Role::Pot},
    {{{-.34,1.14,6.54},{.38,.43,.44}},Role::Tap},
    {{{1.43,1.33,6.52},{1.2,.84,.62}},Role::Solid},
    {bench,Role::Solid}
};
struct Hit {int id{-1};V at{};double distance{};};
inline std::optional<double> Intersect(Box box,V start,V d,double reach){
    const auto o=start-box.c;
    double a=0.,b=reach;
    auto slab=[&](double offset,double dir,double size){
        const double r=.5*size;
        if(std::abs(dir)<1.e-9)return std::abs(offset)<=r;
        auto low=(-r-offset)/dir,high=(r-offset)/dir;
        if(low>high)std::swap(low,high);
        a=std::max(a,low);b=std::min(b,high);
        return a<=b;
    };
    if(slab(o.x,d.x,box.size.x)&&slab(o.y,d.y,box.size.y)&&slab(o.z,d.z,box.size.z))return a;
    return {};
}
struct Stroke {int id;V a,b;};
struct Action {
    Result effect{};V at{};int id{-1};
    explicit operator bool()const{return effect!=Result::None;}
};
struct Gesture {
    int joinId{-1},traceId{-1};
    double joining{};
    V previous{};
};
struct Lab {
    Circuit<NodeCount,5> net{};
    Kitchen kitchen{};
    bool shattered{};
    std::array<double,2> split{};
    std::vector<Stroke> marks;
    Lab(){
        net.edges={Link{Grid,Panel,Service::Power,true},Link{Aerial,Receiver,Service::RF,false},
            Link{Panel,Lamp,Service::Power,true},Link{Panel,Range,Service::Power,true},Link{Panel,Receiver,Service::Power,true}};
        net.sources[Grid]=net.Bit(Service::Power);net.sources[Aerial]=net.Bit(Service::RF);
        net.Rebuild();split={targets[1].bounds.c.x,targets[2].bounds.c.x};
    }
    Profile Carried(int index)const{
        auto p=tools[index];
        if(p.vessel)p.kg+=kitchen.kettleLitres;
        return p;
    }
    bool Light()const{return net.Has(Lamp,Service::Power);}
    bool Heat()const{return kitchen.Heating(net.Has(Range,Service::Power));}
    Picture Screen()const{
        if(!net.Has(Receiver,Service::Power))return Picture::Black;
        return net.Has(Receiver,Service::RF)?Picture::Bars:Picture::Snow;
    }
    void Tick(double dt){kitchen.Tick(dt,net.Has(Range,Service::Power));}
    Hit Cast(V start,V dir,double reach)const{
        Hit hit{-1,{},reach};
        auto check=[&](Box b,int id){
            if(auto t=Intersect(b,start,dir,hit.distance))hit={id,start+dir*(*t),*t};
        };
        for(int i=0;i<int(std::size(targets));++i){
            auto t=targets[i];
            if(t.role==Role::Pane&&shattered)continue;
            if(t.role==Role::Lead&&!net.edges[t.wire].joined){
                t.bounds.c.x=split[t.wire];t.bounds.size={.22,.18,.15};
            }
            check(t.bounds,i);
        }
        for(auto b:walls)check(b,-2);
        return hit;
    }
    Action Use(Gesture& g,Profile p,Hit hit,double speed,bool press,double heldDt,double turn=0.){
        if(hit.id<0||hit.id>=int(std::size(targets))){g={};return {};}
        const auto& t=targets[hit.id];
        auto done=[&](Result e){return Action{e,hit.at,hit.id};};
        if(g.joinId!=hit.id){g.joinId=hit.id;g.joining=0.;}
        if(p.grip&&t.role==Role::Lead&&!net.edges[t.wire].joined){
            // A wrist roll closes the splice sooner. A steady grip also works.
            g.joining+=heldDt+std::min(std::abs(turn)*.24,heldDt*3.);
            if(g.joining>=.45&&net.Connect(t.wire,true)){g={};return done(Result::Join);}
            return {};
        }
        if(press&&t.role==Role::Pot)return done(kitchen.Use(p));
        if(press&&t.role==Role::Tap&&p.vessel&&!kitchen.kettleLitres){
            kitchen.kettleLitres=1.;return done(Result::Fill);
        }
        const auto effect=Resolve(t.strength,p,Contact(p,speed,press));
        if(effect==Result::Break&&!shattered){shattered=true;return done(effect);}
        if(effect==Result::Sever&&net.Connect(t.wire,false)){
            const double margin=t.bounds.size.x*.5-.11;
            split[t.wire]=std::clamp(hit.at.x,t.bounds.c.x-margin,t.bounds.c.x+margin);
            return done(effect);
        }
        if(effect==Result::Score){
            const auto b=t.bounds;
            auto point=hit.at;
            // Signed offset on the actual touched face; separate strokes on
            // release, misses, face changes and tracking discontinuities.
            auto local=point-b.c;
            const V gap{b.size.x*.5-std::abs(local.x),b.size.y*.5-std::abs(local.y),b.size.z*.5-std::abs(local.z)};
            V normal{};
            if(gap.x<gap.y&&gap.x<gap.z)normal.x=std::copysign(1.,local.x);
            else if(gap.y<gap.z)normal.y=std::copysign(1.,local.y);
            else normal.z=std::copysign(1.,local.z);
            point=point+normal*.002;
            const double len=(point-g.previous).Length();
            const int face=hit.id*8+int(normal.x+2*normal.y+3*normal.z);
            if(!press&&g.traceId==face&&len<.005)return {};
            const V from=(!press&&g.traceId==face&&len<.10)?g.previous:point;
            marks.push_back({hit.id,from,point});g.traceId=face;g.previous=point;
            return done(effect);
        }
        g.traceId=-1;
        return {};
    }
};
}
