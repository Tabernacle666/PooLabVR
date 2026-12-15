#pragma once
#include "PaperSurface.h"
#include <limits>

namespace OASIS::Paper {
struct Stock {
    float grammage=.085f; // kg/m²
    float caliper=.019f/171.f,flexibility=1.f,tearWork=.0035f,roughness=.87f;
    float normalDrag=1.17f,edgeDrag=.065f;
    float airDensity=1.225f;
};
struct Metrics {
    Point centre{},minimum{},maximum{};
    float area{},mass{},ix{},iy{},iz{};
};
inline Metrics Measure(const Surface& surface,Stock stock={}){
    Metrics m{};
    const float inf=std::numeric_limits<float>::infinity();
    m.minimum={inf,inf};m.maximum={-inf,-inf};
    for(const auto& t:surface){
        const float a=Area(t);m.area+=a;
        m.centre=m.centre+(t[0]+t[1]+t[2])*(a/3.f);
        for(auto p:t){
            m.minimum.x=std::min(m.minimum.x,p.x);m.minimum.y=std::min(m.minimum.y,p.y);
            m.maximum.x=std::max(m.maximum.x,p.x);m.maximum.y=std::max(m.maximum.y,p.y);
        }
    }
    if(m.area<=0)return {};
    m.centre=m.centre*(1.f/m.area);
    m.mass=m.area*stock.grammage;
    // Exact second moments of each triangle about the centre of mass.
    // Integrate barycentric quadratics: E[lambda_i²]=1/6, E[lambda_i lambda_j]=1/12.
    for(auto t:surface){
        const float a=Area(t);
        for(auto& p:t)p=p-m.centre;
        const auto moment=[&](bool y){
            const float u=y?t[0].y:t[0].x,v=y?t[1].y:t[1].x,w=y?t[2].y:t[2].x;
            return a*(u*u+v*v+w*w+u*v+u*w+v*w)/6.f;
        };
        m.ix+=stock.grammage*moment(true);
        m.iy+=stock.grammage*moment(false);
    }
    m.iz=m.ix+m.iy;
    return m;
}
// Analytic integration of dv/dt=-k*v*|v|. It remains dissipative at any dt.
inline float DragSpeed(float speed,float coefficient,float dt){
    return speed/(1.f+std::max(0.f,dt)*std::max(0.f,coefficient)*std::abs(speed));
}
inline float DragCoefficient(float area,float mass,float cd,Stock stock={}){
    return mass>0.f?.5f*stock.airDensity*area*cd/mass:0.f;
}
}
