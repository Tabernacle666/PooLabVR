#pragma once
#include <algorithm>
#include <cmath>
#include <span>
namespace OASIS::Weather {
struct Vec {float x{},y{},z{};};
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,float b){return {a.x*b,a.y*b,a.z*b};}
inline float Dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float Len(Vec a){return std::sqrt(Dot(a,a));}
inline float Smooth(float a,float b,float x){float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3.f-2.f*t);}
// Authored vertical boundary, relative to the permanent terrain horizon.
inline constexpr float StormStart=110.f,StormFull=150.f,FlightCeiling=160.f;
inline float Storm(float altitude){return Smooth(StormStart,StormFull,altitude);}
inline float WindScale(float altitude){return 1.f+3.f*Storm(altitude);}
inline float Rain(float groundRain,float altitude){return std::lerp(std::clamp(groundRain,0.f,1.f),1.f,Storm(altitude));}
struct Settings {float radius=42.f,intensity=.18f;bool rain=false,snow=false;};
struct Obstacle {Vec center,half;};
struct Sample {Vec wind;float flutter{},gust{},weight{};};
inline float RadiusWeight(float d,float r){r=std::clamp(r,3.f,112.f);return 1.f-Smooth(.75f*r,r,d);}
inline float DetailRate(float d){const float q=std::max(1.f,d/12.f);return 1.f/(q*q);}
// The Orbit value is a ceiling, not a permanently sustained storm.
inline float EffectiveIntensity(float ceiling,double seconds){
    ceiling=std::clamp(ceiling,0.f,1.f);
    const double t=seconds*.2; // five times the old meteorological period
    const float normal=std::min(.30f,ceiling);
    const float baseline=normal*(.95f+.05f*float(std::sin(t*.071+1.2)));
    const float crest=std::max(0.f,float(std::sin(t*.12-1.57079632679)));
    const float rare=std::pow(crest,32.f);
    return 2.f*(baseline+(ceiling-baseline)*rare);
}
inline Vec MeanWind(float intensity,double seconds){
    const float i=std::clamp(intensity,0.f,2.f);
    const float a=.4f+.25f*float(std::sin(seconds*.2*.008));
    const float speed=(.12f+5.f*std::min(1.f,i))*std::max(1.f,i);
    return {std::cos(a)*speed,0.f,std::sin(a)*speed};
}
inline Sample Evaluate(Vec p,Vec viewer,double t,const Settings& settings,std::span<const Obstacle> obstacles={},float audioWeight=-1.f){
    const float weight=audioWeight>=0.f?std::clamp(audioWeight,0.f,1.f):RadiusWeight(Len(p-viewer),settings.radius);
    if(weight<=0.f)return {};
    t*=.2;
    const float physical=std::clamp(settings.intensity,0.f,2.f),i=std::min(1.f,physical),severity=std::max(1.f,physical);
    const float a=.4f+.25f*float(std::sin(t*.008));
    const Vec along{std::cos(a),0,std::sin(a)},side{-along.z,0,along.x};
    const float down=Dot(p,along),cross=Dot(p,side);
    const double phase=(double(down)-t*5.)*.024;
    const float gust=Smooth(.66f,.98f,float(.65*std::sin(phase)+.35*std::sin(phase*.593+1.7)));
    const float local=float(.5+.5*std::sin(double(down)*.13+double(cross)*.18-t*1.05));
    const float speed=.12f+5.f*i+(.8f+1.5f*i)*Smooth(.3f,.9f,local)+(5.f+5.f*i)*gust;
    Vec v=along*speed+side*(.25f*float(std::sin(t*.7+cross*.12)));
    for(const auto& b:obstacles){
        if(b.half.x<=0||b.half.y<=0||b.half.z<=0)continue;
        const Vec q=p-b.center;
        const float length=std::abs(along.x)*b.half.x+std::abs(along.z)*b.half.z;
        const float width=std::abs(side.x)*b.half.x+std::abs(side.z)*b.half.z;
        const float x=Dot(q,along),z=Dot(q,side);
        const float height=1.f-Smooth(b.half.y,b.half.y+10.f,std::abs(q.y));
        const float wake=Smooth(length*.7f,length+2.f,x)*(1.f-Smooth(length+3.f,length+4.f*width+8.f,x))*(1.f-Smooth(width*.6f,width*1.5f+2.f,std::abs(z)))*height;
        const float edge=(1.f-Smooth(2.f,10.f,std::abs(std::abs(z)-width)))*(1.f-Smooth(length,length+12.f,std::abs(x)))*height;
        const float front=(1.f-Smooth(2.f,12.f,std::abs(x+length)))*(1.f-Smooth(width*.5f,width+5.f,std::abs(z)))*height;
        const float swirl=float(std::sin(t*.65+x*.17+z*.3));
        v=v+along*(speed*(.45f*edge-.80f*wake))+side*(wake*swirl*speed*.45f);
        v.y+=speed*(wake*.20f*swirl-front*.18f+edge*.08f);
    }
    return {v*(weight*severity),(.025f+.12f*i+.25f*local+.6f*gust)*weight*severity,gust*weight,weight};
}
}
