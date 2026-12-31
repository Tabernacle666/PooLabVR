#pragma once
namespace OASIS::Hair02 {
// Profile keys are stable. Retired key 2 still falls back to Classic.
struct HairStyle {
    enum Id : unsigned { Loose, Classic, Romantic, School, Asymmetric, HalfUp, Crown, Pony, HighPony, FitCount,
                         Wavy=FitCount, Deep, Volume, Count };
    // Render-only cuts share Libre's attachment and lock table.
    static constexpr unsigned attachment(unsigned style){return style<FitCount?style:unsigned(Loose);}
    static constexpr unsigned fibres(unsigned style){return style==Volume?2:1;}
    struct Entry { int key; const char* label; };
    static constexpr Entry choices[Count]={
        {0,"LIBRE"},{1,"CLASSIQUE"},{3,"ROMANCE"},{4,"ECOLIERE"},
        {5,"ASYMETRIE"},{6,"DEMIQUEUE"},{7,"COURONNE"},{12,"QUEUE"},{13,"QUEUE HTE"},
        {9,"ONDULE"},{10,"ONDULE 2"},{11,"VOLUME X2"}
    };
    static constexpr unsigned fromKey(int key){
        if(key==8)return Crown; // Old Couronne2 preference.
        for(unsigned i=0;i<Count;i++)if(choices[i].key==key)return i;
        return Classic;
    }
};
}
