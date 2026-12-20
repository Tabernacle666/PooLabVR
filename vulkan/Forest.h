#pragma once
#include "Probe.h"
namespace OASIS::Raster {
// A deterministic stand of the Fan species from the actual colony catalog.
// The two opaque side screens hide vegetation beyond the exhibition stage.
struct Forest {
    std::vector<std::vector<MG2::Instance>> bins;
    Frame frame;
    bool build(const Game& game, const MG2::Cuts& cuts,const Pack& pack,const Eyes& eyes){
        const auto& m=game.museum;
        const auto& model=cuts.models.at(Fan);
        if(!model.count)return false;
        frame.instances.clear();frame.draws.clear();frame.triangles=0;
        bins.resize(model.count);
        for(auto& bin:bins)bin.clear();
        float focal=std::max(eyes.eye[0].focal,eyes.eye[1].focal);
        const float px=.1f*game.setting(Geometry);
        auto s=model.sphere;
        float bound=V{s[0],s[1],s[2]}.len()+s[3];
        for(int i=0;i<m.quantity();i++){
            float a=i*2.399963f,depth=3.7f+std::sqrt(float(i))*1.15f;
            float lean=std::sin(a+.06f*float(m.time));
            MG2::Instance plant{};
            plant.species=Fan;plant.yaw=a+.24f*std::sin(a+float(m.time)*1.4f);
            plant.roll=.06f*std::cos(a+float(m.time)*1.9f);
            plant.scale=i==0?.49f:.6f+std::fmod(i*.387f,.9f);
            plant.x=i?depth*1.32f*lean:0;
            plant.y=i?-.92f+depth*(.25f*std::cos(a*.53f)-.035f):-.76f;
            plant.z=-depth;
            V center{plant.x,plant.y,plant.z};
            float radius=bound*plant.scale;
            float nearest=INFINITY;
            for(auto& e:eyes.eye){
                if(!e.sees(center,radius))continue;
                // At z = -3 the shutters cover |x| >= 2.1. Test the entire sphere.
                auto d=center-e.origin;
                if(-d.z-radius>3+e.origin.z &&
                   (std::abs(d.x)-radius)*(3+e.origin.z)>(2.1f+std::abs(e.origin.x))*(-d.z+radius)) continue;
                nearest=std::min(nearest,std::max(0.f,d.len()-radius));
            }
            if(!std::isfinite(nearest))continue;
            auto k=selectCut(cuts,model,plant.scale,focal,px,nearest);
            bins[k-model.first].push_back(plant);
        }
        for(unsigned b=0;b<model.count;b++){
            if(bins[b].empty())continue;
            auto r=pack.ranges.at(model.first+b);
            r.firstInstance=uint32_t(frame.instances.size());r.instanceCount=uint32_t(bins[b].size());
            frame.triangles+=uint64_t(r.indexCount/3)*r.instanceCount;
            frame.draws.push_back(r);
            frame.instances.insert(frame.instances.end(),bins[b].begin(),bins[b].end());
        }
        return !frame.instances.empty() && frame.instances.size()<=65536;
    }
};
}
