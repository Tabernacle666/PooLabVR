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
struct Tree {V root;float scale,phase;unsigned model;};
inline float crownWidth(const Trial& t,const Tree& tree,float radius,float height){
    float a=float(t.angle()*pi/180),r=radius*tree.scale;
    float depth=t.distance()+(tree.root.z-r)*cosf(a)-(tree.root.y+height*tree.scale)*sinf(a);
    return atan2f(fabsf(tree.root.x)+r,depth);
}
struct Scene {
    std::vector<Tree> trees;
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

            constexpr int columns=int(width)/cell;
            std::array<std::vector<size_t>,columns*columns> stand;
            auto address=[](int x,int z,uint32_t salt){
                uint32_t n=uint32_t(x)*0x9e3779b9u^uint32_t(z)*0x85ebca6bu^salt;
                n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
                return n;
            };
            for(int j=-int(half);j<int(half);j+=cell)for(int i=-int(half);i<int(half);i+=cell){
                for(int slot=0;slot<10;++slot){
                    int u=i/cell,v=j/cell;
                    const unsigned id=address(u,v,0x54524545u^(slot+1u)*0x9e3779b9u);
                    unsigned salt=0x504c414eu^(slot+1u)*0x85ebca6bu;
                    auto coord=[&](unsigned axis){return float((double(address(u,v,salt^axis)&0xffffffu)+.5)/16777216.);};
                    float x=i+cell*coord(0x11u),z=j+cell*coord(0x22u);
                    float d=flora::ForestDensity(ox+x,oz+z),grove=flora::Field(ox+x,oz+z,37,0x47524f56u);
                    bool young=slot>=2;
                    float chance=young?std::clamp(d*(.5f+.5f*d)*(.65f+.7f*grove),0.f,1.f):std::min(1.f,1.12f*d);
                    if(flora::Random(id^0x44454e53u)>=chance)continue;
                    float growth=flora::Plant(flora::Random(id^0x414745u),.35f,4.f);
                    unsigned model=young?2u:growth<.80f?0u:growth<1.25f?1u:3u;
                    float s=std::lerp(.85f,1.15f,flora::Random(id^0x53495a45u));
                    float phase=float(2*pi)*flora::Random(id^0x816u);
                    // ForestPages.h competition, ordered by row, column, ordinal.
                    int col=(i+int(half))/cell,row=(j+int(half))/cell;
                    bool free=true;
                    for(int a=std::max(0,row-1);a<=row;++a)
                        for(int b=std::max(0,col-1);b<=std::min(columns-1,col+1);++b)
                            for(auto k:stand[a*columns+b]){
                                auto& other=trees[k];
                                float gap=young&&(other.model==2u)?.48f:young||(other.model==2u)?.85f:2.2f;
                                float dx=x-other.root.x,dz=z-other.root.z;
                                if(dx*dx+dz*dz<gap*gap)free=false;
                            }
                    if(!free)continue;
                    stand[row*columns+col].push_back(trees.size());
                    trees.push_back({ground(x,z),s,phase,model});
                }
            }
        }
        treeCount=trees.size();
        // One-metre samples subdivide the same two triangles, without adding relief.
        const int n=int(width)+1;

        constexpr float focal=982.481f; // previous headset observation, pixels
        int cells=t.cover()?int(std::ceil(width*focal/t.distance())):0;
        mesh.reserve(size_t(n)*n*6+size_t(cells)*cells*3);
        for(int y=0;y<n-1;++y)for(int x=0;x<n-1;++x){
            float u=x-half,v=half-y;
            V a=ground(u,v),b=ground(u+1,v),c=ground(u,v-1),e=ground(u+1,v-1);
            float grain=.7f*flora::Field(u,v,1/.028f,seed)+.3f*flora::Field(u,v,1/.17f,seed);
            V base=pigment*std::lerp(.81f,1.19f,grain);

            face(a,b,c,base);face(c,b,e,base);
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

                face(p-edge,p+edge,p+V{0,h,0},V{.154f+.18f*tint,.258f+.132f*tint,.062f+.05f*tint},h);
            }
        }
    }
};
}
