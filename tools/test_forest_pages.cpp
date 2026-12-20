#include "../src/forest/PlantStock.h"
#include <cassert>
#include <set>
using namespace OASIS::Forest;
int main(){
    const PlantStock stock{{},-5000.,-5000.,10.};
    const auto initial=stock.Request({0,0,0},7000.);
    assert(initial.size()>3800&&initial.size()<4100);
    const auto has=[](const auto& keys,OASIS::GpuTileKey key){
        return std::find(keys.begin(),keys.end(),key)!=keys.end();
    };
    assert(has(initial,{-1,24})&&has(initial,{50,24})&&!has(initial,{-10,-10}));
    assert(initial==stock.Request({0,15000,0},7000.));
    const auto moved=stock.Request({-9000,0,0},7000.);
    assert(has(moved,{-20,25})&&!has(moved,{25,25})&&has(moved,{-1,24}));
    for(int face=0;face<6;++face){
        const auto direction=PlantStock::Global({0,1,0},face);
        const auto point=stock.body.center+direction*OASIS::Planet::Radius;
        const auto keys=stock.Request(point,7000.);
        std::set<OASIS::GpuTileKey> unique(keys.begin(),keys.end());
        assert(keys.size()==unique.size()&&keys.size()>3800&&keys.size()<4100);
        for(int z=-100;z<=1100;z+=5)for(int x=-100;x<=1100;x+=5){
            auto owner=stock.Owner(x,z,face);
            assert(owner&&owner->layer==face);
            auto page=stock.Page(*owner);
            assert(page.x<=x&&x<page.x+page.width&&page.z<=z&&z<page.z+page.depth);
            if(std::hypot(x-500,z-500)<690)assert(unique.contains(*owner));
        }
    }
    const auto edge=stock.body.center+OASIS::WorldPoint{1,1,1}*(OASIS::Planet::Radius/std::sqrt(3.));
    const auto seam=stock.Request(edge,7000.);
    std::set<int> faces;
    for(auto k:seam)faces.insert(k.layer);
    assert(faces==std::set<int>({0,2,4}));
    const auto valid=[](int x,int z){return x>=-6&&x<6&&z>=-4&&z<4;};
    const auto emit=[](int x,int z,int,auto add){
        for(unsigned i=0;i<3;++i){
            const auto id=uint32_t(1+((z+4)*12+x+6)*3)+i;
            Instance plant{float(10*x)+(.2f+i*4.8f),float(10*z)+.1f,1,0,2,id};
            add(plant,OASIS::WorldPoint{plant.x,0,plant.z});
        }
    };
    const auto young=[](uint32_t){return false;};
    const auto single=[](auto...){return false;};
    PlantPage all{-6,-4,12,8,{}};
    PopulateTrees(all,emit,valid,young,single);
    assert(all.plants.size()==8u*(12u*2u+1u));
    std::vector<uint32_t> ids;
    for(int z=2;z>=-4;z-=2)for(int x=3;x>=-6;x-=3){
        PlantPage page{x,z,3,2,{}};
        PopulateTrees(page,emit,valid,young,single);
        for(const auto& p:page.plants)ids.push_back(p.id);
    }
    std::sort(ids.begin(),ids.end());
    assert(ids.size()==all.plants.size());
    for(size_t i=0;i<ids.size();++i)assert(all.plants[i].id==ids[i]);

    // The same physical point must sample the same botanical field,
    // even at a corner shared by three recipe orientations.
    const auto field=[](double x,double z){return float(std::sin(x/200.)+std::cos(z/80.));};
    const auto local=[&](OASIS::WorldPoint p,int f){
        return PlantStock::Local(p-stock.body.center,f)+stock.body.center;
    };
    for(int f:faces)
        assert(std::abs(stock.Field(local(edge,f),f,field)-stock.Field(edge,0,field))<1.e-5);
    // Two roots on opposite sides. Generate the later side first to
    // ensure its decision is independent of the other page's residency.
    const auto pair=[&](double separation){
        const auto r=OASIS::Planet::Radius;
        const auto a=std::sqrt((r*r-separation*separation*.25)*.5);
        const auto b=separation/std::sqrt(8.);
        const auto first=stock.body.center+OASIS::WorldPoint{a-b,a+b,0};
        const auto second=stock.body.center+OASIS::WorldPoint{a+b,a-b,0};
        const auto axis=[&](OASIS::WorldPoint root,int f){
            return int(std::floor((local(root,f).x-stock.left)/stock.step));
        };
        const auto candidate=[&](int x,int z,int f,auto add){
            if(z!=500||(f!=0&&f!=2))return;
            const auto root=f==0?first:second;
            if(x==axis(root,f))add(Instance{0,0,1,0,2,uint32_t(f+1)},local(root,f));
        };
        size_t count=0;
        for(int f:{2,0}){
            PlantPage page{axis(f==0?first:second,f),500,1,1,{}};
            page.key.layer=f;
            PopulateTrees(page,candidate,[](int,int){return true;},young,
                [&](auto p,int frame,double gap,auto check){return stock.Earlier(p,frame,gap,check);});
            count+=page.plants.size();
        }
        return count;
    };
    assert(pair(1.)==1);
    assert(pair(3.)==2);
}
