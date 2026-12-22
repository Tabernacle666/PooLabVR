#include "../../src/app/SavannaModels.h"
#include <cstdio>
#include <iostream>
using namespace OASIS::Sweni;
int main(int argc,char** argv){
  for(unsigned i=0;i<5;++i){
    if(argc>1&&atoi(argv[1])!=int(i))continue;
    Form f=Form::For(Species(i));Skin m=Sculpt{f,0}.build();
    std::cout<<i<<" vertices "<<m.vertices.size()<<" triangles "<<m.indices.size()/3<<std::endl;
    Skeleton sk;Action a;a.cycle=.136;a.time=3.;a.moving=.7;sk.pose(f,a);
    for(int j=0;j<5;++j){
      if(j==1){a.drink=i>=2?1.:0.;a.water=.12;a.rest=i==1?1.:0.;a.low=i==0?1.:0.;a.moving=0.;sk.pose(f,a);}
      if(j>=2){a={};a.cycle=.52;a.moving=.86;a.time=5.85;a.calf=i==2&&j==2?1.:0.;a.gaze=1.;a.turn=-.47;a.tilt=.024;sk.pose(f,a);}
      if(j==3){a={};a.time=1.87;a.cycle=.357;a.moving=.814;a.gaze=1.;a.turn=i==2?-.17:-.25;a.tilt=-.051;sk.pose(f,a);}
      if(j==4){a={};a.time=3.91;a.gaze=1.;a.turn=-.19;a.tilt=.034;a.breath=1.;sk.pose(f,a);}
      std::string path="spec"+std::to_string(i)+std::to_string(j)+".raw";
      FILE* out=fopen(path.c_str(),"wb");if(!out)return 1;
      for(auto k:m.indices){
        const auto v=m.vertices.at(k);
        const auto p=v.apply(sk),n=v.apply(sk,true);
        const float h[]{float(p.x),float(p.y),float(p.z),float(n.x),float(n.y),float(n.z),float(v.rgb)};
        if(fwrite(h,sizeof(h),1,out)!=1){fclose(out);return 2;}
      }
      if(fclose(out))return 3;
    }
  }
}
