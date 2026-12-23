#pragma once
#include "Mg2Catalog.h"
#include "SceneBake.h"
#include "DiskBakeKeyMemo.h"

namespace OASIS::CampusBake {
namespace fs=std::filesystem;
// This snapshot stops before any WorldRegistry publication or live building
// install. It contains immutable merged geometry, exact deduplicated textures
// and placement recipes whose mesh/material indices refer to that geometry.
struct Data {
    SceneData scene;
    Mg2Worktop worktop;
    Mg2ArchitecturalPalette palette;
};
inline fs::path Key(const fs::path& pack,const fs::path& profile,bool desktop,bool replacesLowVegetation,bool targetMode=false,bool dispersed=false){
    try{
        // Stable semantic names, independent of the absolute worktree or build
        // location. Keep roots distinct and order by logical name before hashing.
        std::vector<std::pair<std::string,fs::path>> inputs{
            {"model/navette_organes.glb",AssetPath(L"navette_organes.glb")},
            {"model/vaisseau2_z31.glb",AssetPath(L"vaisseau2_z31.glb")}
        };
        if(!dispersed)inputs.emplace_back("model/oasis_logo.glb",AssetPath(L"oasis_logo.glb"));
        auto collect=[&](const char* role,const fs::path& root){
            if(!fs::exists(root))return;
            for(const auto& entry:fs::recursive_directory_iterator(root)){
                if(!entry.is_regular_file())continue;
                const auto name=entry.path().lexically_relative(root).generic_u8string();
                inputs.emplace_back(std::string(role)+"/"+
                    std::string(reinterpret_cast<const char*>(name.data()),name.size()),entry.path());
            }
        };
        collect("pack",pack);
        collect("dressing",pack.parent_path()/L"oasis_dressing_v1");
        collect("building",fs::path(AssetPath(L"buildings/oasis")));
        collect("materials",fs::path(AssetPath(L"materials")));
        if(!profile.empty())collect("overrides",profile.parent_path()/L"mods"/L"textures");
        std::sort(inputs.begin(),inputs.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        std::vector<fs::path> files;
        files.reserve(inputs.size());
        std::string version=OASIS_CAMPUS_BAKE_KEY;
        version+=desktop?":flat_terr01_square_v1":":vr_terr01_square_v1";
        version+=targetMode?":target_ship":":no_ship";
        if(dispersed)version+=":oasis_technical_planet_v1";
        version+=profile.empty()?":factory":":profile";
        version+=replacesLowVegetation?":forest_replaces_low_vegetation":":original_low_vegetation";
        version+=":logical-paths-v1";
        for(const auto& [name,file]:inputs){
            version+=":"+std::to_string(name.size())+":"+name;
            files.push_back(file);
        }
        return DiskBakeKeyMemo::Key(L"campus",version.c_str(),files);
    }catch(const std::exception&){return {};}
}
inline fs::path RecipePath(fs::path path){path+=L".recipes";return path;}
inline bool Exists(const fs::path& path){
    if(path.empty())return false;
    std::error_code error;
    return fs::is_regular_file(path,error)&&fs::is_regular_file(RecipePath(path),error);
}
template<class IO,class W> bool Fixed(IO& io,W& w){
    if(!io.Pod(w.deskSurfaceY)||!io.Pod(w.tabletopClearance)||
       !io.Pod(w.networkChaseFaceGap)||!io.Pod(w.networkCableBaseHeight)||
       !io.Pod(w.doorSwingAwayFromStairs)||!io.Pod(w.screenSideZ)||
       !io.Pod(w.seatDistance)||!io.Pod(w.seatJitterX)||!io.Pod(w.seatJitterZ)||
       !io.Pod(w.seatClearance)||!io.Pod(w.seatScreenGap)||
       !io.Pod(w.extinguisherWallGap)||!io.Pod(w.extinguisherEndGap)||!io.Pod(w.extinguisherHeight)||
       !io.Pod(w.corridorExtinguisherBaseOffset)||!io.Pod(w.corridorTrafficZ)||
       !io.Vec(w.rooftopHvac)||!io.Vec(w.doorFrameParts)||
       !io.Vec(w.unlitFixture))return false;
    for(auto& hero:w.heroes)
        if(!io.Vec(hero.parts)||!io.Pod(hero.lower)||!io.Pod(hero.upper)||!io.Pod(hero.engineFront))return false;
    for(auto& parts:w.posterParts)if(!io.Vec(parts))return false;
    return true;
}
template<class IO,class P> bool Prop(IO& io,P& p){
    return io.Vec(p.parts)&&io.Pod(p.offset)&&io.Pod(p.lower)&&io.Pod(p.upper)&&
        io.Pod(p.kind)&&io.Pod(p.chance)&&io.Pod(p.sourceEntry);
}
template<class IO,class P> bool RoomProp(IO& io,P& p){
    return io.Vec(p.parts)&&io.Pod(p.lower)&&io.Pod(p.upper)&&io.Pod(p.nx)&&io.Pod(p.nz)&&
        io.Pod(p.chance)&&io.Pod(p.yawDeg)&&io.Pod(p.mountHeight)&&io.Pod(p.mount)&&io.Pod(p.providesCountertop);
}
inline bool Read(const fs::path& path,Data& data){
    try{
        if(!Exists(path))return false;
        Data restored;
        DiskBake::Reader io(RecipePath(path));
        if(!io.Pod(restored.palette)||!Fixed(io,restored.worktop)||!io.Vec(restored.scene.terrainSpans))return false;
        for(auto& props:restored.worktop.surfaces){
            uint64_t n{};if(!io.Count(n,100000))return false;
            props.resize(size_t(n));for(auto& p:props)if(!Prop(io,p))return false;
        }
        for(auto& props:restored.worktop.roomProfiles){
            uint64_t n{};if(!io.Count(n,100000))return false;
            props.resize(size_t(n));for(auto& p:props)if(!RoomProp(io,p))return false;
        }
        if(!io.Finish()||!SceneBake::Read(path,restored.scene))return false;
        data=std::move(restored);return true;
    }catch(const std::exception&){return false;}
}
inline bool Write(const fs::path& path,const SceneData& scene,const Mg2Worktop& w,
                  const Mg2ArchitecturalPalette& palette){
    try{
        if(path.empty()||!SceneBake::Write(path,scene))return false;
        DiskBake::Writer io(RecipePath(path));
        if(!io.Pod(palette)||!Fixed(io,w)||!io.Vec(scene.terrainSpans))return false;
        for(const auto& props:w.surfaces){
            if(!io.Pod(uint64_t(props.size())))return false;
            for(const auto& p:props)if(!Prop(io,p))return false;
        }
        for(const auto& props:w.roomProfiles){
            if(!io.Pod(uint64_t(props.size())))return false;
            for(const auto& p:props)if(!RoomProp(io,p))return false;
        }
        return io.Finish();
    }catch(const std::exception&){return false;}
}
}
