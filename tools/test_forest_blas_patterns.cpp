#include "../src/forest/ForestBlasPatterns.h"
#include <cassert>
#include <cstdint>
#include <set>
#include <array>
#include <cstdio>
using namespace OASIS::Forest::BlasPatterns;
int main(){
    for(unsigned refs:{1u,4u,8u,12u,16u,32u,64u,128u}){
        const unsigned count=Count(refs,4096u);
        std::set<std::array<uint64_t,2>> masks;
        for(unsigned p=0;p<count;++p){
            std::array<uint64_t,2> mask{};
            for(unsigned j=0;j<refs;++j)mask[j/64]|=uint64_t(State(refs,p,j))<<(j%64);
            assert(masks.insert(mask).second);
        }
        assert(masks.size()==count);
        for(unsigned j=0;j<refs;++j){
            assert(State(refs,0,j)==0);
            assert(State(refs,count-1,j)==1);
        }
        std::printf("refs=%u unique=%u\n",refs,count);
    }
}
