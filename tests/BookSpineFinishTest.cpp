#include "../src/app/BookSpineFinish.h"
#include <cassert>
using namespace OASIS::Paper;
int main(){
    assert(ReservedStampPanel(0,.061f)&&ReservedStampPanel(0,.0205f));
    assert(!ReservedStampPanel(0,.041f)&&!ReservedStampPanel(.018f,.061f));
    assert(!ReservedStampPanel(0,-.061f));
    float minGold=1,maxGold=0,minRough=1,maxRough=0;
    for(int y=0;y<512;++y)for(int x=0;x<128;++x){
        const float u=x/127.f,v=y/511.f,pore=GrainHash(x,y,13);
        const auto leather=SpineFinish(u,v,0,pore,42,true);
        assert(leather.gold==0&&leather.metallic==0&&leather.impression==0);
        const auto stamp=SpineFinish(u,v,1,pore,42,true);
        const auto blind=SpineFinish(u,v,1,pore,42,false);
        assert(stamp.gold>0&&stamp.gold<=1&&stamp.metallic<=1);
        assert(blind.gold==0&&blind.metallic==0&&blind.impression>0);
        assert(stamp.roughness>=0&&stamp.roughness<=1);
        minGold=std::min(minGold,stamp.gold);maxGold=std::max(maxGold,stamp.gold);
        minRough=std::min(minRough,leather.roughness);maxRough=std::max(maxRough,leather.roughness);
    }
    assert(maxGold-minGold>.08f&&maxRough-minRough>.15f);
}
