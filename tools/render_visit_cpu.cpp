// Standalone geometry review. Uses PlanetSurface::Select / Warp and EarthMaterialCut.
// Diagnostic palette and lighting only. Does not emulate the DXR shaders.
#include "EarthPanorama.h"
#include "EarthMaterialCut.h"
#include <cassert>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <vector>
using namespace OASIS;
using namespace OASIS::Tour;
namespace fs=std::filesystem;
static WorldPoint Cross(WorldPoint a,WorldPoint b){
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
struct Frame {
    static constexpr int w=864,h=576;
    static constexpr double focal=w/2.;
    struct Pixel {unsigned char r,g,b;};
    static_assert(sizeof(Pixel)==3);
    std::vector<double> depth=std::vector<double>(w*h,0.);
    std::vector<Pixel> rgb=std::vector<Pixel>(w*h);
    WorldPoint eye,up,right,forward,sun;
    size_t faces{};
    Frame(const Planet& body,Camera cam):eye(body.center+cam.up*(Planet::Radius+cam.altitude)),up(cam.up),
        right(Cross(up,cam.forward)),forward(cam.forward),sun((up-right+forward)*(1./std::sqrt(3.))){
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            const double t=std::min(1.,2.*y/h);
            rgb[y*w+x]={uint8_t(82+137*t),uint8_t(151+80*t),uint8_t(206+35*t)};
        }
    }
    WorldPoint Local(WorldPoint q)const{
        q=q-eye;
        return {Inner(q,right),Inner(q,up),Inner(q,forward)};
    }
    static WorldPoint Project(WorldPoint q){return {w*.5+focal*q.x/q.z,h*.5-focal*q.y/q.z,1./q.z};}
    void Triangle(WorldPoint a,WorldPoint b,WorldPoint c,unsigned color,double shade){
        const int left=int(std::clamp(std::floor(std::min({a.x,b.x,c.x})),0.,double(w)));
        const int top=int(std::clamp(std::floor(std::min({a.y,b.y,c.y})),0.,double(h)));
        const int end=int(std::clamp(std::ceil(std::max({a.x,b.x,c.x})),0.,double(w)));
        const int bottom=int(std::clamp(std::ceil(std::max({a.y,b.y,c.y})),0.,double(h)));
        const auto u=b-a,v=c-a;
        const double det=u.x*v.y-u.y*v.x;
        if(!det)return;
        for(int y=top;y<bottom;++y)for(int x=left;x<end;++x){
            const double dx=x+.5-a.x,dy=y+.5-a.y;
            const double s=(dx*v.y-dy*v.x)/det,t=(u.x*dy-u.y*dx)/det;
            if(s<0||t<0||s+t>1)continue;
            const double iz=a.z+u.z*s+v.z*t;
            const int i=y*w+x;
            if(iz<=depth[i])continue;
            depth[i]=iz;
            const double fog=1.-std::exp(-1./(iz*18000.));
            auto channel=[&](int shift,double farColor){
                return uint8_t(std::clamp(std::lerp(((color>>shift)&255)*shade,farColor,fog),0.,255.));
            };
            rgb[i]={channel(16,203),channel(8,218),channel(0,234)};
        }
    }
    void Draw(WorldPoint a,WorldPoint b,WorldPoint c,const EarthMaterialCut& cut){
        ++faces;
        const auto m=cut.Material((a+b+c)*(1./3.));
        auto n=Cross(b-a,c-a);
        if(!n.Length())return;
        n=n*((Inner(n,up)<0?-1.:1.)/n.Length());
        const double shade=m.Water()?1.:.52+.78*std::max(0.,Inner(n,sun));
        WorldPoint p[]={Local(a),Local(b),Local(c)},q[4];int count=0;
        constexpr double nearPlane=.05;
        for(int i=0;i<3;++i){
            const auto x=p[i],y=p[(i+1)%3];
            if(x.z>=nearPlane)q[count++]=Project(x);
            if((x.z<nearPlane)!=(y.z<nearPlane))q[count++]=Project(x+(y-x)*((nearPlane-x.z)/(y.z-x.z)));
        }
        for(int i=2;i<count;++i)Triangle(q[0],q[i-1],q[i],EarthBiomes[m.biome].rgb,shade);
    }
    void Render(const PlanetSurface& s,const fs::path& path){
        const EarthMaterialCut cut{*ActiveEarthAtlas,s.body.center,eye,focal};
        const auto reach=(std::ceil(s.HorizonChord(eye)/s.Page)+1.)*s.Page;
        s.Select(eye,std::max(reach,s.Stock),focal,{},[&](WorldPoint a,WorldPoint b,WorldPoint c){
            const auto x=Local(a),y=Local(b),z=Local(c);
            if(std::max({x.z,y.z,z.z})<=0.)return;
            for(double sign:{-1.,1.})if(std::min({sign*x.x-x.z,sign*y.x-y.z,sign*z.x-z.z})>0.)return;
            cut.Visit(s.Warp(a),s.Warp(b),s.Warp(c),[&](WorldPoint i,WorldPoint j,WorldPoint k){Draw(i,j,k,cut);});
        });
        std::ofstream file(path,std::ios::binary);
        file<<"P6\n"<<w<<" "<<h<<"\n255\n";
        file.write(reinterpret_cast<const char*>(rgb.data()),std::streamsize(rgb.size()*sizeof(Pixel)));
        if(!file)throw std::runtime_error("write failed");
    }
};
int main(int argc,char** argv){
    if(argc<4){std::cerr<<"render AFTER_ATLAS BEFORE_ATLAS OUTPUT [SITE_KEY ...]\n";return 2;}
    const fs::path dir=argv[3];fs::create_directories(dir);
    const PlanetSurface s{{},5000.};
    EarthFlight flight(1.52);flight.SetHalfAngle(std::atan(Frame::h/(2.*Frame::focal)));
    std::vector<const Place*> places;
    for(auto& group:groups)for(int i=0;i<group.Count();++i){
        const auto& p=group.places[i];
        if(argc==4||std::find(argv+4,argv+argc,Key(p))!=argv+argc)places.push_back(&p);
    }
    std::vector<Camera> poses(places.size());
    std::ofstream log(dir/"views.csv");
    log<<"pass,key,lat,lon,bearing,altitude_m,agl_m,atlas_at_site_m,biome,drawn_faces,raised_m\n";
    for(int pass=1;pass<=2;++pass){
        ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[pass]);
        #pragma omp parallel for schedule(dynamic)
        for(int i=0;i<int(places.size());++i){
            const auto& p=*places[i];
            const auto floor=[&](WorldPoint q){
                const auto surface=s.RadialContact(q);
                return surface?s.body.Altitude(*surface):double(ActiveEarthAtlas->At(q-s.body.center).height);
            };
            if(pass==1)poses[i]=Panorama(s.body,flight,p,floor);
            auto cam=poses[i];
            const double ground=floor(s.body.center+cam.up*Planet::Radius);
            cam.altitude=std::max(cam.altitude,ground+flight.EyeHeight());
            const auto c=EarthGeo::Geographic(cam.up);
            const auto bearing=std::atan2(Inner(cam.forward,EarthGeo::LongitudeEast(c.lon)),
                Inner(cam.forward,EarthGeo::Direction(c.lat+90.,c.lon)))/EarthGeo::Rad;
            const auto site=ActiveEarthAtlas->At(EarthGeo::Coord{p.lat,p.lon});
            Frame frame(s.body,cam);
            frame.Render(s,dir/(Key(p)+(pass==1?"_after.ppm":"_before.ppm")));
            #pragma omp critical
            {
                log<<std::setprecision(12)<<(pass==1?"after":"before")<<","<<Key(p)<<","<<c.lat<<","<<c.lon<<","
                   <<bearing<<","<<cam.altitude<<","<<cam.altitude-ground<<","<<site.height<<","<<int(site.biome)
                   <<","<<frame.faces<<","<<cam.altitude-poses[i].altitude<<std::endl;
            }
        }
    }
}
