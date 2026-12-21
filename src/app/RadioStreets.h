#pragma once
#include "../core/EarthRoadMask.h"

namespace OASIS {
// Local density of mapped streets, independent of mesh residency. Never install
// the Montreal mask into the simulation or create extra roads for the radio.
class RadioStreets {
    std::unique_ptr<EarthRoadMask> map;
    double lastX=1.e10,lastZ=1.e10;
    float density{};
public:
    void Load(const std::filesystem::path& file){
        if(std::filesystem::exists(file))map=std::make_unique<EarthRoadMask>(file);
    }
    float Read(WorldPoint relative){
        if(!map||relative.y<=0.)return -1.f;
        const double x=relative.x,z=relative.z;
        const auto& m=*map;
        constexpr double radius=240.;
        if(x<m.west+radius||x>=m.east-radius||z<m.south+radius||z>=m.north-radius)return -1.f;
        if(std::abs(x-lastX)+std::abs(z-lastZ)<4.)return density;
        lastX=x;lastZ=z;
        const double dx=(m.east-m.west)/m.width,dz=(m.north-m.south)/m.height;
        const double u=(x-m.west)/dx-.5,v=(z-m.south)/dz-.5;
        double sum=0.,weight=0.;
        for(int j=int(v-radius/dz);j<=int(v+radius/dz);++j){
            const double b=(j-v)*dz/radius;
            for(int i=int(u-radius/dx);i<=int(u+radius/dx);++i){
                const double a=(i-u)*dx/radius;
                const double w=1.-a*a-b*b;
                if(w<=0.)continue;
                weight+=w;
                if(m.Pixel(size_t(j)*m.width+i))sum+=w;
            }
        }
        density=float(sum/weight);
        return density;
    }
};
}
