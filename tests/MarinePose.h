#pragma once
#include "../src/app/marine/Anatomy.h"
namespace OASIS::Pelagic::Reference {
// Scalar reference for Animation.cpp and DeformMain. In model coordinates
// (the two glTF handedness changes cancel), apply roll, pitch and yaw.
struct Basis {
    V x=X,y=Y,z=Z,offset{};
    V direction(V p)const{return x*p.x+y*p.y+z*p.z;}
    V point(V p)const{return direction(p)+offset;}
};
inline V rotate(V q,V angles){
    auto cs=[](double a,double& x,double& y){
        double old=x;x=x*std::cos(a)-y*std::sin(a);
        y=old*std::sin(a)+y*std::cos(a);
    };
    cs(angles.z,q.x,q.y);cs(angles.x,q.y,q.z);cs(angles.y,q.z,q.x);return q;
}
inline std::vector<Basis> pose(const Form& f,double seconds,V flow={}){
    std::vector<Basis> bindings(f.skeleton.size());
    for(size_t i=1;i<bindings.size();i++){
        auto& j=f.skeleton[i];auto angle=drive(j,seconds,1.,flow);
        auto& parent=bindings.at(j.parent);auto& b=bindings[i];
        b.x=parent.direction(rotate(X,angle));
        b.y=parent.direction(rotate(Y,angle));
        b.z=parent.direction(rotate(Z,angle));
        b.offset=parent.point(j.pivot)-b.direction(j.pivot);
    }
    return bindings;
}
inline void deform(Form& f,double seconds){
    auto bones=pose(f,seconds);
    for(auto& [material,surface]:f.surfaces)for(auto& v:surface.v){
        auto a=bones.at(v.w.a),b=bones.at(v.w.b);
        v.p=mix(a.point(v.p),b.point(v.p),v.w.t);
        v.n=norm(mix(a.direction(v.n),b.direction(v.n),v.w.t));
    }
}
}
