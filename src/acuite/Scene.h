#pragma once
#include "Study.h"
#include "../app/BotanicalVariation.h"
namespace Relief {
struct V {
    float x,y,z;
    V operator+(V a)const{return {x+a.x,y+a.y,z+a.z};}
    V operator-(V a)const{return {x-a.x,y-a.y,z-a.z};}
    V operator*(float k)const{return {x*k,y*k,z*k};}
};
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V unit(V v){return v*(1.f/std::sqrt(dot(v,v)));}
struct Vertex {V p,c;float flex;};
inline float halfWidth(const Trial& t,const Vertex& v){
    float a=float(t.angle()*pi/180);
    float z=t.distance()+v.p.z*cosf(a)-v.p.y*sinf(a);
    return atan2f(fabsf(v.p.x)+v.flex*.16f*1.43f,z-v.flex*.05f*1.43f);
}
inline V paint(unsigned rgb){
    auto channel=[](unsigned b){
        float x=float(b&255u)/255;
        return roundf(255*x*(x*(.305306011f*x+.682171111f)+.012522878f))/255;
    };
    return {channel(rgb>>16),channel(rgb>>8),channel(rgb)};
}
struct Scene {
    std::vector<Vertex> mesh;
    size_t topVertices{},groundVertices{},treeCount{};
    void face(V a,V b,V c,V albedo,float bend=0){
        V n=unit(cross(b-a,c-a));if(n.y<0)n=n*(-1);
        float sun=std::max(0.f,dot(n,unit({-.65f,.7f,-.38f})));
        V col=albedo*(.38f+.74f*sun);
        mesh.push_back({a,col,0});mesh.push_back({b,col,0});mesh.push_back({c,col,bend});
    }
    explicit Scene(const Grid& g,const Trial& t){
        namespace flora=OASIS::BotanicalVariation;
        auto ground=[&](float x,float z){return V{x,sample(g,5+x/step,5-z/step),z};};
        // Same palette and linear conversion as earth_soil.hlsli.
        constexpr unsigned palette[]={
#define BIOME(id,rgb,bed) rgb,
#include "../core/EarthBiomes.inc"
#undef BIOME
        };
        const V pigment=paint(t.material()==0?palette[15]:t.material()==1?palette[9]:0x8B6E50u);
        struct Tree { V root;float h,crown,trunk,phase;bool young; };
        std::vector<Tree> trees;
        const unsigned seed=unsigned(t.patch+1);
        std::mt19937 rng(seed);
        auto rand=[&](){return float(rng()>>8)/16777216.f;};
        // ForestPopulation.cpp MED candidate law, foliage only. Use an identical
        // moderate-density stand for both probes of each matched pair.
        constexpr int cell=10;
        float ox=0,oz=0;
        if(t.cover()){
            // Map the six local study lanes to a common median habitat.
            float error=1;
            for(int i=-int(half);i<=int(half);i+=cell)for(int j=-int(half);j<=int(half);j+=cell){
                float d=std::abs(flora::ForestDensity(float(i),float(j))-.5f);
                if(d<error){error=d;ox=float(i);oz=float(j);}
            }
            rng.seed(unsigned(t.track()+1));
            constexpr int columns=int(width)/cell;
            std::array<std::vector<size_t>,columns*columns> stand;
            for(int j=-int(half);j<int(half);j+=cell)for(int i=-int(half);i<int(half);i+=cell){
                for(int slot=0;slot<10;++slot){
                    float x=i+cell*rand(),z=j+cell*rand();
                    float d=flora::ForestDensity(ox+x,oz+z),grove=flora::Field(ox+x,oz+z,37,0x47524f56u);
                    bool young=slot>=2;
                    float chance=young?std::clamp(d*(.5f+.5f*d)*(.65f+.7f*grove),0.f,1.f):std::min(1.f,1.12f*d);
                    if(rand()>=chance)continue;
                    float growth=flora::Plant(rand(),.35f,4.f);
                    // Broadleaf height, crown and trunk forms from OrganicForest.cpp.
                    V shape=young?V{.24f,.27f,.065f}:growth<.80f?V{.78f,.78f,.31f}:
                             growth<1.25f?V{1.65f,1.65f,.73f}:V{2.65f,2.50f,1.20f};
                    float s=std::lerp(.85f,1.15f,rand());
                    float phase=float(2*pi)*rand();
                    // ForestPages.h competition, ordered by row, column, ordinal.
                    int col=(i+int(half))/cell,row=(j+int(half))/cell;
                    bool free=true;
                    for(int a=std::max(0,row-1);a<=row;++a)
                        for(int b=std::max(0,col-1);b<=std::min(columns-1,col+1);++b)
                            for(auto k:stand[a*columns+b]){
                                auto& other=trees[k];
                                float gap=young&&other.young?.48f:young||other.young?.85f:2.2f;
                                float dx=x-other.root.x,dz=z-other.root.z;
                                if(dx*dx+dz*dz<gap*gap)free=false;
                            }
                    if(!free)continue;
                    stand[row*columns+col].push_back(trees.size());
                    trees.push_back({ground(x,z),10.7f*shape.x*s,3.45f*shape.y*s,.46f*shape.z*s,phase,young});
                }
            }
        }
        treeCount=trees.size();
        // One-metre samples subdivide the same two triangles, without adding relief.
        const int n=int(width)+1;
        std::vector<float> shade(n*n,1.f);
        for(auto& tr:trees){
            float cx=tr.root.x+half+tr.h*.65f/.7f,cz=half-tr.root.z-tr.h*.38f/.7f;
            float r=tr.crown;
            for(int y=std::max(0,int(cz-r));y<n&&y<=cz+r;++y)
                for(int x=std::max(0,int(cx-r));x<n&&x<=cx+r;++x){
                    float u=(x-cx)/r,v=(y-cz)/r;
                    shade[y*n+x]*=1-.66f*std::max(0.f,1-u*u-v*v);
                }
        }
        constexpr float focal=982.481f; // previous headset observation, pixels
        int cells=t.cover()?int(std::ceil(width*focal/t.distance())):0;
        mesh.reserve(size_t(n)*n*6+trees.size()*120+size_t(cells)*cells*3);
        for(int y=0;y<n-1;++y)for(int x=0;x<n-1;++x){
            float u=x-half,v=half-y;
            V a=ground(u,v),b=ground(u+1,v),c=ground(u,v-1),e=ground(u+1,v-1);
            float grain=.7f*flora::Field(u,v,1/.028f,seed)+.3f*flora::Field(u,v,1/.17f,seed);
            V base=pigment*std::lerp(.81f,1.19f,grain);
            float light=shade[y*n+x];
            face(a,b,c,base*light);face(c,b,e,base*light);
        }
        topVertices=groundVertices=mesh.size();
        // Far grass: aggregate the five blades of neighbouring tufts at their
        // projected footprint. Same middle-height envelope as the calibration.
        if(t.cover()){
            float pitch=width/cells;
            for(int y=0;y<cells;++y)for(int x=0;x<cells;++x){
                float u=(x+rand())*pitch-half,v=half-(y+rand())*pitch;
                V p=ground(u,v);
                float h=(.24f+.07f*sinf(u*1.5f+v)+.065f*cosf(v*2.3f-u))*(.55f+.9f*rand());
                V edge{pitch*.5f,0,0};
                float tint=rand();
                float light=shade[std::clamp(int(half-v),0,n-1)*n+std::clamp(int(u+half),0,n-1)];
                face(p-edge,p+edge,p+V{0,h,0},V{.154f+.18f*tint,.258f+.132f*tint,.062f+.05f*tint}*light,h);
            }
        }
        // Distant broadleaf crowns, opaque lobes, no conifer meshes.
        for(auto [p,h,r,b,phase,young]:trees){
            // Give the crown a nonuniform edge. Keep foliage and wood identical in A/B.
            auto ring=[&](int i,float height,float radius){
                float a=phase+float(i*pi/4);
                return p+V{radius*cosf(a),height,radius*sinf(a)};
            };
            for(int i=0;i<8;++i){
                V bark{.245f,.12f,.054f};
                face(ring(i,0,b),ring(i+1,0,b),p+V{0,h,0},bark);
                V leaf=paint(palette[4])*(.7f+.6f*rand());
                auto crown=[&](int k,bool high){
                    float wave=sinf(phase+float(k*3*pi/4));
                    float radius=r*(.85f+.15f*wave);
                    return ring(k,(high?.84f:.59f)*h+.04f*h*wave,high?.8f*radius:radius);
                };
                auto l=crown(i,false),q=crown(i+1,false);
                auto u=crown(i,true),w=crown(i+1,true);
                face(p+V{0,.35f*h,0},l,q,leaf);
                face(l,q,u,leaf);face(q,w,u,leaf);
                face(u,w,p+V{0,h,0},leaf);
            }
        }
    }
};
}
