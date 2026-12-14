#include "../src/forest/ForestPages.h"
#include <cassert>
using namespace OASIS::Forest;
int main(){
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
