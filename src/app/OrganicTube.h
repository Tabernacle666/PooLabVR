#pragma once
#include "Core.h"
namespace OASIS {
inline XMFLOAT3 OrganicCenter(double z){
    return {float(1.42*(2.35*sin(.112*z)+.78*sin(.32*z)+.24*cos(.66*z))),
            float(1.42*(1.65*cos(.105*z+.4)+.82*sin(.30*z)+.17*sin(.64*z))),float(z)};
}
inline XMFLOAT3 OrganicDerivative(double z){
    return {float(1.42*(2.35*.112*cos(.112*z)+.78*.32*cos(.32*z)-.24*.66*sin(.66*z))),
            float(1.42*(-1.65*.105*sin(.105*z+.4)+.82*.30*cos(.30*z)+.17*.64*cos(.64*z))),1.f};
}
inline XMFLOAT3 OrganicCross(XMFLOAT3 a,XMFLOAT3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline XMMATRIX OrganicBasis(double z){
    const auto f=Unit(Sub(OrganicCenter(z),OrganicCenter(z-3.)));
    const auto r=Unit(OrganicCross({0,1,0},f)),u=OrganicCross(f,r);
    return XMMATRIX(r.x,r.y,r.z,0,u.x,u.y,u.z,0,f.x,f.y,f.z,0,0,0,0,1);
}
inline XMMATRIX OrganicPortalTransform(XMFLOAT3 p,float yaw=0.f){
    const auto c=OrganicCenter(0.);
    return XMMatrixTranslation(-p.x,-p.y,-p.z)*XMMatrixRotationY(-yaw)*OrganicBasis(0.)*XMMatrixTranslation(c.x,c.y,c.z);
}
inline bool OrganicCrossed(XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 center,float yaw=0.f){
    const auto inverse=XMMatrixRotationY(-yaw);
    a=TransformDirection(Sub(a,center),inverse);b=TransformDirection(Sub(b,center),inverse);
    if(!(a.z>0.f&&b.z<=0.f))return false;
    const float t=-a.z/(b.z-a.z);
    const float x=a.x+(b.x-a.x)*t,y=a.y+(b.y-a.y)*t;
    return x*x+y*y<=2.25f;
}
}
