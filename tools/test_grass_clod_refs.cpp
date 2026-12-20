#include "../src/forest/GrassTufts.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Forest::Grass;
int main(){
    CutFragment a{{1,0,0},1,{}},b{{2,3,0},2,{}},c{{4,0,0},1,{}};
    for(unsigned i=0;i<States;++i){a.variants.push_back(100+i);c.variants.push_back(300+i);}
    for(unsigned i=0;i<States*States;++i)b.variants.push_back(200+i);
    std::array<CutCluster,3> recipes{{{10,{a,b}},{11,{c}},{12,{a}}}};
    const std::array<uint32_t,2> fine{10,11};const std::array<uint32_t,1> coarse{12};
    Directions state;
    assert((CutReferences(fine,recipes,10,state)==std::vector<uint32_t>{10,11}));
    state.emplace(1,3);state.emplace(3,8);
    assert((CutReferences(fine,recipes,10,state)==std::vector<uint32_t>{103,200+8*States,11}));
    assert((CutReferences(coarse,recipes,10,state)==std::vector<uint32_t>{103}));
    assert((CutReferences(fine,recipes,10,state)==std::vector<uint32_t>{103,200+8*States,11}));
    state.emplace(4,2);
    assert((CutReferences(fine,recipes,10,state)==std::vector<uint32_t>{103,200+8*States,302}));
    assert(state.size()==3);
    std::array<uint32_t,3> affected{};
    const std::array<uint32_t,3> firstGroups{0,31,32};
    const std::array<uint32_t,2> secondGroups{7,63};
    assert(MarkAffected(affected,firstGroups,.4f));
    assert(!MarkAffected(affected,firstGroups,.3f));
    assert(MarkAffected(affected,firstGroups,.5f));
    assert(MarkAffected(affected,secondGroups,.5f));
    assert(MarkAffected(affected,secondGroups,.8f));
    assert(!MarkAffected(affected,secondGroups,.8f));
    const auto coarseOwners=CutOwners(coarse,recipes,10);
    const auto fineOwners=CutOwners(fine,recipes,10);
    assert(coarseOwners.count()==1&&coarseOwners[1]);
    assert(fineOwners.count()==4&&fineOwners[1]&&fineOwners[2]&&fineOwners[3]&&fineOwners[4]);
    Directions sparse{{3,2}};
    assert((CutReferences(coarse,recipes,10,sparse)==std::vector<uint32_t>{12}));
    assert((CutReferences(fine,recipes,10,sparse)==std::vector<uint32_t>{100,200+2*States,11}));
    assert(std::bit_cast<float>(affected[0])==.8f);
    assert(affected[1]==((1u<<0)|(1u<<7)|(1u<<31))&&affected[2]==((1u<<0)|(1u<<31)));
    for(uint8_t s=1;s<States;++s){
        assert(Direction({},Axes[s])==s);
        assert(Direction({},{},Axes[s])==s);
    }
    std::puts("fine/coarse/fine: same state; all eight wheel directions and stationary heading");
}
