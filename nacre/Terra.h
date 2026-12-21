#pragma once
#include "../core/WorldCoordinates.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace OASIS::Nacre {
// Double precision on the sphere. Six gnomonic charts share one sparse
// millimetre atlas. Storage coordinates never depend on the current camera.
struct Terra {
    using D=WorldPoint;
    static constexpr double R=1024.,stride=3072.;
    static constexpr D pole[6]={{0,1,0},{0,-1,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}};
    static constexpr D right[6]={{1,0,0},{1,0,0},{0,-1,0},{0,1,0},{1,0,0},{1,0,0}};
    static constexpr D back[6]={{0,0,1},{0,0,-1},{0,0,1},{0,0,1},{0,-1,0},{0,1,0}};
    static double dot(D a,D b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static D cross(D a,D b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
    static D unit(D a){return a*(1./std::sqrt(dot(a,a)));}
    struct UV{double x,z;};
    static int face(double x){return std::clamp(int(std::round(x/stride)),0,5);}
    static D sphere(int f,double u,double v){return unit(pole[f]*R+right[f]*u+back[f]*v);}
    static UV address(D n){
        int f=0;
        for(int i=1;i<6;i++)if(dot(n,pole[i])>dot(n,pole[f]))f=i;
        double d=R/dot(n,pole[f]);
        return {f*stride+d*dot(n,right[f]),d*dot(n,back[f])};
    }
    static UV fold(double x,double z){
        int f=face(x);double u=x-stride*f;
        if(std::max(std::abs(u),std::abs(z))<R)return {x,z};
        return address(sphere(f,u,z));
    }
    // Same smooth relief field as terrain.glsl, including the caldera at launch.
    static double height(D n){
        D p=n*R;
        double a=std::sin(.009*p.x+.008*p.y-8.192)*std::cos(.012*p.z-.006*(p.y-R));
        double b=std::sin(.019*p.z+.004*p.x)*std::cos(.017*p.x-.01*(p.y-R));
        double c=std::sin(.073*p.x+.019*p.z)*std::sin(.047*p.z+.026*p.y);
        double r=Distance2(p-D{0,R,0});
        double d=Distance2(p-D{5,R,-24});
        double home=std::clamp(1.-r/8100.,0.,1.);
        home=home*home*(3.-2.*home);
        double continent=13*a+6*b+1.4*c+27*std::pow(std::max(0.,a+b*.42),3)-1;
        return (1.-home)*continent+home*(1.17+.34*c+1.6*b*b-3.4*std::exp(-d/222.));
    }
    int f;
    D up,east,south;
    double u,v,xx,xz,zx,zz;
    Terra(double x,double z):f(face(x)),u(x-stride*f),v(z){
        up=sphere(f,u,v);
        south=unit(cross(right[f],up));east=cross(up,south);
        auto grad=[&](D axis,double q,D dir){
            return (dot(axis,dir)-q/R*dot(pole[f],dir))/dot(pole[f],up);
        };
        xx=grad(right[f],u,east);xz=grad(right[f],u,south);
        zx=grad(back[f],v,east);zz=grad(back[f],v,south);
    }
    D point(double x,double z) const{return unit(up*R+east*x+south*z);}
    UV offset(double x,double z) const{
        double w=1.+(x*dot(pole[f],east)+z*dot(pole[f],south))/(R*dot(up,pole[f]));
        return {f*stride+u+(xx*x+xz*z)/w,v+(zx*x+zz*z)/w};
    }
    // Parallel transport keeps steering and the view continuous across chart edges.
    void move(double& x,double& z,double& yaw,double dx,double dz) const {
        D n=point(dx,dz),forward=east*std::sin(yaw)-south*std::cos(yaw);
        auto uv=address(n);
        Terra next(uv.x,uv.z);
        D carried=forward-(up+n)*(dot(n,forward)/(1.+dot(up,n)));
        yaw=std::atan2(dot(carried,next.east),-dot(carried,next.south));
        x=uv.x;z=uv.z;
    }
};
}
