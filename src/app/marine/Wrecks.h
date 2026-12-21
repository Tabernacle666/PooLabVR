#pragma once
#include "Fauna.h"
namespace OASIS::Pelagic {
inline void trawler(Form& f){
    // Keel, damaged clinker strakes, ribs and deck beams follow one set of frames.
    auto hull=[](double t,double v,double side){
        double sheer=.42*std::pow(std::abs(2*t-1.),3.);
        double half=2.36*(.1+.9*std::pow(std::max(0.,std::sin(pi*t*.85)),.56));
        return V{side*half*(.13+.87*std::sin(v*1.61)),.07+v*(1.64+sheer),2.+t*11.7};
    };
    auto line=[&](V a,V b,double r,M m=M::Rust){f.rod(m,a,b,r,r,14,true);};
    line({0,-.08,2},{0,.08,13.9},.18,M::Teak);
    for(double s:{-1.,1.}){
        for(int i=0;i<24;i++){
            double u=i/23.;
            for(int k=0;k<8;k++)line(hull(u,k/8.,s),hull(u,(k+1)/8.,s),.059,M::Teak);
            if(i%2==0||i==23){
                auto p=hull(u,1,s);
                line(p,p+Y*.74,.025,M::Brass);
                if(i<22)line(p+Y*.74,hull((i+2)/23.,1,s)+Y*.74,.03,M::Brass);
            }
            if(s<0)line(hull(u,1,s),hull(u,1,-s),.079,M::Teak);
        }
        for(int j=0;j<11;j++)for(int i=0;i<23;i++){
            if(s<0&&sq((i-6)/4.)+sq((j-6)/4.)<1.+.22*noise(unsigned(j+31*i)))continue;
            double v=(j+.5)/11.;
            V a=hull(i/23.,v,s),b=hull((i+1)/23.,v,s);
            V dy=(hull((i+.5)/23.,v+.046,s)-hull((i+.5)/23.,v-.046,s))*.53;
            auto normal=norm(cross(dy,b-a))*s;
            f.plank(i%7==0?M::Rust:M::Teak,(a+b)*.5+normal*.062,normal*.026,dy,(b-a)*.51);
            if(i%2==0)f.pod(M::Brass,a+normal*.097,{.019,.019,.019},{},8);
        }
        for(int i=0;i<7;i++){
            V a{s*1.33,1.75,6.4+i*.66};
            line(a,a+Y*(1.75+(i%2)*.04),.051,M::Enamel);
            f.plank(M::Cobalt,a+Y*.34,X*.048,Y*.38,Z*.34);
            f.rim(M::Brass,a+X*(s*.055)+Y*.38,Y*.195,Z*.195,.031);
        }
        line({1.28*s,3.5,6},{1.33*s,3.48,10.8},.08);
        line({0,6.71,6.13},{s*2.07,1.9,9.65},.015,M::Steel);
        line({s*1.22,1.79,4.42},{s*.81,1.79,4.42},.29,M::Rust);
        for(int j=0;j<10;j++)f.rim(M::Brass,{s*(.83+.037*j),1.79,4.42},Y*.306,Z*.306,.022);
    }
    for(int i=0;i<14;i++)if(i!=4&&i!=5)
        f.plank(M::Teak,{(i-6.5)*.247,1.76,8.29},X*.12,Y*.034,Z*4.12);
    f.plank(M::Enamel,{0,3.52,8.35},X*1.48,Y*.064,Z*2.35);
    line({0,1.57,5.87},{0,6.71,6.13},.092,M::Teak);
    line({-1.5,5.7,6.08},{1.5,5.7,6.08},.047);
    line({0,6.71,6.13},{0,2.2,2.1},.022,M::Steel);
    V helm{.43,2.83,6.21};
    f.rim(M::Teak,helm,X*.34,Y*.34,.032);
    for(int i=0;i<8;i++)line(helm,helm+ring(X,Y,i*pi/4)*.44,.025,M::Brass);
    line(helm,helm+Z*.51,.087);
    for(int i=0;i<26;i++){
        double t=i*.039;
        V c{-.61+.15*std::sin(9*t),.071+.12*t,1.11+1.92*t};
        f.rim(M::Rust,c,(i%2?X:Y)*.05,Z*.084,.013,{},16);
    }
}
inline void aircraft(Form& f){
    // Twin radial, white naval paint over blue. Open centre fuselage and
    // missing starboard panels expose stringers, bulkheads and the wing spar.
    static constexpr Section frames[]={{2.5,.032,.035,1.15},{2.69,.66,.65,1.14},{3.18,.96,.89,1.16},
        {4.1,1.02,1.08,1.26},{5.98,1.07,1.15,1.33},{7.42,1.,1.,1.39},
        {9.1,.74,.74,1.54},{11.6,.412,.45,1.75},{13.5,.126,.164,1.91},{13.8,.018,.02,1.94}};
    auto hull=[&](double z,double a){
        V s=section(frames,z);return V{s.x*std::cos(a),s.z+s.y*std::sin(a),z};
    };
    auto line=[&](V a,V b,double r,M m){f.rod(m,a,b,r,r,12,true);};
    for(int i=0;i<23;i++){
        double z=2.6+i*.5;
        auto b=section(frames,z);
        f.rim(i>=4&&i<=9?M::Rust:M::Steel,{0,b.z,z},X*b.x,Y*b.y,.038,{},56);
        for(int j=0;j<32;j++){
            double a=j*tau/32;
            V p=hull(z,a),q=hull(z+.5,a),r=hull(z,a+tau/32),t=hull(z+.5,a+tau/32);
            if(i>=4&&i<=10)f.anchors.push_back({p,r,.042});
            if(j%4==0)line(p,q,.029,M::Steel);
            if(i>=4&&i<=9&&((j<17&&j>0)||j>23)&&noise(i*85+j)>.04)continue;
            if(i>=2&&i<=3&&j>3&&j<13)continue;
            V n=norm(cross(r-p,q-p));
            M paint=(j>=17&&j<31)||i==16?M::Cobalt:M::Enamel;
            f.plank(paint,(p+q+r+t)*.25+n*.017,((r-p)+(t-q))*.267,n*.022,((q-p)+(t-r))*.265);
            if(j%2==0)f.pod(M::Steel,p+n*.042,{.012,.012,.012},{},8);
        }
    }
    // Framed acrylic nose and the remains of the navigator's sight.
    f.ell(M::Slate,{0,1.145,2.68},X*.52,Y*.52,Z*.454,{},48);
    for(int i=0;i<8;i++){
        double a=i*tau/8;
        f.sweep(M::Cobalt,26,8,[&](double u){return V{0,1.145,2.68}+
            ring(X,Y,a)*(.52*std::sin(u*pi*.5))-Z*(.46*std::cos(u*pi*.5));},
            [](double){return .019;},[](double,V){return Blend{};});
    }
    f.rim(M::Brass,{0,1.145,2.28},X*.236,Y*.236,.018);
    for(int j=2;j<=14;j+=3){
        double a=j*tau/32;
        line(hull(3.54,a),hull(4.1,a)+Y*.33,.045,M::Cobalt);
        line(hull(4.1,a)+Y*.33,hull(4.73,a)+Y*.15,.031,M::Steel);
    }
    for(double s:{-1.,1.}){
        auto wing=[&](double u,double a){
            double w=(1.52-.77*u)*std::sqrt(std::max(.002,1.-std::pow(u,14)));
            return V{s*(.58+7.3*u),.68+.63*u+.163*w*std::sin(a),5.61+.87*u+w*std::cos(a)};
        };
        for(int j=0;j<9;j++)f.loft(j==7||j==2?M::Cobalt:M::Enamel,12,40,[&](double u,double a){
            return wing((j+u)/9.,a);},[](double,V){return Blend{};});
        for(int i=0;i<8;i++){
            V a=wing(i/9.,pi),b=wing((i+1)/9.,pi);
            f.anchors.push_back({a,b,.11});
            line(wing(i/9.,.68),wing((i+1)/9.,.68),.014,M::Steel);
        }
        V hub{2.53*s,1.22,3.67};
        f.loft(M::Cobalt,46,86,[&](double u,double a){
            double r=.735*(.97+.03*std::sin(pi*u)-.53*std::pow(u,4));
            return hub+ring(X,Y,a)*r+Z*(.23+2.63*u);
        },[](double,V){return Blend{};});
        f.rim(M::Enamel,hub+Z*.247,X*.694,Y*.694,.061);
        for(int j=0;j<14;j++){
            double a=j*tau/14;
            V d=ring(X,Y,a);
            V base=hub+Z*.27;
            line(base+d*.18,base+d*.61,.089,M::Rubber);
            for(int k=0;k<7;k++)f.rod(M::Steel,base+d*(.32+k*.036),base+d*(.334+k*.036),.108,.108,12);
            line(base+d*.19-Z*.092,base+d*.59-Z*.094,.015,M::Brass);
        }
        for(int j=0;j<3;j++){
            double a=tau*j/3+.368*s;
            V d=ring(X,Y,a),across=ring(X,Y,a+pi/2);
            auto blade=[&](double u,double b){
                double w=.016+.14*std::sqrt(std::max(0.,std::sin(pi*u)));
                return hub+d*(.15+1.34*u)+across*(w*std::cos(b)+.105*u*u)
                    +Z*(w*.28*std::sin(b)+.045*std::cos(b)*(1.-u)-.18*u*u);
            };
            for(int k=0;k<2;k++)f.loft(k?M::Gold:M::Rubber,38,24,[&](double t,double b){
                return blade(k?.91+.09*t:.91*t,b);},[](double,V){return Blend{};});
            f.anchors.push_back({hub,blade(1,0),.12});
        }
        f.pod(M::Enamel,hub,{.29,.29,.48},{},40);
        f.loft(M::Cobalt,45,26,[&](double t,double a){
            return V{s*2.54*t,1.76+.089*std::sin(a),12.57+.45*t+.92*(1.-.78*t)*std::cos(a)};
        },[](double,V){return Blend{};});
    }
    f.loft(M::Cobalt,42,28,[](double t,double a){
        return V{.11*(1.-.79*t)*std::sin(a),1.87+1.99*t,12.58+.61*t+.92*(1.-.64*t)*std::cos(a)};
    },[](double,V){return Blend{};});
}
}
