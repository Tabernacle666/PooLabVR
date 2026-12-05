#pragma once
#include "LocalProfile.h"
#include "ScenePresence.h"

namespace OASIS {
inline std::filesystem::path WorldProfilePath(const std::filesystem::path& fallback){
    wchar_t path[32768]{};
    const DWORD length=GetEnvironmentVariableW(L"OASIS_SETTINGS_FILE",path,DWORD(std::size(path)));
    return length&&length<std::size(path)?std::filesystem::path(path):fallback;
}

inline void LoadWorldProfile(const std::filesystem::path& path,WorldSettings& settings,WorldClock& clock){
    auto share=settings.cycle.share;
    ReadLocalProfile(path,[&](std::string_view key,std::string_view text){
        int value{};
        if(!ProfileInt(text,value))return;
        for(size_t i=0;i<SceneSetKeys.size();++i)
            if(key==SceneSetKeys[i]&&(value==0||value==1))settings.presence.enabled[i]=value!=0;
        if(key=="day_pct")share[0]=value;
        if(key=="night_pct")share[1]=value;
        if(key=="dark_pct")share[2]=value;
        if(key=="cycle_seconds"&&value>=30&&value<=86400)settings.cycle.seconds=value;
        if(key=="paused"&&(value==0||value==1))settings.cycle.paused=value!=0;
        if(key=="haptics"&&(value==0||value==1))settings.haptics=value!=0;
        if(key=="phase_ppm"&&value>=0&&value<1000000)clock.SetPhase(value/1000000.);
    });
    if(std::all_of(share.begin(),share.end(),[](int x){return x>=0&&x<=100;})&&share[0]+share[1]+share[2]==100)
        settings.cycle.share=share;
}

inline bool SaveWorldProfile(const std::filesystem::path& path,const WorldSettings& settings,const WorldClock& clock){
    return WriteLocalProfile(path,[&](std::ofstream& file){
        for(size_t i=0;i<SceneSetKeys.size();++i)
            file<<SceneSetKeys[i]<<'='<<int(settings.presence.enabled[i])<<'\n';
        file<<"day_pct="<<settings.cycle.share[0]<<"\nnight_pct="<<settings.cycle.share[1]
            <<"\ndark_pct="<<settings.cycle.share[2]<<"\ncycle_seconds="<<settings.cycle.seconds
            <<"\npaused="<<int(settings.cycle.paused)<<"\nhaptics="<<int(settings.haptics)
            <<"\nphase_ppm="<<int(clock.Phase()*1000000.)<<'\n';
    });
}
}
