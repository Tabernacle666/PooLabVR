#pragma once
#include <atomic>
#include <cmath>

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
    enum Chaos : unsigned { Smooth, Wavy, Curly, Curly2, Storm, Storm2 };
    static constexpr const char* shapes[]={"LISSE","ONDULE","FRISE","FRISE 2","TEMPETE","TEMPETE 2"};
    // Spread and additional scalp correction use tenths.
    static constexpr unsigned steps=10;
    // The previous maximum is now the origin of the next octave.
    static double reliefScale(unsigned step){return std::exp2(1.+double(step)/steps);}
};
inline std::atomic_uint chaos{HairStyle::Smooth},puff{HairStyle::steps/2},relief{0},curlCorrection{0};
}
