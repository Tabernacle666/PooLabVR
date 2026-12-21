#pragma once
#include "../nacre/Garden.h"
#include "Portal.h"

namespace OASIS::Strates {
// Two polished cuts for placed blocks and sixteen exact rock reliefs.
struct Crystal {
    static constexpr unsigned model=Nacre::Garden::Total;
    static constexpr float depth=.023f;
    // Merge coplanar grain faces into rectangles, including the floor and
    // four internal walls of each pore. Positive local Z points outwards.
    static void relief(MG2::Mesh& m,int variant){
        auto mask=Grain::mask(variant);
        auto point=[](int x,int y,int z){return V{float(x),float(y),float(z)}*(1.f/32);};
        auto quad=[&](V a,V b,V c,V d,V n){
            unsigned k=unsigned(m.vertices.size());
            for(auto p:{a,b,c,d})Nacre::Garden::vertex(m,p,n);
            Nacre::Garden::quad(m,k,k+1,k+2,k+3);
        };
        for(int inset=0;inset<=1;inset++){
            auto bits=mask;if(!inset)for(auto& b:bits)b=~b;
            for(int y=0;y<32;y++)while(bits[y]){
                int x=std::countr_zero(bits[y]),w=std::countr_one(bits[y]>>x);
                uint32_t run=w==32?~0u:((1u<<w)-1)<<x;
                int v=y;while(v<32&&(bits[v]&run)==run){bits[v]&=~run;v++;}
                quad(point(x,y,-inset),point(x+w,y,-inset),point(x+w,v,-inset),point(x,v,-inset),{0,0,1});
            }
        }
        for(int axis=0;axis<2;axis++)for(int k=1;k<32;k++){
            auto lip=[&](int t){
                if(t==32)return 0;
                auto pore=[&](int a){return int(axis?((mask[a]>>t)&1):((mask[t]>>a)&1));};
                return pore(k)-pore(k-1);
            };
            for(int i=0;i<32;){
                int side=lip(i),end=i+1;
                while(end<32&&lip(end)==side)++end;
                if(side){
                    auto at=[&](int t,int z){return axis?point(t,k,z):point(k,t,z);};
                    quad(at(i,0),at(end,0),at(end,-1),at(i,-1),axis?V{0,float(side),0}:V{float(side),0,0});
                }
                i=end;
            }
        }
    }
    static void add(MG2::SceneData& all){
        all.resize(model+2+Grain::variants);
        for(int i=0;i<Grain::variants;i++)relief(all[model+2+i].emplace_back(),i);
        for(int lod=0;lod<2;lod++){
            auto& m=all[model+lod].emplace_back();
            int steps=lod?1:16;
            for(int y=0;y<=steps;y++)for(int x=0;x<=steps;x++){
                float a=float(x)/steps,b=float(y)/steps;
                float nx=(x==0?-1:x==steps?1:.3f*std::sin(a*18+b*11));
                float ny=(y==0?-1:y==steps?1:.27f*std::cos(b*19-a*8));
                auto k=Nacre::Garden::vertex(m,{a,b,0},lod?V{0,0,1}:V{nx*.52f,ny*.52f,1}.unit());
                if(x&&y)Nacre::Garden::quad(m,k-steps-2,k-steps-1,k,k-1);
            }
        }
    }
};
}
