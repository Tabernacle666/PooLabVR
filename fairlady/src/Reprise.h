#pragma once
#include "ProceduralAudioDSP.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace fairlady {
inline float EaseReprise(float x){
    x=std::clamp(x,0.f,1.f);
    return x*x*(3-2*x);
}
inline AudioControlFrame Reprise(bool gallardo,float t,float displacement,int cylinders,float idle,float peak){
    // Common controlled dyno profile. Linear pulls with eased launches,
    // throttle closure on the shifts and a rev-matched downshift on the coast.


    struct Knot {float time,rpm,gas;bool soft;};
    const Knot path[]={
        {0,idle,.066f,1},{1.52f,idle,.066f,1},{1.7f,idle+300,.64f,1},
        {2.02f,.47f*peak,.12f,1},{2.88f,idle+.018f*peak,.07f,1},
        {3.2f,idle,.07f,1},{3.7f,.25f*peak,.46f,1},{5.5f,.58f*peak,.59f,0},
        {5.63f,.60f*peak,.03f,1},{5.97f,.40f*peak,.2f,1},{6.28f,.42f*peak,.56f,1},
        {7.93f,.58f*peak,.74f,0},{8.45f,.65f*peak,1.f,0},
        {11.24f,peak,.99f,0},{11.32f,peak,.008f,1},{11.57f,.705f*peak,.06f,1},
        {11.78f,.717f*peak,.99f,1},{15.04f,.983f*peak,1.f,0},{15.15f,.986f*peak,0,1},
        {15.42f,.776f*peak,.06f,1},{15.72f,.782f*peak,.88f,1},{17.f,.85f*peak,.91f,0},
        {17.2f,.85f*peak,.006f,1},{19.55f,.513f*peak,.005f,0},
        {19.8f,.65f*peak,.67f,1},{19.96f,.68f*peak,.012f,1},{22.8f,.28f*peak,.008f,0},
        {23.7f,idle,.066f,1},{26.f,idle,.066f,1}};
    int i=1;while(i<int(std::size(path))-1&&t>path[i].time)++i;
    auto a=path[i-1],b=path[i];
    float u=(t-a.time)/(b.time-a.time);
    float rpm=std::lerp(a.rpm,b.rpm,b.soft?EaseReprise(u):u),gas=std::lerp(a.gas,b.gas,EaseReprise(u));
    float load=.045f+.93f*gas;
    AudioControlFrame f{};
    f.engineRunning=true;f.cylinderCount=cylinders;f.rpm=rpm;f.throttle=gas;
    f.combustionLoad=load;f.engineLoad=load;
    f.intakeTemperatureK=304;f.exhaustTemperatureK=550+330*load+110*rpm/peak;
    f.airFlowGps=displacement*rpm/120*1.19f*(gallardo?.97f:.87f)*load;
    f.fuelFlowGps=f.airFlowGps/(14.7f-1.8f*gas);
    f.manifoldPressureBar=-.67f*(1-load);
    f.exhaustPressureBar=.04f+.42f*load*(.38f+.62f*rpm/peak);
    return f;
}

// Short sweep used to compare the firing patterns at the same speed and load.
inline AudioControlFrame FourthPass(float t,float displacement,int count){
    AudioControlFrame f{};
    f.rpm=t<.5f?1350.f:t<3.5f?1350+(t-.5f)*750:t<3.9f?3600-(t-3.5f)*3375:2250.f;
    f.engineRunning=true;f.cylinderCount=count;
    f.throttle=f.engineLoad=f.combustionLoad=.62f;
    f.manifoldPressureBar=-.18f;f.exhaustPressureBar=.29f;
    f.intakeTemperatureK=310;f.exhaustTemperatureK=860;
    f.airFlowGps=displacement*f.rpm/120.f*.62f*1.2f;
    f.fuelFlowGps=f.airFlowGps/14.7f;
    return f;
}
}
