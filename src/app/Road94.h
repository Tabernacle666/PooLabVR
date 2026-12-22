#pragma once
#include "BridgeTrial.h"
#include <array>
#include <string_view>

namespace OASIS::Road94 {
// One shared set of plates, galvanized hardware and stroke outlines.
// The ink material alone has a retroreflective lobe in scene.hlsl.
constexpr float Red=75,Green=76,Ink=77,Steel=78,Blue=79,White=74;
enum class Plate { Stop,Route,Autoroute,Destination };
struct Sign {double station,z;Plate plate;std::string_view legend;bool quebec=true;std::string_view second{};};
constexpr Sign Signs[]{
    {25.,-4.95,Plate::Route,"155"},
    {51.,-4.95,Plate::Stop,"ARRET"},
    {119.,-4.95,Plate::Route,"155"},
    {150.,-5.35,Plate::Destination,"LA TUQUE"}
};
// XY pairs on a 6 by 9 em grid. Separate strokes begin after a space.
inline std::string_view Strokes(char c){
    constexpr std::string_view digits[]{
        "010819596861501001", "174940 2060", "08195968650060",
        "081959686635556461502001", "505949040363", "69090545556461501001",
        "586919080110506164551504", "096920", "195968665515060819 1504011050616455",
        "011050616859190806155566"
    };
    constexpr std::string_view letters[]{
        "00294960 1353","0009495866550500 5564615000","681929180701105061",
        "0009395867614000","69090060 0555","690900 0555","68191908011050616333",
        "0900 0555 6960","0959 2920 0050","010120406159","0900 0369 2450","090060",
        "0009346960","00096069","190801105061685919","00094958665505","190801105061685919 3360",
        "00094958665505 3560","681919080615455461501001","0969 3930","090110506169","093069",
        "0901336169","0960 0069","093569 3530","09690060"
    };
    if(c=='-')return "1555";
    return c>='0'&&c<='9'?digits[c-'0']:c>='A'&&c<='Z'?letters[c-'A']:"";
}
template<class Emit> void Board(const Sign& sign,Emit emit){
    const bool stop=sign.plate==Plate::Stop,guide=sign.plate==Plate::Destination;
    const bool pair=!sign.second.empty();
    const double w=guide?std::max(1.26,.118*double(std::max(sign.legend.size(),sign.second.size()))+.16):stop?.45:.405;
    const double h=pair?.65:guide?.34:stop?.45:.47;
    const double y=pair?2.28:1.94,cut=stop?w*(2.-std::sqrt(2.)):.037;
    const float ground=stop?Red:sign.plate==Plate::Autoroute?Blue:Green;
    // Local X points along traffic. Horizontal reading direction is -Z.
    const auto p=[&](double u,double v,double x){return WorldPoint{sign.station+x,y+v,sign.z-u};};
    const auto tri=[&](WorldPoint a,WorldPoint b,WorldPoint c,float mat){
        if((b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y)>0.)std::swap(b,c);
        emit(a,b,c,mat);
    };
    const auto rect=[&](double u,double v,double a,double b,double x,float mat){
        tri(p(u,v,x),p(a,v,x),p(a,b,x),mat);tri(p(u,v,x),p(a,b,x),p(u,b,x),mat);
    };
    for(int side=guide?-1:0;side<=(guide?1:0);side+=2){
        const double u=.61*w*side;
        for(int j=0;j<6;++j){
            const auto point=[&](int n,double height){
                const double a=n*1.0471975511966;
                return p(u+.046*std::sin(a),height,.057+.046*std::cos(a));
            };
            const auto a=point(j,-y-.48),b=point(j+1,-y-.48),c=point(j+1,h-.06),d=point(j,h-.06);
            emit(a,b,c,Steel);emit(a,c,d,Steel);
        }
    }
    const auto outline=[&](int i,double inset,double x){
        const double a=w-inset,b=h-inset,k=stop?a*(2.-std::sqrt(2.)):cut;
        const double u[]{-a+k,a-k,a,a,a-k,-a+k,-a,-a};
        const double v[]{-b,-b,-b+k,b-k,b,b,b-k,-b+k};
        return p(u[i%8],v[i%8],x);
    };
    for(int j=0;j<8;++j){
        auto a=outline(j,0,0),b=outline(j+1,0,0),c=outline(j+1,0,.012),d=outline(j,0,.012);
        emit(p(0,0,.012),d,c,Steel);emit(a,d,c,Steel);emit(a,c,b,Steel);
        tri(p(0,0,0),a,b,ground);
        a=outline(j,.014,-.004);b=outline(j+1,.014,-.004);
        c=outline(j+1,.033,-.004);d=outline(j,.033,-.004);
        tri(a,b,c,White);tri(a,c,d,White);
    }
    const auto stroke=[&](double u,double v,double a,double b,double width,float mat){
        const double dx=a-u,dy=b-v,len=std::hypot(dx,dy);
        if(len<1.e-6)return;
        const double x=dx*width/(2.*len),z=dy*width/(2.*len);
        const auto A=p(u-z-.48*x,v+x-.48*z,-.009),B=p(a-z+.48*x,b+x+.48*z,-.009);
        const auto C=p(a+z+.48*x,b-x+.48*z,-.009),D=p(u+z-.48*x,v-x-.48*z,-.009);
        tri(A,B,C,mat);tri(A,C,D,mat);
    };
    if(!stop&&!guide&&sign.quebec)for(int i=-1;i<=1;++i){
        const double u=i*.202;
        // White fleurs-de-lis are ordinary paint, as are the outlines.
        stroke(u,.165,u,.31,.022,White);
        tri(p(u,.355,-.009),p(u-.03,.29,-.009),p(u+.03,.29,-.009),White);
        for(double s:{-1.,1.}){
            stroke(u,.206,u+s*.045,.268,.021,White);
            stroke(u+s*.045,.268,u+s*.068,.246,.021,White);
            stroke(u,.203,u+s*.042,.17,.016,White);
        }
        rect(u-.045,.195,u+.045,.21,-.010,White);
    }
    if(sign.legend.empty())return;
    const auto row=[&](std::string_view text,double centreY){
      const double advance=(2.*w-(guide?.23:stop?.17:.14))/double(std::max(sign.legend.size(),sign.second.size()));
      const double height=std::min(guide?.36:stop?.23:.32,advance*1.52);
      const double baseline=guide||(!stop&&!sign.quebec)?centreY-.5*height:stop?-.125:-.31;
      const auto gap=text.rfind(' ');
      for(size_t i=0;i<text.size();++i){
        const double cell=pair&&gap!=std::string_view::npos&&i>gap?
            double(std::max(sign.legend.size(),sign.second.size())-text.size()+i):double(i);
        const double center=(cell+.5-.5*double(std::max(sign.legend.size(),sign.second.size())))*advance;
        const auto line=Strokes(text[i]);
        bool drawing=false;double u=0,v=0;
        for(size_t n=0;n<line.size();){
            if(line[n]==' '){drawing=false;++n;continue;}
            const double a=center+(line[n++]-'3')*advance*.112;
            const double b=baseline+(line[n++]-'0')*(height/9.);
            if(drawing)stroke(u,v,a,b,height*.132,Ink);
            u=a;v=b;drawing=true;
        }
        if(stop&&sign.legend=="ARRET"&&i==3){
            stroke(center-.036,.15,center,.184,.019,Ink);stroke(center,.184,center+.036,.15,.019,Ink);
        }
      }
    };
    row(sign.legend,pair?.27:0.);
    if(pair)row(sign.second,-.27);
}
// Section of galvanized W-beam facing traffic, with one post every 4 m.
template<class Emit> void Rail(double s,Emit emit){
    if(s<12||s>=156)return;
    constexpr double y[]{.32,.41,.52,.63,.72},z[]{4.89,4.78,4.87,4.78,4.89};
    for(int j=0;j<4;++j){
        const WorldPoint a{s,y[j],z[j]},b{s,y[j+1],z[j+1]},c{s+2.,y[j+1],z[j+1]},d{s+2.,y[j],z[j]};
        emit(a,b,c,Steel);emit(a,c,d,Steel);emit(c,b,a,Steel);emit(d,c,a,Steel);
    }
    if(int(s)%4==0){
        const WorldPoint a{s,-.25,4.92},b{s,.71,4.92},c{s+.12,.71,4.92},d{s+.12,-.25,4.92};
        emit(a,b,c,Steel);emit(a,c,d,Steel);emit(c,b,a,Steel);emit(d,c,a,Steel);
    }
}
}
