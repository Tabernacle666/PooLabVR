#include "../src/forest/ForestResidency.h"
#include <array>
#include <cassert>
#include <cstdio>
using namespace OASIS::Forest;
int main(){
    std::array<Group,6> groups{};
    std::array<Cluster,6> clusters{};
    const std::array<uint32_t,3> origins{0,1,2};
    for(uint32_t g=0;g<groups.size();++g){
        const auto depth=g%3;
        groups[g].depth=depth;groups[g].firstCluster=g;groups[g].clusterCount=1;
        groups[g].error=depth==2?std::numeric_limits<float>::max():float(depth+1)*.1f;
        auto& c=clusters[g];c.group=g;c.firstVertex=c.firstIndex=3*g;c.vertexCount=c.indexCount=3;
        if(g<3&&g)c.refinedGroup=g-1;
    }
    Residency r;r.Init(groups,clusters,18,18,9,9,0,3,origins);
    assert(r.Persistent()==2&&r.Resident()==2);
    assert(r.Table()[2].Loaded()&&r.Table()[5].Loaded());
    assert(!r.Table()[0].Loaded()&&!r.Table()[1].Loaded()&&!r.Table()[3].Loaded()&&!r.Table()[4].Loaded());
    r.Published();
    std::array<uint32_t,6> wanted{};wanted[3]=1;r.CompleteDemand(wanted);
    assert((wanted==std::array<uint32_t,6>{1,1,1,1,0,1}));
    r.Advance(wanted);assert(r.Pending().size()==3);
    assert(r.Pending()[0].group==1&&r.Pending()[1].group==0&&r.Pending()[2].group==3);
    r.Published();assert(r.Resident()==5);
    const auto old=r.Table()[3].vertexBase;
    // An active alternative keeps all its source ancestors alive.
    for(int i=0;i<250;++i){r.Advance(wanted);r.Published();}
    assert(r.Resident()==5);
    wanted.fill(0);r.CompleteDemand(wanted);
    for(int i=0;i<121;++i){r.Advance(wanted);r.Published();}
    assert(r.Resident()==2&&!r.Table()[3].Loaded()&&!r.Table()[0].Loaded()&&!r.Table()[1].Loaded());
    wanted[3]=1;r.CompleteDemand(wanted);r.Advance(wanted);r.Published();
    assert(r.Resident()==5&&r.Table()[3].vertexBase==old);
    std::puts("root-only residency; ordered source admission; live leases; fine eviction; address reuse");
}
