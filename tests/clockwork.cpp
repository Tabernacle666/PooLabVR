#include "../strates/Portal.h"
#include <cassert>
#include <iostream>
using namespace OASIS;
int main(){
 Strates::Portal p;Maree::Input in{};in.focus=true;
 for(int i=0;i<9;i++){
 in.aim={(i%3-1)*352/872.f,(126-75-i/3*54)/872.f,0};
 assert(p.hover(in)==i);}
 in.aim={};
 for(int i=6;i<9;i++){p.enter(i);auto& r=*p.room;
 for(int k=0;k<10;k++)r.tick(in,in,1.f/120);
 r.build();std::cout<<r.mesh.mesh.size()<<std::endl;
 if(i==8){in.dir={1,0,0};r.mob[0].p=r.eye+Maree::V{2,0,0};in.trigger=true;
 for(int k=0;k<135;k++){r.tick(in,in,1.f/120);in.trigger=false;r.build();}
 assert(r.score==1&&r.phase==0);}
 p.home();assert(!p.room);}
}
