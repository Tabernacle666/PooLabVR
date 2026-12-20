#include "../src/app/OceanGeography.h"
#include "../src/forest/PlantStock.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(){
    constexpr auto r=Planet::Radius;
    for(int x=-5000;x<=5000;x+=200)for(int z=-5000;z<=5000;z+=200)
        assert(OceanGeography::Coast({double(x),std::sqrt(r*r-x*x-z*z),double(z)})<0);
    int crossings=0;
    float last=OceanGeography::Coast({0,r,0});
    for(int i=1;i<=40000;++i){
        const auto angle=i*2.*std::acos(-1.)/40000;
        const WorldPoint p{r*std::sin(angle),r*std::cos(angle),0};
        const auto value=OceanGeography::Coast(p);
        if((value>0)!=(last>0))++crossings;
        assert(std::abs(value-last)<1002.);
        for(int face=0;face<6;++face){
            const auto local=Forest::PlantStock::Local(p,face);
            assert(value==OceanGeography::Coast(Forest::PlantStock::Global(local,face)));
        }
        last=value;
    }
    assert(crossings>=2&&crossings%2==0);
    std::cout<<crossings<<" shore crossings\n";
}
