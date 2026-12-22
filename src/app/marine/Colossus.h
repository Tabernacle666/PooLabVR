#pragma once
#include "Fauna.h"
namespace OASIS::Pelagic {
// Metres in the posed mesh. Keep the eye independent of body length.
inline constexpr double EyeRadius=.125, BodyScale=1.46;
inline constexpr double LidRadius=.137, FacingAngle=1.14;
inline V eyeCentre(double side){return V{side*.685,.138,.273}*BodyScale;}
inline V eyeAxis(double side){return norm(V{side*.92,.055,.43});}
inline constexpr V Den{1.4,5.4,-34.};
// The encounter stays on the nose side of the wreck. The squid advances
// into the beam only after the observer has left the aircraft.
inline V stalk(V observer,double time){
    const V home=Den+V{1.2*std::sin(.27*time),.74*std::cos(.36*time),.62*std::sin(.2*time)};
    V d=observer-home;
    double distance=d.Length();
    double approach=smooth((18.-distance)/10.)*std::max(0.,distance-2.22);
    V p=home+norm(d)*approach;
    p.z=std::min(p.z,-28.);
    p.y=std::clamp(p.y,3.7,10.);
    return p;
}
inline void colossus(Form& f){
    const int sack=f.joint({0,0,-.46},0,Action::Mantle);
    auto mantle=[&](double u,double a){
        double z=-.34-3.78*u;
        double r=.007+(.56+.32*std::sin(pi*u))*
            std::pow(std::max(0.,1.-u*u),.78)*(1.+.008*std::sin(43*a+4*u)+.006*std::cos(u*124+6*a));
        return V{r*std::cos(a),r*.93*std::sin(a)-.17*u*u,z};
    };
    auto body=[&](double u,V){return Blend{0,sack,smooth(u*3.)};};
    f.loft(M::MantleRed,334,318,mantle,body);
    for(double s:{-1.,1.}){
        // Muscular paired fins with a thin undulating margin.
        f.loft(M::Web,179,118,[&](double u,double a){
            double z=-1.78-2.43*u;
            double k=.0008+std::pow(std::max(0.,std::sin(pi*u)),.78);
            double t=.5+.5*std::cos(a);
            return V{s*(.016*(1.-u)+.1+.55*(1.-u)+k*(.28+.91*t)),
                     -.13*u+k*(.11*std::sin(8*u)*t+.098*std::sin(a)*(1.-.85*t)),z};
        },[&](double,V){return Blend{sack};});
    }
    f.loft(M::MantleRed,147,178,[](double u,double a){
        double r=.004+(.619+.062*std::cos(2*a))*std::pow(std::max(0.,std::sin(pi*u)),.43);
        r*=1.+.014*std::sin(76*u+3*a)+.005*std::sin(41*a+35*u);
        return V{r*std::cos(a),r*std::sin(a),-.78+1.47*u};
    },[](double,V){return Blend{};});
    // Funnel and paired beak inside the arm crown.
    f.rod(M::Web,{0,-.44,-.42},{0,-.63,.28},.167,.081,48);
    f.rim(M::Pad,{0,-.63,.28},X*.085,Y*.08,.016);
    f.pod(M::Lip,{0,-.63,.285},{.078,.078,.008});
    for(double s:{-1.,1.}){
        f.loft(M::Lip,64,58,[&](double u,double a){
            double t=1.-.995*u;
            return V{.142*t*std::cos(a),s*(.095*t+.061*t*t+.062*t*std::sin(a)),.525+.36*u};
        },[](double,V){return Blend{};});
        // Work in authoring units until the final bind-space conversion.
        const V pupil=eyeCentre(s)*(1./BodyScale);
        const double scale=1./BodyScale, globe=EyeRadius*scale;
        const int eyeJoint=f.joint(pupil,0,Action::Gaze,0,s);
        const auto axis=eyeAxis(s),across=norm(cross(Y,axis)),vertical=cross(axis,across);
        f.loft(M::MantleRed,112,130,[&](double u,double a){
            const double r=LidRadius*scale+.195*u+.011*std::sin(3*a+4*u)*u;
            const double flesh=-.006-.23*u*u+u*(.012*std::sin(18.*u+std::sin(3*a))+
                .005*std::cos(37.*u+2.*std::sin(5*a))+.003*std::sin(31*a+2*u));
            return pupil+ring(across,vertical,a)*r+axis*flesh;
        },[](double,V){return Blend{};});
        f.rim(M::Lip,pupil-axis*.006,across*(LidRadius*scale),vertical*(LidRadius*scale),.009*scale,{},96);
        f.pod(M::Glass,pupil,{globe,globe,globe},{eyeJoint},112);
        // A thin iris on the sphere. Reflections come from the torch BRDF.
        f.rim(M::WhaleIris,pupil+Z*(.097*scale),X*(.079*scale),Y*(.079*scale),.0027*scale,{eyeJoint},96);
        for(int i=0;i<97;i++){
            double a=i*tau/97.;
            double k=.59+.045*noise(i+13);
            V d=ring(X,Y,a);
            f.rod(i%4?M::WhaleIris:M::Glass,pupil+(Z*std::cos(k)+d*std::sin(k))*(.1253*scale),
                  pupil+(Z*std::cos(.693)+d*std::sin(.693))*(.1254*scale),.00085*scale,.0003*scale,7,false,{eyeJoint});
        }
    }
    // Eight thick arms and two much longer clubs. Hook shafts rotate in
    // individual sockets. Arm skin, cups and sockets inherit the same chain.
    for(int i=0;i<10;i++){
        const bool club=i>=8;
        const double phase=club?(i==8?.1:pi-.1):(i+.5)*tau/8.;
        const double length=club?5.8:2.51+.48*noise(i+91);
        auto path=[&](double u){
            double a=phase+.24*std::sin(5*u+phase)*u;
            double r=.32+(club?1.43:.86)*u+.34*std::sin(pi*u)+.17*std::sin(8*u+phase)*u;
            return ring(X,Y,a)*r+V{0,-.58*u*u,.34+length*(u-.123*std::pow(u,7.))};
        };
        auto radius=[&](double u){
            return club?.006+.092*std::pow(1.-u,.76)+.105*std::exp(-sq((u-.86)*11)):
                .006+.158*std::pow(1.-u,.83);
        };
        int end=0;
        for(int k=0;k<14;k++)end=f.joint(path(k/14.),end,Action::Club,k/13.,phase);
        auto skin=[&](double u,V){return between(end-13,end,u*14./13.);};
        f.sweep(M::MantleRed,184,44,path,radius,skin,.037);
        for(int k=0;k<34;k++){
            double u=club?.63+.326*k/34.:.09+.81*k/34.;
            V socket=path(u);
            V normal=norm(V{-socket.x,-socket.y,0});
            V tangent=norm(path(u+.001)-path(u-.001)),lateralAxis=norm(cross(normal,tangent));
            const double r=radius(u);
            V at=socket+(normal*.89+lateralAxis*((k%2?.42:-.42)))*r;
            const int link=skin(u,at).a;
            f.rim(M::Pad,at,tangent*(r*.219),lateralAxis*(r*.22),r*.064,{link},18);
            f.ell(M::Lip,at,tangent*(r*.195),lateralAxis*(r*.19),normal*.006,{link},14);
            if(k%3==0||club){
                int hook=f.joint(at,link,Action::Hook,phase+.8*k,i);
                // A curled ivory point on a fleshy articulated base.
                f.pod(M::Web,at,{.2*r,.2*r,.14*r},{link},14);
                f.sweep(M::Cartilage,19,10,[&](double t){
                    return at+Z*(r*.55*std::sin(t*2.21))+X*(r*.42*t*t)+Y*(r*.13*t);
                },[&](double t){return r*(.004+.13*sq(1.-t));},[&](double,V){return Blend{hook};});
            }
        }
    }
    for(auto& [_,surface]:f.surfaces)for(auto& v:surface.v)v.p=v.p*BodyScale;
    for(auto& j:f.skeleton)j.pivot=j.pivot*BodyScale;
}
}
