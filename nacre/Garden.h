#pragma once
#include "Terra.h"
#include "../mg2/Mg2Catalog.h"
#include "../maree/World.h"

namespace OASIS::Nacre {
using namespace OASIS::Maree;
struct Garden {
    enum Model { Parasol=4, Meadow, Globe, Total=Globe+6 };
    static constexpr int rings[]={0,102,134,159,186,209,232};
    enum Material { Bark=1, Jade, Petal, Filament, Pollen, Blade, Bud };
    using Mesh=MG2::Mesh;
    static unsigned vertex(Mesh& m,V p,V n,float u=0,float v=0){
        m.vertices.push_back({{p.x,p.y,p.z},{n.x,n.y,n.z},{u,v}});
        return unsigned(m.vertices.size()-1);
    }
    static void quad(Mesh& m,unsigned a,unsigned b,unsigned c,unsigned d){
        m.indices.insert(m.indices.end(),{a,b,c,a,c,d});
    }
    // Complete spherical shell. Close rings are in metres at tyre resolution.
    // Outer rings contract to a single antipode. UVs carry the displacement
    // envelope into MG2's attribute error metric, not a painted height map.
    static float arcAt(int k,float d){
        float t=std::max(0,k-102)/130.f;
        return (.04f*d+5*t)*(1-t)+250*t*t*t+(float(Terra::R)*pi-250)*std::pow(t,7.f);
    }
    static Mesh body(int lo,int hi){
        Mesh m;
        constexpr int extent=232,side=extent*2+1;
        constexpr float R=float(Terra::R);
        std::vector<unsigned> index(side*side);
        for(int j=-hi;j<=hi;j++)for(int i=-hi;i<=hi;i++){
            int k=std::max(std::abs(i),std::abs(j));
            if(k<lo)continue;
            float d=std::hypot(float(i),float(j)),arc=arcAt(k,d);
            float a=arc/R,scale=R*std::sin(a)/std::max(d,1.f);
            V p={scale*i,-2*R*std::sin(a*.5f)*std::sin(a*.5f),scale*j};
            if(k==extent)p={0,-2*R,0};
            float error=k<126?.04f:std::min(2.f,.02f*arc);
            index[(j+extent)*side+i+extent]=vertex(m,p,(p+V{0,R,0})*(1/R),error*(i&1),error*(j&1));
            m.boundary.push_back((lo&&k==lo)||(k==hi&&hi<extent));
        }
        for(int j=-hi;j<hi;j++)for(int i=-hi;i<hi;i++){
            if(i>=-lo&&i<lo&&j>=-lo&&j<lo)continue;
            int n=(j+extent)*side+i+extent;
            quad(m,index[n],index[n+1],index[n+side+1],index[n+side]);
        }
        return m;
    }
    static void tube(Mesh& m,V a,V b,float r,float s,int sides=7){
        V dir=(b-a).unit(),u=cross(dir,std::abs(dir.y)>.93f?V{1,0,0}:up).unit(),v=cross(dir,u);
        unsigned k=unsigned(m.vertices.size());
        for(int j=0;j<sides;j++){
            float angle=tau*j/sides;
            V n=u*std::cos(angle)+v*std::sin(angle);
            vertex(m,a+n*r,n);vertex(m,b+n*s,n);
        }
        for(int j=0;j<sides;j++){
            unsigned x=k+2*j,y=k+2*((j+1)%sides);
            quad(m,x,y,y+1,x+1);
        }
    }
    // Folded, broad lanceolate leaves with a raised midrib and pendant tips.
    static void leaf(Mesh& m,Mesh& vein,V root,float angle,float len,float width,float rise,float sag){
        V axis=polar(angle,1),across=polar(angle+pi*.5f,1);
        V prev=root;
        for(int j=0;j<=8;j++){
            float t=j/8.f,bulge=std::sin(pi*t),w=width*(.009f+bulge*(.63f+t*.76f));
            V p=root+axis*(len*t)+up*(rise*t+.28f*len*bulge-sag*t*t);
            V normal=(up-axis*(rise/len+.88f*std::cos(pi*t)-2*sag*t/len)).unit();
            unsigned k=vertex(m,p-across*w-up*(.26f*w),(normal-across*.33f).unit());
            vertex(m,p,normal);vertex(m,p+across*w-up*(.26f*w),(normal+across*.33f).unit());
            if(j){
                quad(m,k-3,k-2,k+1,k);quad(m,k-2,k-1,k+2,k+1);
                tube(vein,prev,p,.014f,.012f,3);
            }
            prev=p;
        }
    }
    static void build(MG2::SceneData& scene){
        scene.resize(Total);
        for(int i=Globe;i<Total;i++)scene[i].push_back(body(rings[i-Globe],rings[i-Globe+1]));
        auto& tree=scene[Parasol];
        auto& grass=scene[Meadow];
        tree.resize(5);grass.resize(3);
        for(int i=0;i<5;i++)tree[i].color={float(i+1),0,0,1};
        for(int i=0;i<3;i++)grass[i].color={float(i?i==1?Bud:Bud+1:Blade),0,0,1};
        auto& trunk=tree[0];auto& vein=tree[3];auto& seed=tree[4];
        for(int k=0;k<7;k++){
            float a=k*tau/7;
            V last=polar(a,1.38f)+V{0,-.4f,0};
            for(int i=0;i<=15;i++){
                float t=i/15.f;
                V p=polar(a+t*3.6f,.24f+.34f*std::exp(-t*10)+.16f*std::sin(7*t))+V{.4f*t,.31f+5.1f*t,0};
                tube(trunk,last,p,.17f-.10f*t,.16f-.104f*t);
                if(i)tube(vein,last+polar(a+t*3.6f-.24f,.17f-.10f*t),p+polar(a+t*3.6f,.16f-.10f*t),.022f,.017f,4);
                last=p;
            }
        }
        for(int k=0;k<21;k++){
            float a=2.39996f*k,t=k/20.f;
            V p={.19f,2.28f+2.94f*t,0},elbow=p+polar(a,.88f)+up*.85f;
            V crown=p+polar(a,2.47f-1.9f*t*t)+up*(1.43f+.34f*std::sin(7*a));
            tube(trunk,p,elbow,.15f,.104f);tube(trunk,elbow,crown,.104f,.052f);
            for(int l=-3;l<=3;l++){
                float len=(1.3f+.68f*rnd(k*523+l+7))*(1.13f-.44f*t);
                leaf(tree[1+int((l+k+3)%4==0)],vein,crown,a+l*.59f,len,.26f*len,
                    .3f+t*.72f+.14f*std::cos(l*3.f),.32f+.33f*std::abs(l));
            }
            V tip=crown-up*(.35f+1.65f*rnd(340+k));
            tube(vein,crown,tip,.012f,.009f,4);
            tube(seed,tip,tip-up*.18f,.01f,.095f);tube(seed,tip-up*.18f,tip-up*.38f,.095f,.003f);
        }
        for(int i=0;i<63;i++){
            V root=polar(rnd(i+21)*tau,.67f*std::sqrt(rnd(i+145)));
            float a=rnd(670+i)*tau,h=.12f+rnd(i+444)*.39f,w=.009f+.022f*rnd(i+3);
            V side=polar(a+pi*.5f,w);
            for(int j=0;j<=3;j++){
                float t=j/3.f;
                V p=root+polar(a,h*.55f*t*t)+up*(h*t);
                V n=(up*.48f-polar(a,1)).unit();
                auto& m=grass[0];
                auto k=vertex(m,p-side*(1.01f-t),n);
                vertex(m,p+side*(1.01f-t),n);
                if(j)quad(m,k-2,k-1,k+1,k);
                if(j==3&&i%6==0)tube(grass[1+i%5%2],p,p+up*.056f,.015f,.004f,4);
            }
        }
    }
};
}
