#pragma once
#include "../maree/Museum.h"

namespace OASIS::Raster {
using namespace Maree;
struct Sculpture {
    struct Point {V p,n,color;float role;};
    static_assert(sizeof(Point)==40);
    struct Range {uint32_t first{},count{};};
    std::vector<Point> mesh;
    Range sky,objects[exhibits],halo,reticle,spark,queen;
    static constexpr V ivory{.94f,.77f,.57f}, gold{1,.54f,.105f}, aqua{.04f,.85f,.83f}, ink{.006f,.012f,.027f};
    uint32_t size()const{return uint32_t(mesh.size());}
    void tri(V a,V b,V c,V color,float role=1){
        auto n=cross(b-a,c-a).unit();
        for(auto p:{a,b,c})mesh.push_back({p,n,color,role});
    }
    void quad(V a,V b,V c,V d,V color,float role=1){tri(a,b,c,color,role);tri(a,c,d,color,role);}
    template<class F> void patch(int m,int n,F surface,V color){
        for(int i=0;i<m;i++)for(int j=0;j<n;j++){
            auto at=[&](int a,int b){return surface(float(a)/m,float(b)/n);};
            quad(at(i,j),at(i+1,j),at(i+1,j+1),at(i,j+1),color);
        }
    }
    void vessel(){
        // Twelve bands, 24 sectors, plus a curved 12 x 8 handle. 768 triangles.
        float profile[][2]={{.015f,-.48f},{.68f,-.48f},{.81f,-.434f},{.82f,-.413f},
            {.31f,-.42f},{.32f,-.36f},{.4f,-.32f},{.535f,.27f},{.544f,.34f},
            {.542f,.367f},{.485f,.367f},{.48f,.29f},{.002f,.29f}};
        for(int i=0;i<12;++i)patch(24,1,[&](float a,float b){
            auto p=profile[i+int(b)];
            return polar(tau*a,p[0])+up*p[1];
        },i==11?V{.055f,.014f,.007f}:i==2||i==5||i==8||i==9?gold:ivory);
        patch(12,8,[](float t,float s){
            float a=pi*(t-.5f),r=.24f+.048f*std::cos(tau*s);
            return V{.435f+r*std::cos(a)+.095f*t,.026f+r*std::sin(a),.048f*std::sin(tau*s)};
        },gold);
    }
    void butterfly(){
        for(float sign:{-1.f,1.f})for(int j=0;j<2;j++){
            V center{.31f*sign,j?-.17f:.2f,.08f};
            for(int k=0;k<12;k++){
                auto tip=[&](int i){
                    float t=tau*i/12;
                    return center+V{std::cos(t)*(j?.25f:.32f)*sign,std::sin(t)*(j?.21f:.29f)+std::cos(t)*.13f,-.08f};
                };
                tri(center,tip(k),tip(k+1),k%3?j?gold:V{.2f,.9f,.95f}:V{.43f,.12f,.67f});
            }
        }
    }
    void jelly(){
        patch(32,8,[](float a,float b){
            float t=b*1.73f;
            return polar(tau*a,.51f*std::sin(t))+up*(.43f*std::cos(t)+.03f*std::sin(tau*a*8)*b);
        },aqua);
        for(int i=0;i<10;i++)patch(1,13,[&](float a,float t){
            float angle=i*tau/10;
            return polar(angle,.32f+.065f*std::sin(10*t+angle))+
                V{(a-.5f)*.042f*(1-t*.8f),-.04f-t*(.7f+.24f*std::cos(angle)),0};
        },i%2?V{1,.13f,.66f}:ivory);
    }
    void organ(){
        for(int j=-2;j<=2;j++){
            float h=1.1f-.215f*std::abs(j);
            for(int i=0;i<4;i++)patch(12,1,[&](float a,float b){
                float y[]={-.6f,-.49f,h-.8f,h-.74f,h-.6f};
                return polar(tau*a,i==3?.092f:.081f)+V{.195f*j,y[i+int(b)],0};
            },i==1?V{.99f,.37f,.072f}:i==2?ink:gold);
        }
    }
    void build(){
        tri({-1,-1,0},{3,-1,0},{-1,3,0},ink,0);
        sky={0,3};
        for(int room=0;room<exhibits;room++){
            auto start=size();
            switch(room){
                case 0:vessel();break;
                case 1:butterfly();break;
                case 2:jelly();break;
                case 3:organ();break;
                case 5:
                    for(int i=-24;i<24;i++){
                        float l=i/24.f,r=(i+1)/24.f;
                        quad({l,-1,0},{r,-1,0},{r,1,0},{l,1,0},gold,9);
                    }
                    break;
                case 6:quad({-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0},gold,10);break;
                case 7:
                    for(float side:{-1.f,1.f})
                        quad({side*2.1f,-6,-3},{side*7,-6,-3},{side*7,6,-3},{side*2.1f,6,-3},gold,11);
                    break;
                case 8:quad({-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0},gold,12);break;
                case 9:quad({-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0},gold,13);break;
                case 4:quad({-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0},gold,5);break;
            }
            objects[room]={start,size()-start};
        }
        auto base=size();
        for(int i=-1;i<=1;i++){
            patch(22,12,[&](float u,float v){
                float a=tau*u,b=pi*v,r=i==0?.116f:i<0?.187f:.151f;
                return V{std::sin(b)*std::cos(a)*r*(i<0?1.37f:1.f)+.313f*i,
                         std::sin(a)*std::sin(b)*r,std::cos(b)*r};
            },i==0?gold:V{.32f,.033f,.009f});
        }
        auto wire=[&](V a,V b,float w){
            V d=cross(b-a,V{0,0,1}).unit()*w;
            quad(a-d,a+d,b+d,b-d,gold,14);
        };
        for(float side:{-1.f,1.f}){
            for(int i=-1;i<=1;i++){
                V joint{.25f*i,side*.27f,.02f};
                wire({.07f*i,0,0},joint,.017f);
                wire(joint,{.36f*i-.09f,side*(.39f-.06f*std::abs(i)),.06f},.009f);
            }
            wire({.39f,.05f*side,0},{.59f,.14f*side,0},.009f);
            wire({.59f,.14f*side,0},{.64f,.26f*side,0},.006f);
        }
        for(unsigned i=base;i<size();i++)mesh[i].role=14;
        queen={base,size()-base};
        auto ring=[&](float role){
            auto start=size();
            for(int i=0;i<64;i++){
                auto at=[](int k,float r){return V{std::cos(k*tau/64)*r,std::sin(k*tau/64)*r,0};};
                quad(at(i,1),at(i+1,1),at(i+1,.955f),at(i,.955f),gold,role);
            }
            return Range{start,size()-start};
        };
        halo=ring(6);reticle=ring(7);
        spark={size(),6};
        quad({-1,0,0},{0,.4f,0},{1,0,0},{0,-.4f,0},gold,8);
    }
};
}
