// Offline turntable and gait inspection. Independent of the VR executable.
#include "../../src/app/SavannaModels.h"
#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif
#include <cstdio>
#include <cmath>
#include <cstdlib>
using namespace OASIS::Sweni;
constexpr int W=1920,H=W*9/16,S=1280;
struct UV{float x,y,z;};
struct RGB{unsigned char r,g,b;};
struct TV {UV a,b;float light,r,g,blue;};
struct Lens{
    V x,y,z,o;
    double scale; int w,h;
    Lens(V aim,V dir,double width,int w,int h):z(dir.normal()),o(aim),scale(w/width),w(w),h(h){
        x=z.cross({0,1,0}).normal();y=z.cross(x).normal();
    }
    UV operator()(V p)const{
        auto q=p-o;return {float(w*.5+x.dot(q)*scale),float(h*.5+y.dot(q)*scale),float(z.dot(q))};
    }
};
struct Photo {
    Lens view,lamp;
    std::vector<float> depth,shade;
    std::vector<RGB> image;
    double width;bool water;
    Photo(V aim,double w,double az,double altitude,bool pool):view(aim,{sin(az),altitude,-cos(az)},w,W,H),
        lamp({aim.x,aim.y*.73,0},{.63,1.,-.37},w*1.34,S,S),depth(W*H,-500.f),shade(S*S,-500.f),image(W*H),width(w),water(pool){}
    float shadow(UV a,int spread,float bias)const {
        int x=int(a.x),y=int(a.y);if(x<12||x>=S-12||y<12||y>=S-12)return 0.;
        int p=y*S+x;float d=a.z+bias;
        float sum=0.f;
        for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i)sum+=shade[p+i*spread+j*spread*S]>d;
        return sum/9.f;
    }
    template<bool casting>void draw(const TV& va,const TV& vb,const TV& vc){
        const auto a=casting?va.b:va.a,b=casting?vb.b:vb.a,c=casting?vc.b:vc.a;
        const float xx=b.x-a.x,xy=b.y-a.y,yx=c.x-a.x,yy=c.y-a.y;
        const float determinant=xx*yy-xy*yx;
        if(fabsf(determinant)<1.e-6f)return;
        constexpr int w=casting?S:W,h=casting?S:H;
        const int x0=std::max(0,int(std::min({a.x,b.x,c.x}))),x1=std::min(w-1,int(std::max({a.x,b.x,c.x})));
        const int y0=std::max(0,int(std::min({a.y,b.y,c.y}))),y1=std::min(h-1,int(std::max({a.y,b.y,c.y})));
        auto dst=casting?shade.data():depth.data();
        float iz=1.f/determinant;
        for(int y=y0;y<=y1;++y){
            float dy=y-a.y;
            for(int x=x0;x<=x1;++x){
                float dx=x-a.x,u=(dx*yy-dy*yx)*iz,v=(dy*xx-dx*xy)*iz,t=1.f-u-v;
                if(t<0||u<0||v<0)continue;
                const float z=a.z*t+b.z*u+c.z*v;int p=y*w+x;
                if(z<=dst[p])continue;
                dst[p]=z;
                if constexpr(!casting){
                    UV projected{va.b.x*t+vb.b.x*u+vc.b.x*v,va.b.y*t+vb.b.y*u+vc.b.y*v,va.b.z*t+vb.b.z*u+vc.b.z*v};
                    float light=va.light*t+vb.light*u+vc.light*v;
                    float k=light*(1.f-.33f*shadow(projected,1,width*.0032f));
                    auto channel=[k](float x){return (unsigned char)std::min(255.f,k*x);};
                    image[p]={channel((va.r*t+vb.r*u+vc.r*v)*1.065f),channel(va.g*t+vb.g*u+vc.g*v),channel((va.blue*t+vb.blue*u+vc.blue*v)*.966f)};
                }
            }
        }
    }
    void place(const Skin& skin,Form f,Action a,double scale,V offset,std::vector<TV>& table){
        Skeleton s;s.pose(f,a);table.resize(skin.vertices.size());
        V rim=V{-.61,.54,.76}.normal();
        for(unsigned i=0;i<table.size();i++){
            const auto& v=skin.vertices[i];auto& t=table[i];
            auto p=v.apply(s)*scale+offset;
            auto n=v.apply(s,true);
            float sun=std::max(0.,lamp.z.dot(n)),q=std::max(0.,rim.dot(n));
            float light=.862f+sun*.48f+q*q*.28f+.172f*n.y;
            t={view(p),lamp(p),light,float(v.rgb>>16),float((v.rgb>>8)&255),float(v.rgb&255)};
        }
        const auto& k=skin.indices;
        for(size_t i=0;i<k.size();i+=3)draw<true>(table[k[i]],table[k[i+1]],table[k[i+2]]);
    }
    void model(const Skin& skin,const std::vector<TV>& table){
        const auto& k=skin.indices;
        for(size_t i=0;i<k.size();i+=3)draw<false>(table[k[i]],table[k[i+1]],table[k[i+2]]);
    }
    void floor(double t){
        const auto right=view.x*(1./view.scale);
        auto d=lamp(right);auto zero=lamp({});
        float dx=d.x-zero.x,dy=d.y-zero.y,dz=d.z-zero.z;
        for(int y=0;y<H;++y){
            V left=view.o+view.y*((y-H*.5)/view.scale)+view.x*(-width*.5);
            double z=-left.y/view.z.y;
            V p=left+view.z*z;
            UV first=lamp(p);
            float h=float(y)/H;
            for(int x=0;x<W;++x){
                int i=y*W+x;
                if(depth[i]>z)continue;
                UV l{first.x+dx*x,first.y+dy*x,first.z+dz*x};
                float radial=(x-W*.5f)/W;
                float k=1.08f-.115f*h-.14f*radial*radial-.068f*(h-.5f)*(h-.5f);
                if(l.x>12&&l.x<S-12&&l.y>12&&l.y<S-12){
                    float occl=shadow(l,3,.001f)+shadow(l,7,.001f)+shadow(l,10,.001f);
                    k*=1.-occl*.109;
                }
                RGB base=water?RGB{146,133,107}:RGB{202,179,142};
                image[i]={(unsigned char)(base.r*k),(unsigned char)(base.g*k),(unsigned char)(base.b*k)};
            }
        }
    }
};
int main(int argc,char** argv){
#if defined(_WIN32)
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    const int fps=30;
    for(int shot=0;shot<7;++shot){
        if(argc>2&&atoi(argv[2])!=shot)continue;
        int species[]={1,0,1,2,2,3,4};
        auto f=Form::For(Species(species[shot]));
        auto m=Sculpt{f,0}.build();
        int frames[]={99,126,90,132,204,136,162};
        int count=frames[shot];
        const int step=argc>1?std::max(1,atoi(argv[1])):1;
        fprintf(stderr,"shot %d\n",shot);
        #pragma omp parallel for ordered schedule(dynamic,1) num_threads(6)
        for(int j=0;j<count;j+=step){
            double t=j/double(fps),u=j/double(count);
            double widths[]={1.96,3.25,3.22,10.8,6.46,4.87,4.57};
            double angles[]={.595,.116,.222,.95,.318,.11,.53};
            double elevations[]={.058,.088,.152,.208,.115,.141,.072};
            V aims[]={{.662,.76,0},{.027,.578,0},{-.021,.37,0},{.355,1.624,0},{.644,1.54,0},{.384,.911,0},{.397,.772,0}};
            double az=angles[shot]+(shot==0?.40:shot==3?-.33:.326)*smooth(u);
            double w=widths[shot];
            V at=aims[shot],delta{};
            Action a;
            a.time=t+1.07;
            if(shot==0){
                a.gaze=smooth((t-.27)/1.2);a.turn=-.458;a.tilt=-.043;
            }
            if(shot==1){
                a.cycle=.15+t*.805;
                a.moving=1.;a.low=.84*(1.-smooth((u-.24)*2.));
                a.gaze=smooth((u-.485)/.345);a.turn=-.56;
            }
            if(shot==2){a.rest=1.;a.time=t+2.75;az+=.412;}
            if(shot==3){a.moving=1.;a.cycle=.66+t*.568;}
            if(shot==4){a.time=t;a.drink=1.;a.water=.028;}
            if(shot==5){
                double x=std::min(std::max((t-1.35)*1.22,0.),1.);
                a.moving=1.-smooth(x);
                a.drink=smooth((t-2.)*.95);
                a.cycle=.674*(std::min(1.35,t)+(x-x*x*x+.5*x*x*x*x)/1.22);
                delta.y=-.033*a.drink;
            }
            if(shot==6){
                double mud=1.-smooth((u-.24)/.68);
                a.breath=1.*mud;
                a.moving=(1.-mud)*.91;
                a.cycle=phase(.45+t*.658);
                delta.y=-Form::hippoWaterline*mud;
                at.y-=.669*mud;
                at.x+=1.17*mud;
                w-=2.05*mud;
            }
            Photo pic(at,w,az,elevations[shot],shot>=4);
            std::vector<TV> primary,secondary,calf;
            if(shot==3){
                auto b=a;b.cycle+=.32;b.time+=.97;
                pic.place(m,f,b,.937,{1.98,0,.26},secondary);
                auto c=a;c.cycle=.04+t*1.18;c.time+=2.57;c.calf=1.;
                pic.place(m,f,c,.475,{.041,0,-.72},calf);
                delta={-2.,0,.21};
            }
            pic.place(m,f,a,1.,delta,primary);
            pic.model(m,primary);
            if(shot==3){pic.model(m,secondary);pic.model(m,calf);}
            pic.floor(t);
            #pragma omp ordered
            fwrite(pic.image.data(),sizeof(RGB),W*H,stdout);
        }
    }
}
