#pragma once
namespace OASIS::Hair02 {
// Count indexes the physical path table. A drawing variant can share
// an existing attachment without allocating or refitting another path.
// Profile keys are stable. Retired key 2 still falls back to Classic.
struct HairStyle {
    enum Id : unsigned { Loose, Classic, Romantic, School, Asymmetric, HalfUp, Crown, Count };
    static constexpr unsigned CrownVolume=Count;
    static constexpr unsigned choiceCount=CrownVolume+1;
    static constexpr unsigned attachment(unsigned choice){
        return choice==CrownVolume?Crown:choice;
    }
    struct Entry { int key; const char* label; };
    static constexpr Entry choices[choiceCount]={
        {0,"LIBRE"},{1,"CLASSIQUE"},{3,"ROMANCE"},{4,"ECOLIERE"},
        {5,"ASYMETRIE"},{6,"DEMIQUEUE"},{7,"COURONNE"},{8,"COURONNE2"}
    };
    static constexpr unsigned fromKey(int key){
        for(unsigned i=0;i<choiceCount;i++)if(choices[i].key==key)return i;
        return Classic;
    }
};
}
