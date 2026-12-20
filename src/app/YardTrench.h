#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <vector>

namespace OASIS::Matter {
// Metres in the yard's 128 m tangent chart. The ramps have short eased
// transitions so that their grade stays close to 20% through most of the run.
struct YardTrench {
    static constexpr double X=44.,Z=64.,HalfWidth=2.5,HalfLength=15.,Flat=5.;
    static constexpr int Left=int((X-HalfWidth)*10),Right=int((X+HalfWidth)*10);
    static constexpr int Start=int((Z-HalfLength)*10),End=int((Z+HalfLength)*10);
    static constexpr double Area=.01,InitialVolume=200.;
    static bool Contains(int64_t x,int64_t z){return x>=Left&&x<Right&&z>=Start&&z<End;}
    static double Bed(double x,double z){
        if(std::abs(x-X)>HalfWidth+1.e-7)return 0.;
        const double t=std::clamp(HalfLength-std::abs(z-Z),0.,HalfLength-Flat);
        const double run=t<1.?t*t*.5:t>9.?9.-.5*(10.-t)*(10.-t):t-.5;
        return -2.*run/9.;
    }
    // The apron blends back into the survey over 1.5 metres on each side.
    static double Apron(double x,double z){
        return std::max(std::abs(x-X)-HalfWidth,std::abs(z-Z)-HalfLength);
    }
    static size_t Index(int64_t x,int64_t z){return size_t((z-Start)*(Right-Left)+x-Left);}
    std::vector<double> bed;
    double volume=InitialVolume,level{},spill{};
    bool dirty{};
    void Install(){
        bed.resize((Right-Left)*(End-Start));
        for(int z=Start;z<End;++z)for(int x=Left;x<Right;++x)
            bed[Index(x,z)]=Bed((x+.5)*.1,(z+.5)*.1);
    }
    // Single communicating pool. Integrate only when a solid column or the
    // amount of water changes. No increase in mesh work when the level moves.
    void Balance(){
        if(!dirty)return;
        dirty=false;
        double v=0.;
        for(double h:bed)v+=std::max(0.,-h);
        const double capacity=v*Area;
        if(volume>=capacity){
            spill+=volume-capacity;volume=capacity;level=0.;return;
        }
        // Solve sum(max(level-bed,0))*area = volume. Starting at the rim
        // keeps each Newton iterate on the wet side of the convex curve.
        level=0.;
        for(int i=0;i<24;++i){
            double sum=0.;int wet=0;
            for(double h:bed)if(h<level){sum+=level-h;++wet;}
            if(!wet||std::abs(sum*Area-volume)<1.e-10)break;
            level-=(sum-volume/Area)/wet;
        }
    }
};
}
