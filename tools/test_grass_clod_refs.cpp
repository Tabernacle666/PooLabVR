#include "../src/forest/GrassTufts.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Forest::Grass;
int main(){
    CutFragment a{{1,0,0},1,{100,101,102,103,104}};
    CutFragment b{{2,3,0},2,{}};
    for(unsigned i=0;i<25;++i)b.variants.push_back(200+i);
    CutFragment c{{4,0,0},1,{300,301,302,303,304}};
    std::array<CutCluster,3> recipes{{{10,{a,b}},{11,{c}},{12,{a}}}};
    const std::array<uint32_t,2> fine{10,11};const std::array<uint32_t,1> coarse{12};
    Directions state;
    assert((CutReferences(fine,recipes,10,state)==std::vector<uint32_t>{10,11}));
    state.emplace(1,3);state.emplace(3,4);
    assert((CutReferences(fine,recipes,10,state)==std::vector<uint32_t>{103,220,11}));
    assert((CutReferences(coarse,recipes,10,state)==std::vector<uint32_t>{103}));
    assert((CutReferences(fine,recipes,10,state)==std::vector<uint32_t>{103,220,11}));
    state.emplace(4,2);
    assert((CutReferences(fine,recipes,10,state)==std::vector<uint32_t>{103,220,302}));
    assert(state.size()==3);
    std::puts("fine/coarse/fine: same source states; no upright replacement of changed fragments");
}
