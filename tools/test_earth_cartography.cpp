// Regression: vertex coast vs former texture vs MG2 material faces. Output
// contains two interleaved 8-bit land coverage samples per pixel (vertex, legacy map).
#include "../src/core/PlanetSurface.h"
#include "LegacyEarthCartography.h"
#include "../src/core/EarthMaterialCut.h"
#include <cassert>
#include <chrono>
#include <iostream>
using namespace OASIS;
static EarthGeo::Coord ShaderGeo(WorldPoint p){
    const auto east=EarthGeo::East(),up=EarthGeo::Up(),north=EarthGeo::North();
    const float x=float(p.x),y=float(p.y),z=float(p.z);
    const float along=y*float(north.z)-z*float(up.z);
    const float a=along*float(east.y)+x*float(east.x);
    const float b=-along*float(east.x)+x*float(east.y);
    return {std::atan2(y*float(up.z)+z*float(north.z),std::hypot(a,b))/EarthGeo::Rad,
            std::atan2(b,a)/EarthGeo::Rad};
}
static double Coverage(const EarthCartography& map,EarthGeo::Coord c){
    const auto x=(c.lon+180.)/360.*map.width-.5,y=(90.-c.lat)/180.*map.height-.5;
    const int i=int(std::floor(x)),j=int(std::floor(y));
    const auto land=[&](int u,int v){
        const auto col=(u+int(map.width))%int(map.width),row=std::clamp(v,0,int(map.height)-1);
        return std::to_integer<unsigned>(map.bytes[4*(size_t(row)*map.width+col)+3])/255.;
    };
    return std::lerp(std::lerp(land(i,j),land(i+1,j),x-i),std::lerp(land(i,j+1),land(i+1,j+1),x-i),y-j);
}
int main(int argc,char** argv){
    assert(argc>=2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    const auto start=std::chrono::steady_clock::now();
    const EarthCartography map(atlas);
    std::cout<<map.width<<"x"<<map.height<<" bytes="<<map.bytes.size()<<" mips="<<map.offsets.size()
             <<" bake_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<"\n";
    assert(map.offsets.back()+4==map.bytes.size());
    for(double lat:{-90.,-45.,0.,45.,81.,83.,90.}){
        assert(std::abs(Coverage(map,{lat,-180.})-Coverage(map,{lat,180.}))<1.e-8);
        for(double lon:{-179.99,-73.65,0.,150.,179.99}){
            const auto coord=ShaderGeo(EarthGeo::Direction(lat,lon)*Planet::Radius);
            assert(std::abs(coord.lat-lat)<.0001);
            if(std::abs(lat)<90.)assert(std::abs(std::remainder(coord.lon-lon,360.))<.0001);
        }
    }
    for(uint32_t y=0;y<map.height;y+=13)for(uint32_t x=0;x<map.width;x+=17){
        const EarthGeo::Coord c{90.-(y+.5)*180./map.height,(x+.5)*360./map.width-180.};
        assert((Coverage(map,c)<.5)==atlas.At(c).Water());
    }
    constexpr int width=1100,height=920;
    constexpr double focal=1600.,altitude=1800000.;
    const PlanetSurface s{{},5000.,1000.};
    const auto up=EarthGeo::Direction(70.,-82.),east=EarthGeo::LongitudeEast(-82.),north=EarthGeo::Direction(160.,-82.);
    const auto eye=s.body.center+up*(Planet::Radius+altitude);
    auto resident=s.MeasuredPages();
    const auto keys=s.Request(eye,s.fineReach);
    resident.insert(keys.begin(),keys.end());
    std::vector<double> depth(width*height,INFINITY);
    std::vector<uint8_t> data(2*width*height);
    std::vector<bool> truth(width*height);
    size_t triangles=0,refined=0;
    std::vector<uint8_t> expected(width*height),actual(width*height);

    const EarthMaterialCut cut{atlas,s.body.center,eye,std::ceil(focal/1.1/64.)*64.};
    double largest=0.,sag=0.;
    struct Point{double x,y,z,land;WorldPoint relative;};
    const auto project=[&](WorldPoint p){
        const auto q=p,v=q-eye;
        const double z=-EarthGeo::Dot(v,up);
        return Point{width*.5+focal*EarthGeo::Dot(v,east)/z,height*.5-focal*EarthGeo::Dot(v,north)/z,
                     z,atlas.At(q-s.body.center).Water()?0.:1.,q-s.body.center};
    };
    const auto raster=[&](WorldPoint a,WorldPoint b,WorldPoint c,bool split){
        const auto biome=atlas.At((a+b+c)*(1./3.)-s.body.center).biome;
        if(split)++refined;

        const auto A=project(a),B=project(b),C=project(c);
        const int left=std::max(0,int(std::floor(std::min({A.x,B.x,C.x}))));
        const int top=std::max(0,int(std::floor(std::min({A.y,B.y,C.y}))));
        const int right=std::min(width,int(std::ceil(std::max({A.x,B.x,C.x}))));
        const int bottom=std::min(height,int(std::ceil(std::max({A.y,B.y,C.y}))));
        if(left>=right||top>=bottom)return;

        const auto edge=[](Point p,Point q){return std::hypot(p.x-q.x,p.y-q.y);};
        if(!split)largest=std::max({largest,edge(A,B),edge(B,C),edge(C,A)});
        const auto det=(B.x-A.x)*(C.y-A.y)-(B.y-A.y)*(C.x-A.x);
        if(std::abs(det)<1.e-12)return;
        for(int y=top;y<bottom;++y)for(int x=left;x<right;++x){
            const auto i=y*width+x;
            const auto u=x+.5-A.x,v=y+.5-A.y;
            const auto j=(u*(C.y-A.y)-v*(C.x-A.x))/det,k=(v*(B.x-A.x)-u*(B.y-A.y))/det;
            if(j<0||k<0||j+k>1.)continue;
            const auto l=(1.-j-k)/A.z,m=j/B.z,n=k/C.z,d=1./(l+m+n);
            if(d>=depth[i])continue;
            depth[i]=d;
            const auto p=(A.relative*l+B.relative*m+C.relative*n)*d;
            if(split){actual[i]=biome;continue;}
            expected[i]=atlas.At(p).biome;
            truth[i]=EarthBiomes[expected[i]].bed!=EarthBed::Eau;
            data[2*i]=((l*A.land+m*B.land+n*C.land)*d>=.5)?255:0;
            data[2*i+1]=uint8_t(std::lround(Coverage(map,ShaderGeo(p))*255.));
        }
    };
    bool split=false,local=true;
    const auto triangle=[&](WorldPoint a,WorldPoint b,WorldPoint c){
        const auto mid=(a+b+c)*(1./3.);
        a=s.Warp(a);b=s.Warp(b);c=s.Warp(c);
        if(split){
            if(local){raster(a,b,c,true);return;}
            cut.Visit(a,b,c,[&](WorldPoint u,WorldPoint v,WorldPoint w){raster(u,v,w,true);});
        }
        else{
            ++triangles;
            sag=std::max(sag,-s.body.Altitude(mid)*focal/(mid-eye).Length());
            raster(a,b,c,false);
        }
    };
    for(auto k:keys)s.Generate(k,triangle);
    local=false;
    const auto reach=(std::ceil(s.HorizonChord(eye)/s.Page)+1.)*s.Page;
    s.Select(eye,reach,std::ceil(focal/1.1/64.)*64.,resident,triangle);
    assert(std::all_of(depth.begin(),depth.end(),[](double d){return std::isfinite(d);}));
    split=true;local=true;
    std::fill(depth.begin(),depth.end(),INFINITY);
    for(auto k:keys)s.Generate(k,triangle);
    local=false;
    s.Select(eye,reach,cut.projection,resident,triangle);
    size_t count=0,oldErrors=0,newErrors=0,coast=0,mismatch=0;
    for(size_t i=0;i<depth.size();++i)if(std::isfinite(depth[i])){
        coast+=(EarthBiomes[actual[i]].bed!=EarthBed::Eau)!=truth[i];
        mismatch+=expected[i]!=actual[i];
        ++count;oldErrors+=(data[2*i]>=128)!=truth[i];newErrors+=(data[2*i+1]>=128)!=truth[i];
    }
    std::cout<<"triangles="<<triangles<<" max_edge_px="<<largest<<" max_centroid_sag_px="<<sag
             <<" pixels="<<count<<" vertex_errors="<<oldErrors<<" legacy_map_errors="<<newErrors<<"\n";
    std::cout<<"refined="<<refined<<" shore_errors="<<coast<<" class_errors="<<mismatch<<std::endl;
    assert(count==depth.size()&&sag<=1.1&&oldErrors>0&&newErrors<oldErrors);
    assert(refined>triangles&&coast<newErrors&&mismatch<count/100);
    if(argc>2)std::ofstream(argv[2],std::ios::binary).write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()));
}
