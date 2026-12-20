#pragma once
#include "mg2/Mg2Cuts.h"
#include "core/MT2.h"
#include "core/PlanetSurface.h"

namespace OASIS {
namespace Torque {struct Meter;}
namespace Maree {struct Game;}
struct Scene {
    std::shared_ptr<Maree::Game> game;
    std::shared_ptr<Torque::Meter> meter;
    MG2::SceneData models;
    std::shared_ptr<MG2::Population> world=std::make_shared<MG2::Population>();
    WorldPoint origin{};
    std::optional<PlanetSurface> surface;
    float error=1.1f;
    float fog{},fogAltitude{};
    WorldPoint light{-6,9,3};
    using Rotate=std::function<bool(uint32_t,float,float,float)>;
    std::function<void(int64_t,const Rotate&)> update;

    struct Placement {
        uint32_t model;
        float scale=1;
        MG2::Orientation pose{};
        double elevation{};
    };
    using Distribution=std::function<std::optional<Placement>(WorldPoint)>;
    void Distribute(double spacing,double maxScale,Distribution sample){
        if(!(spacing>0.)||!std::isfinite(spacing)||!(maxScale>0.)||!std::isfinite(maxScale)||!sample)
            throw std::invalid_argument("Distribution");
        auto& grid=world->stock;
        grid.step=spacing;
        if(surface)grid.body=surface->body;
        grid.left=grid.body.center.x;grid.front=grid.body.center.z;
        world->maxScale=std::max(world->maxScale,maxScale);
        world->prepare=[grid,sample=std::move(sample),maxScale,count=models.size()](MG2::ObjectPage& page,uint32_t first){
            const auto face=page.key.layer;
            for(int j=0;j<page.depth;++j)for(int i=0;i<page.width;++i){
                const auto p=grid.Site(page.x+i,page.z+j,face);
                if(!p||grid.Box(*p,face)!=page.key)continue;
                auto item=sample(*p);
                if(!item)continue;
                const auto& [model,scale,pose,elevation]=*item;
                if(model>=count||!(scale>0&&scale<=maxScale)||!std::isfinite(elevation))
                    throw std::invalid_argument("Distributed instance");
                const auto local=RelativeTo(*p+grid.body.Up(*p)*elevation,page.origin);
                auto id=first+uint32_t(j*page.width+i);
                page.objects.push_back({local.x,local.z,scale,pose.yaw,model,id,0,0,local.y,pose.pitch,pose.roll});
            }
        };
    }

    uint32_t Place(uint32_t model,WorldPoint p,float scale=1,MG2::Orientation pose={}){
        if(model>=models.size()||!(scale>0)||!std::isfinite(scale))throw std::invalid_argument("Model or scale");
        auto key=GpuTileKey::At(p,100.,-1);
        auto& page=world->pages[key];
        page.key=key;
        page.origin=key.Center(100.);
        if(page.objects.size()>=MG2::PageSlots)throw std::length_error("Full page");
        uint32_t id=world->handles.Admit(key)+uint32_t(page.objects.size());
        auto local=RelativeTo(p,page.origin);
        page.objects.push_back({local.x,local.z,scale,pose.yaw,model,id,0,0,local.y,pose.pitch,pose.roll});
        world->maxScale=std::max(world->maxScale,double(scale));
        return id;
    }
};
}
