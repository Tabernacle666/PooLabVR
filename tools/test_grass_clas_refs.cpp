#include "../src/forest/GrassTufts.h"
#include <cassert>
#include <cstdio>
using namespace OASIS::Forest::Grass;
int main(){
    const auto order=SpatialOrder();std::bitset<TuftCount> visited;
    for(auto i:order){assert(i<TuftCount&&!visited.test(i));visited.set(i);}
    Directions state;
    auto check=[&]{
        const auto refs=References(order,state);std::bitset<TuftCount> seen;
        for(auto ref:refs){
            if(ref<AggregateCount){
                for(unsigned j=0;j<Aggregate;++j){auto i=order[ref*Aggregate+j];assert(!seen.test(i)&&!state.contains(i));seen.set(i);}
            }else{
                const auto k=ref-AggregateCount,i=k/States,s=k%States;
                assert(i<TuftCount&&!seen.test(i));seen.set(i);
                auto it=state.find(uint16_t(i));assert(s==(it==state.end()?0u:it->second));
            }
        }
        assert(seen.all());return refs.size();
    };
    assert(check()==2400);
    state.emplace(order[0],1);assert(check()==2403);
    state.emplace(order[1],2);assert(check()==2403);
    state.emplace(order[4],3);assert(check()==2406);
    for(unsigned i=0;i<TuftCount;++i)state.try_emplace(uint16_t(i),uint8_t(1+i%4));
    assert(check()==9600);
    assert(Direction({0,0},{1,0})==1&&Direction({0,0},{-1,0})==2&&Direction({0,0},{0,1})==3&&Direction({0,0},{0,-1})==4);
    std::printf("exact coverage: %u tufts; references 2400/2403/2406/9600\n",TuftCount);
}
