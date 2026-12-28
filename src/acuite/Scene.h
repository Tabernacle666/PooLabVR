#pragma once
#include "Study.h"
namespace Relief {
struct V {
    float x,y,z;
    V operator+(V a)const{return {x+a.x,y+a.y,z+a.z};}
    V operator-(V a)const{return {x-a.x,y-a.y,z-a.z};}
    V operator*(float k)const{return {x*k,y*k,z*k};}
};
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V unit(V v){float l=sqrtf(dot(v,v));return l>0?v*(1/l):V{0,1,0};}
struct Vertex {V p,c;float flex;};
// Bound projected half-width, including shader wind, so two panels never
// overlap from the centred seat. Each local frame faces the same observer.
inline float halfWidth(const Trial& t,const Vertex& v){
    float a=float(t.angle()*pi/180);
    float z=t.distance()+v.p.z*cosf(a)-v.p.y*sinf(a);
    return atan2f(fabsf(v.p.x)+v.flex*.16f*1.43f,z-v.flex*.05f*1.43f);
}
struct Scene {
    std::vector<Vertex> mesh;
    size_t topVertices{},groundVertices{};
    void face(V a,V b,V c,V albedo,float bend=0){
        V n=unit(cross(b-a,c-a));if(n.y<0)n=n*(-1);
        float sun=std::max(0.f,dot(n,unit({-.65f,.7f,-.38f})));
        V col=albedo*(.38f+.74f*sun);
        mesh.push_back({a,col,0});mesh.push_back({b,col,0});mesh.push_back({c,col,bend});
    }
    explicit Scene(const Grid& g,const Trial& t,float base){
        // All spatial samples, plant sizes and wind phases are paired. Only
        // the roots' support height changes between the two presentations.
        std::mt19937 rng(unsigned(t.patch+1));
        auto rand=[&]{return float(rng()>>8)/16777216.f;};
        auto ground=[&](float x,float y){return V{x-5,sample(g,x,y),5-y};};
        const bool woods=t.cover()==2;
        std::vector<V> trees;
        if(woods)for(int j=0;j<4;++j)for(int i=0;i<4;++i){
            float x=2.5f*(i+.12f+.76f*rand()),y=2.5f*(j+.12f+.76f*rand());
            if(y>6&&x>2&&x<8)continue;
            trees.push_back(ground(x,y));
        }
        auto shade=[&](V p){
            float f=1;
            for(auto r:trees){
                float x=p.x-r.x,z=p.z-r.z;
                f=std::min(f,1-.66f*expf(-.63f*((x-1)*(x-1)+(z-.45f)*(z-.45f))));
            }
            return f;
        };
        // Subdivide the actual two measured triangles only for lighting and
        // soft tree shadows. Preserve the NE/SW diagonal chosen in sample().
        int subdiv=woods?4:1;
        for(int j=0;j<10*subdiv;++j)for(int i=0;i<10*subdiv;++i){
            float d=1.f/subdiv,x=i*d,y=j*d;
            V a=ground(x,y),b=ground(x+d,y),c=ground(x,y+d),e=ground(x+d,y+d);
            V color=t.cover()?V{.29f,.287f,.118f}:V{.47f,.30f,.161f};
            color=color*shade((a+e)*.5f);
            face(a,b,c,color);face(c,b,e,color);
        }

        topVertices=mesh.size();
        for(int edge=0;edge<4;++edge)for(int x=0;x<10;++x){
            auto border=[&](int i){return edge<2?ground(float(i),float(10*edge)):ground(float(10*(edge-2)),float(i));};
            V a=border(x),b=border(x+1),c={a.x,base,a.z},d={b.x,base,b.z};
            face(a,b,c,{.25f,.125f,.07f});face(b,c,d,{.25f,.125f,.07f});
        }
        groundVertices=mesh.size();
        if(!t.cover())return;
        // Irregular tufts with a continuous height envelope, no cell boundaries.
        for(int i=0;i<10*10*32;++i){
            float x=rand()*10,y=rand()*10;
            float h=(.24f+.07f*sinf(x*1.5f+y)+.065f*cosf(y*2.3f-x))*(.55f+.9f*rand());
            float tint=rand(),light=shade(ground(x,y));
            V color=V{.154f+.18f*tint,.258f+.132f*tint,.062f+.05f*tint}*light;
            for(int j=0;j<5;++j){
                float a=rand()*float(2*pi);
                V p=ground(std::clamp(x+.12f*(rand()-.5f),0.f,10.f),std::clamp(y+.12f*(rand()-.5f),0.f,10.f));
                V w=V{cosf(a),0,sinf(a)}*.023f;
                float l=h*(.45f+.85f*rand());
                V top=p+V{-sinf(a)*.44f*l,l,cosf(a)*.44f*l};
                face(p-w,p+w,top,color*(.8f+.4f*rand()),l);
            }
        }
        for(auto root:trees){
            float height=2.9f+2.4f*rand(),a0=rand()*6.28f;
            for(int tier=0;tier<=6;++tier){
                float y=tier?height*(.15f+.11f*(tier-1)):-.12f;
                float r=tier?height*(.24f-tier*.027f):.115f;
                V tip=root+V{0,tier?std::min(height,y+.34f*height):height*.91f,0};
                auto ring=[&](int i){
                    float a=a0+float(pi)*i/8;
                    float radius=r*(tier&&i%2?.62f:1.f);
                    return root+V{radius*cosf(a),y+((tier&&i%2)?.12f:0.f),radius*sinf(a)};
                };
                for(int i=0;i<16;++i){
                    V c=tier?V{.039f+.009f*tier,.109f+.018f*tier,.073f+.011f*tier}:V{.245f,.12f,.054f};
                    face(ring(i),ring(i+1),tip,c*(.83f+.25f*rand()));
                }
                a0+=.37f;
            }
        }
    }
};
}
