#pragma once
#include "RiverReach.h"

namespace OASIS {
// The free surface is shared by both eyes, depth, shadows and reflection rays.
// Cell centres hold physical state. Adjacent wet cells share corner heights.
// A dry cell emits no surface, even when the bed is below its neighbours.
struct RiverSheet {
    struct Vertex { double s,n,h,depth,ds,dn; };
    static Vertex Corner(const RiverReach& r,int x,int z){
        const double s=x*r.dx-r.extent,n=z*r.dn-r.bank;
        double sum=0.,depth=0.,count=0.;
        double right=0.,left=0.,nr=0.,nl=0.,front=0.,back=0.,nf=0.,nb=0.;
        for(int j=z-1;j<=z;++j)for(int i=x-1;i<=x;++i){
            if(i<0||j<0||i>=r.Length||j>=r.Width)continue;
            const auto& c=r.Cells()[i+j*r.Length];
            if(c.water<.001)continue;
            sum+=c.Level();depth+=c.water;count++;
            if(i==x){right+=c.Level();nr++;}else{left+=c.Level();nl++;}
            if(j==z){front+=c.Level();nf++;}else{back+=c.Level();nb++;}
        }
        if(count==0.)return {s,n,0.,0.,0.,0.};
        // The two reservoirs provide the stage at their shared boundary.
        const bool mouth=x==0||x==r.Length;
        const double h=mouth?-r.grade*s:sum/count;
        const double ds=nr&&nl?(left/nl-right/nr)/r.dx:0.;
        const double dn=nf&&nb?(back/nb-front/nf)/r.dn:0.;
        return {s,n,h,depth/count,ds,dn};
    }
    template<class Emit> static void Build(const RiverReach& r,Emit emit){
        std::array<Vertex,RiverReach::Length+1> row{},next{};
        for(int z=0;z<=r.Width;++z){
            for(int x=0;x<=r.Length;++x)next[x]=Corner(r,x,z);
            if(z)for(int x=0;x<r.Length;++x){
                if(r.Cells()[x+(z-1)*r.Length].water<.001)continue;
                // across x downstream points out of the planet.
                emit(row[x],next[x],row[x+1]);
                emit(row[x+1],next[x],next[x+1]);
                // Follow the 2 m submerged bed blend into each lake. Stop
                // at the native surface, only over wet boundary cells.
                if(r.Works()&&(x==0||x==r.Length-1)){
                    const int k=x==0?0:r.Length;
                    auto a=row[k],b=next[k];
                    a.s+=x==0?-2.:2.;
                    b.s=a.s;
                    a.ds=a.dn=b.ds=b.dn=0.;
                    if(x==0){
                        emit(a,b,row[k]);emit(row[k],b,next[k]);
                    }else{
                        emit(row[k],next[k],a);emit(a,next[k],b);
                    }
                }
            }
            row.swap(next);
        }
    }
};
}
