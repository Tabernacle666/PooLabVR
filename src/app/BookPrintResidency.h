#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace OASIS::Paper {
class PrintResidency {
    struct Slot {int face{-1};uint64_t used{};};
    std::vector<Slot> slots_;
    uint64_t clock_{};
public:
    void Reset(size_t count){slots_.assign(count,{});clock_=0;}
    size_t Capacity()const{return slots_.size();}
    int Find(int face)const{
        if(face<0)return -1;
        for(size_t i=0;i<slots_.size();++i)if(slots_[i].face==face)return int(i);
        return -1;
    }
    void Touch(int face){
        const int slot=Find(face);
        if(slot>=0)slots_[size_t(slot)].used=++clock_;
    }
    int Victim(const std::vector<int>& protectedFaces,size_t first=0,size_t count=SIZE_MAX)const{
        int best=-1;
        const size_t end=first+std::min(count,slots_.size()-std::min(first,slots_.size()));
        for(size_t i=first;i<end;++i){
            const auto& s=slots_[i];
            if(s.face<0)return int(i);
            if(std::find(protectedFaces.begin(),protectedFaces.end(),s.face)!=protectedFaces.end())continue;
            if(best<0||s.used<slots_[size_t(best)].used)best=int(i);
        }
        return best;
    }
    void Assign(int slot,int face){slots_.at(size_t(slot))={face,++clock_};}
};
}
