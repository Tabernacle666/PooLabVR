#pragma once
#include "TreeCombustion.h"
#include "ForestPopulation.h"
#include "../forest/TreeFire.h"

namespace OASIS::Combustion {
struct Specimen {
    Skeleton skeleton;
    Burn burn;
    WorldPoint origin{},x{},y{},z{};
    bool deposited{};
    static double dot(WorldPoint a,WorldPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    Vec local(WorldPoint d)const{return {float(dot(d,x)),float(dot(d,y)),float(dot(d,z))};}
    WorldPoint world(Vec v)const{return origin+x*v.x+y*v.y+z*v.z;}
    bool prepare(const SceneData& scene,unsigned n){
        const auto& pop=*scene.forestPopulation;
        const auto id=pop.handles.Handle(Forest::BurnAddress(pop.stock,n));
        const auto* plant=id?pop.Find(id):nullptr;
        if(!plant||plant->species!=0u)return !skeleton.wood.empty();
        origin=pop.Position(*plant);
        const auto pose=Matrix(Forest::ContinentalPose(pop,*plant));
        const auto axis=[&](XMFLOAT3 v){
            const auto u=TransformDirection(v,pose);
            return WorldPoint{u.x,u.y,u.z};
        };
        x=axis({1,0,0});y=axis({0,1,0});z=axis({0,0,1});
        if(!skeleton.wood.empty())return true;
        const auto& parts=scene.canopy.assemblies[plant->species].placements;
        std::vector<unsigned> index(parts.size(),None);
        for(size_t k=0;k<parts.size();++k){
            const auto& p=parts[k];
            if(!scene.canopy.parts[p.part].sides)continue;
            const auto parent=p.parent<k?index[p.parent]:None;
            index[k]=unsigned(skeleton.wood.size());
            skeleton.wood.push_back({{p.root.x,p.root.y,p.root.z},{p.tip.x,p.tip.y,p.tip.z},
                p.radius0,p.radius1,parent});
        }
        return !skeleton.wood.empty();
    }
};
struct Trial {
    Specimen trees[2];
    Forest::TreeFire state;
    std::shared_ptr<const Forest::TreeFire> snapshot;
    bool windy=true,started{},dirty{};
    double previous=-1.,transport{};
    std::set<uint64_t> wetPackets;
    bool light(unsigned n,Contact hit){
        auto& s=trees[n];
        if(hit.index==None||s.burn.burning||s.burn.spent()||s.burn.wet>.05f)return false;
        if(!s.burn.duration){
            s.skeleton.ignite(hit);
            dirty=started=true;
            state.trees[n].started=true;
        }
        s.burn.light(s.skeleton.extent);
        return true;
    }
    void quench(const EarthSoilAdmission::Region& r,float dt){
        std::set<uint64_t> seen;
        for(const auto& p:r.mobility.Parcels()){
            if(p.history.waterFraction<=0||p.wheel||p.height<r.soil.Height(p.p)+r.patch.WaterDepth(r.patch.Key(p.p)))continue;
            if(wetPackets.contains(p.id)){seen.insert(p.id);continue;}
            const auto end=r.Position(p.p,p.height);
            const auto chord=(r.east*p.velocity.x+r.north*p.velocity.y+r.up*p.vertical)*std::min(double(dt),p.flightAge);
            for(auto& s:trees)if(s.burn.burning&&(end-s.origin).Length()<18.){
                const auto c=s.skeleton.hit(s.local(end-chord-s.origin),s.local(chord).unit(),float(chord.Length()),float(p.Radius()));
                if(c.index==None)continue;
                s.burn.water(float(1000.*p.volumeM3*p.history.waterFraction));
                seen.insert(p.id);break;
            }
        }
        wetPackets.swap(seen);
    }
    // At most one receiving branch per sample of windborne heat. A cool
    // branch loses the accumulated dose when the hot stream moves away.
    void carry(unsigned n,const EarthSoilAdmission::Region& r,float dt){
        auto& src=trees[n];auto& dst=trees[1-n];
        if(!src.burn.burning||dst.burn.burning||dst.burn.spent())return;
        Contact best;
        if(windy){
            const auto dir=r.east+r.up*.22;
            const auto ray=dst.local(dir).unit();
            for(const auto& w:src.skeleton.wood){
                const float age=src.burn.front()-w.distance(.5f);
                if(age<0||age>.68f)continue;
                const auto pos=src.world(w.at(.5f));
                if(Specimen::dot(pos-src.origin,r.up)<3.)continue;
                const auto c=dst.skeleton.hit(dst.local(pos-dst.origin),ray,std::min(4.6f,best.range),.24f);
                if(c.range<best.range)best=c;
                if(best.range<.2f)break;
            }
        }
        dst.burn.dose=std::clamp(dst.burn.dose+dt*(best.index==None?-.65f:src.burn.heat),0.f,1.f);
        if(dst.burn.dose>.72f&&light(1-n,best))dst.burn.dose=0;
    }
    // Follow both directions of the moving front. The thickest active
    // sections feed the shared flame and smoke budget first.
    void emit(unsigned n,const EarthSoilAdmission::Region& r,FrameInput& input){
        const auto& s=trees[n];
        if(s.burn.heat<=0||s.burn.spent())return;
        const Matter::Tangent2 mid{Yard::Mid+Yard::FireX,Yard::Mid+Yard::FireZ};
        const auto base=r.Position(mid,r.Ground(mid)+Yard::SandHeight);
        float scores[3]{};
        for(const auto& w:s.skeleton.wood){
            for(float sign:{-1.f,1.f}){
                const float bound=sign<0?w.entry:1.f-w.entry;
                if(bound<1.e-5f)continue;
                const float travel=s.burn.front()-w.arrival;
                if(travel<0||travel>bound*w.length+1.5f)continue;
                const float t=w.entry+sign*std::min(bound,travel/std::max(.0001f,w.length));
                const float radius=std::lerp(w.r0,w.r1,t);
                const float power=s.burn.heat*std::clamp(1.f-(travel-bound*w.length)/1.5f,0.f,1.f);
                const float score=(.025f+radius)*power;
                if(score<=scores[2])continue;
                auto* out=input.flameSources.data()+2+3*n;
                unsigned slot=2;
                while(slot>0&&scores[slot-1]<score){
                    scores[slot]=scores[slot-1];out[slot]=out[slot-1];--slot;
                }
                const auto p=s.world(w.at(t))-base;
                scores[slot]=score;
                out[slot]={float(Specimen::dot(p,r.east)),float(Specimen::dot(p,r.up)),
                    float(Specimen::dot(p,r.north)),power};
            }
        }
    }
    bool update(const SceneData& scene,FrameInput& input,const Pose* laser,float reach,bool spark,bool toggle){
        input.treeFire.reset();
        std::fill(input.flameSources.begin()+2,input.flameSources.end(),XMFLOAT4{});
        const auto* yard=ActivePlanetSoil?ActivePlanetSoil->YardRegion():nullptr;
        if(!yard||!scene.forestPopulation||!EarthFreeRoam()||!ReceptionHasTrees())return false;
        input.fireWind=windy;
        if(!laser&&!spark&&!toggle){
            if(!started)return false;
            const auto quiet=[](const Burn& b){return !b.burning&&b.heat<=0&&b.wet<=0;};
            if(quiet(trees[0].burn)&&quiet(trees[1].burn)){
                input.treeFire=snapshot;
                previous=input.worldTime>=0.?input.worldTime:input.time;
                return false;
            }
        }
        const auto& pop=*scene.forestPopulation;
        const auto p=input.head.p;
        const auto head=WorldPoint{p.x,p.y,p.z}+input.headResidual;
        const Matter::Tangent2 grove{Yard::Mid+Yard::SandX,Yard::Mid+Forest::BurnZ};
        const auto offset=head-yard->Position(grove,yard->Ground(grove)+Yard::SandHeight);
        const bool nearby=offset.Length()<30.;
        if(toggle&&nearby)windy=!windy;
        input.fireWind=windy;
        if(!started&&(!nearby||(!laser&&!spark)))return false;
        const double now=input.worldTime>=0.?input.worldTime:input.time;
        const float dt=previous<0?0.f:float(std::clamp(now-previous,0.,.25));
        previous=now;
        for(unsigned n=0;n<2;++n){
            if(!trees[n].prepare(scene,n))return false;
            state.trees[n].address=Forest::BurnAddress(pop.stock,n);
        }
        bool lit=false;
        if(laser&&nearby){
            const auto start=WorldPoint{laser->p.x,laser->p.y,laser->p.z}+input.headResidual;
            const auto d=Unit(TransformDirection({0,0,1},Matrix(*laser)));
            Contact closest;unsigned which=0;
            for(unsigned n=0;n<2;++n){
                const auto& s=trees[n];if(s.burn.spent())continue;
                const auto c=s.skeleton.hit(s.local(start-s.origin),s.local({d.x,d.y,d.z}).unit(),reach,.055f);
                if(c.range<closest.range){closest=c;which=n;}
            }
            lit=light(which,closest);
        }else if(spark&&nearby){
            for(unsigned n=0;n<2;++n)if(light(n,{0,.8f,0})){lit=true;break;}
        }
        if(!started)return false;
        if(trees[0].burn.burning||trees[1].burn.burning)quench(*yard,dt);
        transport+=dt;
        constexpr double sample=1./24.;
        if(transport>=sample){
            const double elapsed=std::floor(transport/sample)*sample;
            for(unsigned n=0;n<2;++n)carry(n,*yard,float(elapsed));
            transport-=elapsed;
        }
        for(unsigned n=0;n<2;++n){
            auto& s=trees[n];auto& b=s.burn;
            b.tick(dt);
            if(b.spent()&&!s.deposited){
                ActivePlanetSoil->DepositAsh(yard->Local(s.origin),s.skeleton.volume*.12);
                s.deposited=dirty=true;
            }
            auto& f=state.trees[n];
            f.front=b.front();f.extent=s.skeleton.extent;f.heat=b.heat;f.clock=b.age;f.scale=b.scale();
            emit(n,*yard,input);
        }
        if(dirty){
            auto map=std::make_shared<TreeMap>();
            for(unsigned n=0;n<2;++n)if(state.trees[n].started&&!trees[n].deposited){
                state.trees[n].offset=uint32_t(map->size());
                trees[n].skeleton.pack(*map);
            }
            state.map=map->empty()?nullptr:map;
            dirty=false;
        }
        snapshot=std::make_shared<const Forest::TreeFire>(state);
        input.treeFire=snapshot;
        return lit;
    }
};
}
