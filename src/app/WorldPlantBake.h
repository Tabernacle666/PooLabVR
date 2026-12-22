#pragma once
#include "DiskBake.h"
#include "KenogamiSurvey.h"
#include "../forest/PlantStock.h"
#include "TerritorialCatalog.h"
#include "PlanetReception.h"
#include "../core/EarthAtlas.h"
#include "../core/EarthRoadMask.h"
#include <atomic>
#include <memory>
#include <cstdio>

namespace OASIS {void DiagnosticLine(const char*) noexcept;}
namespace OASIS::Forest {
// Persistent CPU world pages. Coordinate keys and local ordinals never depend
// on resident radius, current GPU capacity, frame, or the executable revision.
class WorldPlantBake {
    using Path=std::filesystem::path;
    static constexpr uint32_t Format=1;
    Path root_;
    std::atomic<uint64_t> hits_{},misses_{},writes_{},failures_{},done_{};
    size_t total_{};
    std::atomic<bool> initial_{};
    explicit WorldPlantBake(Path root):root_(std::move(root)){}
    Path File(GpuTileKey k)const{
        return root_/std::to_wstring(k.layer)/std::to_wstring(k.x)/
            (std::to_wstring(k.y)+L"_"+std::to_wstring(k.z)+L".page");
    }
    static bool Valid(const std::vector<Instance>& plants){
        if(plants.size()>PageSlots)return false;
        uint32_t last=0;
        for(const auto& p:plants){
            if(p.id<=last||p.id>PageSlots||p.species>OASIS_FOREST_GRASS_MODEL||p.partition||
               !(p.scale>0.f)||!std::isfinite(p.scale)||!std::isfinite(p.x)||
               !std::isfinite(p.y)||!std::isfinite(p.z)||!std::isfinite(p.yaw)||
               !std::isfinite(p.pitch)||!std::isfinite(p.roll))return false;
            last=p.id;
        }
        return true;
    }
    void Report(const char* phase)const{
        char line[512];
        std::snprintf(line,sizeof(line),"world_bake_%s pages_done=%llu pages_total=%zu hits=%llu generated=%llu written=%llu write_failed=%llu\r\n",
            phase,(unsigned long long)done_.load(),total_,(unsigned long long)hits_.load(),
            (unsigned long long)misses_.load(),(unsigned long long)writes_.load(),(unsigned long long)failures_.load());
        DiagnosticLine(line);
    }
public:
    template<class Clearances,class Crown,class Cover,class Settings>
    static std::shared_ptr<WorldPlantBake> Open(const PlantStock& stock,const TerritorialCatalog& territory,
        const Clearances& clearances,const Crown& crown,const Cover& cover,bool understory,const Settings& atmosphere){
        wchar_t root[32768]{};
        const DWORD n=GetEnvironmentVariableW(L"OASIS_WORLD_BAKE",root,DWORD(std::size(root)));
        if(!n||n>=std::size(root))return {};
        DiskBake::Hash hash;
        // Bump this recipe version only when the deterministic recipe semantics
        // change (not on unrelated commits). All variable recipe inputs follow.
        constexpr char recipe[]="MOTEUR-world-reception-recipe-v3-broadleaf";
        const auto add=[&](const auto& value){return hash.Add(&value,sizeof(value));};
        if(!hash.Add(recipe,sizeof(recipe))||!add(Format)||!add(stock.body.center.x)||
           !add(stock.body.center.y)||!add(stock.body.center.z)||!add(Planet::Radius)||
           !add(stock.left)||!add(stock.front)||!add(stock.step)||!add(PageWidth)||
           !add(ReceptionTreeProfile)||!add(understory)||!add(atmosphere.treeMin)||
           !add(atmosphere.treeMax)||!add(atmosphere.firShare)||!add(atmosphere.spruceShare)||
           !add(ReceptionGrid::Spacing)||!add(ReceptionGrid::RoadHalf))return {};
        if(EarthFreeRoam()){
            constexpr char earthRecipe[]="TERRE5-v7-climate-forest-lamar-sweni";
            if(!hash.Add(earthRecipe,sizeof(earthRecipe))||!add(PlanetComposition)||!add(KenoMode)||!add(Lamar::population)||!add(ActiveEarthAtlas->Fingerprint())||(ActiveEarthRoadMask&&!add(ActiveEarthRoadMask->fingerprint)))return {};
        }
        if(!ReceptionHasGrass()){constexpr char noGrass[]="no-grass";if(!hash.Add(noGrass,sizeof(noGrass)))return {};}
        for(const auto& c:clearances)if(!add(c.x)||!add(c.y)||!add(c.z)||!add(c.w))return {};
        for(const auto& r:crown)if(!add(r))return {};
        for(const auto& r:cover)if(!add(r))return {};
        // The actual support lattice, not a guessed terrain revision.
        const auto d=territory.Domain();
        for(int z=0;z<=TerritorialCatalog::SupportIntervals;++z)
            for(int x=0;x<=TerritorialCatalog::SupportIntervals;++x){
                const auto height=territory.Support(d.left+x*TerritorialCatalog::SupportStep,
                    d.front+z*TerritorialCatalog::SupportStep);
                if(!add(height))return {};
            }
        std::array<unsigned char,32> digest{};
        if(!hash.Finish(digest))return {};
        constexpr wchar_t hex[]=L"0123456789abcdef";
        std::wstring key;for(auto c:digest){key+=hex[c>>4];key+=hex[c&15];}
        auto path=Path(root)/L"forest-v1"/key;
        std::error_code ec;std::filesystem::create_directories(path,ec);
        if(ec)return {};
        return std::shared_ptr<WorldPlantBake>(new WorldPlantBake(std::move(path)));
    }
    void Begin(size_t count){total_=count;initial_.store(true);Report("begin");}
    void Finish(){
        initial_.store(false);Report("end");
        if(PlanetBakeOnly&&failures_.load())Fail("World bake could not persist every page");
    }
    template<class Recipe>
    void Prepare(PlantPage& page,uint32_t base,const Recipe& recipe){
        const auto path=File(page.key);
        bool found=false;
        {
            DiskBake::Reader in(path);
            uint32_t format{};
            int64_t x{},y{},z{};int32_t layer{};
            if(in.Pod(format)&&format==Format&&in.Pod(x)&&in.Pod(y)&&in.Pod(z)&&in.Pod(layer)&&
               x==page.key.x&&y==page.key.y&&z==page.key.z&&layer==page.key.layer&&
               in.Vec(page.plants)&&in.Finish()&&Valid(page.plants))found=true;
        }
        if(found)++hits_;
        else{
            ++misses_;
            recipe(page,1u);
            DiskBake::Writer out(path);
            if(out.Pod(Format)&&out.Pod(page.key.x)&&out.Pod(page.key.y)&&out.Pod(page.key.z)&&
                out.Pod(page.key.layer)&&out.Vec(page.plants)&&out.Finish())++writes_;
            else ++failures_;
        }
        for(auto& plant:page.plants)plant.id+=base-1u;
        if(initial_.load()){
            const auto count=++done_;
            if(count%256u==0)Report("progress");
        }
    }
};
}
