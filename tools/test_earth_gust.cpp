#include "../src/app/EarthGust.h"
#include <cassert>
#include <iostream>
int main(){
    using OASIS::EarthGust::At;
    for(unsigned kind=1;kind<=2;++kind){
        unsigned active=0,events=0;
        float previous=0;
        for(unsigned i=0;i<36000;++i){
            const auto g=At(double(i)/10.,kind);
            assert(g.gain>=0&&g.gain<=1&&std::isfinite(g.phase)&&std::isfinite(g.angle));
            assert(std::abs(g.gain-previous)<.12f);
            if(g.gain>0){++active;if(previous==0)++events;}
            previous=g.gain;
        }
        assert(events>30&&events<85);
        assert(active<36000*.18&&active>36000*.03);
        std::cout<<"Biome "<<kind<<": "<<events<<" gusts/hour, "<<100.*active/36000<<"% active\n";
    }
    assert(At(30,0).gain==0);
}
