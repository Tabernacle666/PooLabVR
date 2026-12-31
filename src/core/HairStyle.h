#pragma once
#include <atomic>

namespace OASIS::Hair02 {
// Stable profile keys. Old render-only cuts 9..11 are split on restore.
struct HairStyle {
    enum Id : unsigned { Loose, Classic, Romantic, School, Asymmetric, HalfUp, Crown, Pony, HighPony, FitCount };
    struct Entry { int key; const char* label; };
    static constexpr Entry choices[FitCount]={
        {0,"LIBRE"},{1,"CLASSIQUE"},{3,"ROMANCE"},{4,"ECOLIERE"},
        {5,"ASYMETRIE"},{6,"DEMIQUEUE"},{7,"COURONNE"},{12,"QUEUE"},{13,"QUEUE HTE"}
    };
    static constexpr unsigned fromKey(int key){
        if(key==8)return Crown;
        if(key>=9&&key<=11)return Loose;
        for(unsigned i=0;i<FitCount;i++)if(choices[i].key==key)return i;
        return Classic;
    }
    enum Wave : unsigned { Natural, Wavy, Deep };
    enum Cover : unsigned { None, Part, ScalpCover, Full };
    static constexpr const char* waves[]={"NATUREL","ONDULE","ONDULE 2"};
    static constexpr const char* covers[]={"OFF","RAIE","CRANE","LONG"};
    // A tenth per click, centre is the original distance-dependent trim.
    static constexpr unsigned steps=10;
};
inline std::atomic_uint waveMode{0},rootCover{0},softness{HairStyle::steps/2};
inline std::atomic_bool extraLift{false};
}
