#include "../src/forest/PlantStock.h"
#include <cassert>
using namespace OASIS::Forest;
int main(){
    const PlantStock stock{{},-5000.,-5000.,10.};
    const auto initial=stock.Request({0,0,0});
    assert(initial.size()>3800&&initial.size()<4100);
    const auto has=[](const auto& keys,OASIS::GpuTileKey key){
        return std::find(keys.begin(),keys.end(),key)!=keys.end();
    };
    assert(has(initial,{-1,24})&&has(initial,{50,24})&&!has(initial,{-10,-10}));
    assert(initial==stock.Request({0,15000,0}));
    const auto moved=stock.Request({-9000,0,0});
    assert(has(moved,{-20,25})&&!has(moved,{25,25})&&has(moved,{-1,24}));
    assert(stock.Request({0,-2*OASIS::Planet::Radius,0}).empty());
    const auto valid=[](int x,int z){return x>=-6&&x<6&&z>=-4&&z<4;};
    const auto emit=[](int x,int z,auto add){
        for(unsigned i=0;i<3;++i){
            const auto id=uint32_t(1+((z+4)*12+x+6)*3)+i;
            add(Instance{float(10*x)+(.2f+i*4.8f),float(10*z)+.1f,1,0,2,id});
        }
    };
    const auto young=[](uint32_t){return false;};
    PlantPage all{-6,-4,12,8,{}};
    PopulateTrees(all,emit,valid,young);
    assert(all.plants.size()==8u*(12u*2u+1u));
    std::vector<uint32_t> ids;
    for(int z=2;z>=-4;z-=2)for(int x=3;x>=-6;x-=3){
        PlantPage page{x,z,3,2,{}};
        PopulateTrees(page,emit,valid,young);
        for(const auto& p:page.plants)ids.push_back(p.id);
    }
    std::sort(ids.begin(),ids.end());
    assert(ids.size()==all.plants.size());
    for(size_t i=0;i<ids.size();++i)assert(all.plants[i].id==ids[i]);
}
