#pragma once
namespace OASIS::Hair02 {
// Dense indices are shared by the D-pad, mesh ranges and GPU path table.
// Profile keys are stable. Retired key 2 still falls back to Classic.
struct HairStyle {
    enum Id : unsigned { Loose, Classic, Romantic, School, Asymmetric, HalfUp, Crown, Count };
    struct Entry { int key; const char* label; };
    static constexpr Entry choices[Count]={
        {0,"LIBRE"},{1,"CLASSIQUE"},{3,"ROMANCE"},{4,"ECOLIERE"},
        {5,"ASYMETRIE"},{6,"DEMIQUEUE"},{7,"COURONNE"}
    };
    static constexpr unsigned fromKey(int key){
        for(unsigned i=0;i<Count;i++)if(choices[i].key==key)return i;
        return Classic;
    }
};
}
