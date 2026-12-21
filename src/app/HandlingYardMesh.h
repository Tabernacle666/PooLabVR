#pragma once
#include "EarthSoilMesh.h"

namespace OASIS::Yard {
// Cut the lane bands out of each resident support triangle. Clipping the
// original triangle avoids floating pavement and duplicate depth surfaces.
template<class Emit> void Highway(WorldPoint center,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit){
    const auto roadSite=Canada::At((a+b+c)*(1./3.)-center);
    if(roadSite.end>100.||roadSite.Distance()>(roadSite.layby?162.:106.)){emit(a,b,c,0.f);return;}
    struct V {WorldPoint p;double x,along;};
    std::array<V,16> q{},next{},left{};
    int count=0;
    for(auto p:{a,b,c}){
        const auto s=Canada::At(p-center);
        q[count++]={p,s.lateral,-s.end};
    }
    const auto fan=[&](const auto& points,int n,float color){
        for(int i=2;i<n;++i)emit(points[0].p,points[i-1].p,points[i].p,color);
    };
    const auto clip=[&](double x,float color,bool end=false){
        if(!count)return;
        int n=0,l=0,hits=0;
        WorldPoint cut[2]{};
        auto u=q[count-1];
        for(int j=0;j<count;++j){
            const auto v=q[j];
            const double lo=end?u.along:u.x,hi=end?v.along:v.x;
            if((lo<x)!=(hi<x)){
                const double t=(x-lo)/(hi-lo);
                const V p{u.p+(v.p-u.p)*t,end?std::lerp(u.x,v.x,t):x,std::lerp(u.along,v.along,t)};
                next[n++]=left[l++]=p;
                if(hits<2)cut[hits++]=p.p;
            }
            if(hi<x)left[l++]=v;else next[n++]=v;
            u=v;
        }
        fan(left,l,color);
        if(hits==2&&roadSite.bridge&&!roadSite.dock&&std::abs(x)==Canada::halfWidth){
            const auto a0=cut[0],b0=cut[1],up=(a0-center)*(1./Planet::Radius);
            const auto a1=a0+up*.68,b1=b0+up*.68;
            emit(a0,b0,a1,19.f);emit(a1,b0,b1,19.f);
            emit(a1,b0,a0,19.f);emit(b1,b0,a1,19.f);
        }
        count=n;q=next;
    };
    if(roadSite.end>-100.)clip(0.,0.f,true);
    clip(-5.5,0.f);
    if(roadSite.dock){clip(5.5,19.f);fan(q,count,0.f);return;}
    clip(-4.65,23.f);clip(-4.48,25.f);
    clip(-.085,23.f);clip(.085,24.f);clip(4.48,23.f);
    clip(4.65,25.f);clip(5.5,23.f);
    const auto* lot=roadSite.layby;
    if(!lot||!count){fan(q,count,0.f);return;}
    // Split the remaining roadside polygon in the parking area's own frame.
    // Use the same planes for virgin terrain and the technical surface.
    const auto axis=[&](WorldPoint direction){
        for(int i=0;i<count;++i)
            q[i].x=EarthGeo::Dot(Canada::UnitVector(q[i].p-center)*Planet::Radius-lot->p,direction);
    };
    axis(lot->along);clip(-28.,0.f);
    axis(lot->along*(-1.));clip(-28.,0.f);
    axis(lot->side*(-1.));clip(lot->winter?-31.:-62.,0.f);
    if(lot->winter){fan(q,count,23.f);return;}
    axis(lot->side);clip(32.,19.f);
    axis(lot->along);clip(0.,19.f);
    fan(q,count,14.f);
}

// Use the native triangle on both sides of the apron. Clip only the paint
// boundary, after replacement of any edited 2 m detail leaves.
template<class Emit> void Paint(WorldPoint centre,WorldPoint a,WorldPoint b,WorldPoint c,Emit emit){
    const auto m=(a+b+c)*(1./3.)-centre-Centre();
    if(std::abs(m.x)>160.||std::abs(m.z)>160.||std::abs(m.y)>500.){
        emit(a,b,c,false);return;
    }
    const auto edge=Up()*(HalfPad/Planet::Radius);
    const WorldPoint planes[]{East()+edge,edge-East(),North()+edge,edge-North()};
    std::vector<WorldPoint> poly{a,b,c},inside,outside;
    for(auto n:planes){
        if(poly.empty())return;
        inside.clear();outside.clear();
        auto u=poly.back();auto du=EarthGeo::Dot(n,u-centre);
        for(auto v:poly){
            const double dv=EarthGeo::Dot(n,v-centre);
            if((du>=0.)!=(dv>=0.)){
                const auto hit=u+(v-u)*(du/(du-dv));
                inside.push_back(hit);outside.push_back(hit);
            }
            (dv>=0.?inside:outside).push_back(v);
            u=v;du=dv;
        }
        EarthSoilCut::Fan(outside,[&](auto x,auto y,auto z){emit(x,y,z,false);});
        poly.swap(inside);
    }
    EarthSoilCut::Fan(poly,[&](auto x,auto y,auto z){emit(x,y,z,true);});
}
// 5 x 7 stencilled lettering. Merge horizontal runs into one face.
inline const char* Glyph(char c){
    switch(c){
    case 'A':return "01110100011000111111100011000110001";
    case 'B':return "11110100011000111110100011000111110";
    case 'C':return "01111100001000010000100001000001111";
    case 'D':return "11110100011000110001100011000111110";
    case 'E':return "11111100001000011110100001000011111";
    case 'F':return "11111100001000011110100001000010000";
    case 'G':return "01110100011000010111100011000101110";
    case 'H':return "10001100011000111111100011000110001";
    case 'I':return "11111001000010000100001000010011111";
    case 'L':return "10000100001000010000100001000011111";
    case 'M':return "10001110111010110101100011000110001";
    case 'N':return "10001110011010110101100111000110001";
    case 'O':return "01110100011000110001100011000101110";
    case 'P':return "11110100011000111110100001000010000";
    case 'R':return "11110100011000111110101001001010001";
    case 'S':return "01111100001000001110000010000111110";
    case 'T':return "11111001000010000100001000010000100";
    case 'U':return "10001100011000110001100011000101110";
    case 'V':return "10001100011000110001100010101000100";
    case '+':return "00000001000010011111001000010000000";
    default:return "00000000000000000000000000000000000";
    }
}
template<class Emit> void Signs(const PlanetSurface& surface,Emit emit){
    // Bays face the central aisle. Keep the walking approach unobstructed.
    for(double x=-9.;x<=9.;x+=6.){
        auto at=[&](double dx,double dz){
            const auto p=surface.body.center+Point(x+dx,dz);
            return surface.RadialContact(p).value_or(p)+Up()*.026;
        };
        const auto a=at(-.06,-42.),b=at(.06,-42.),c=at(.06,-34.),d=at(-.06,-34.);
        emit(a,d,c,Up(),25.f);emit(a,c,b,Up(),25.f);
    }
    constexpr Stock boards[]{{-24,-36,0,0,"VANCOUVER",Bed::Asphalt},{24,-36,0,0,"SEPT ILES",Bed::Asphalt}};
    for(const auto& pile:boards){
        const bool row=std::abs(pile.z)==36.;
        const auto p=surface.body.center+Point(row?pile.x:std::copysign(44.,pile.x),
                                                row?-48.:pile.z);
        const auto g=surface.RadialContact(p);if(!g)continue;
        const auto normal=row?North()*(pile.z>0.?-1.:1.):East()*(pile.x>0.?-1.:1.);
        const auto right=row?East()*(pile.z>0.?1.:-1.):North()*(pile.x>0.?-1.:1.);
        const auto rect=[&](double x,double y,double w,double h,double offset,float paint){
            const auto a=*g+right*x+Up()*y+normal*offset,b=a+right*w,c=b+Up()*h,d=a+Up()*h;
            emit(a,d,c,normal,paint);emit(a,c,b,normal,paint);
            emit(a,c,d,normal*(-1.),paint);emit(a,b,c,normal*(-1.),paint);
        };
        constexpr double pixel=.071;
        const auto width=double(pile.label.size())*6.*pixel;
        for(double x:{-.35*width,.35*width})rect(x-.046,-.4,.092,2.9,-.035,19.f);
        rect(-width*.5-.18,2.06,width+.36,.89,0.,23.f);
        rect(-width*.5-.16,2.09,width+.32,.055,.006,24.f);
        double pen=-width*.5+.5*pixel;
        for(auto ch:pile.label){
            const auto* glyph=Glyph(ch);
            for(int y=0;y<7;++y)for(int x=0;x<5;){
                if(glyph[y*5+x]!='1'){++x;continue;}
                const int start=x;
                while(x<5&&glyph[y*5+x]=='1')++x;
                rect(pen+pixel*start,2.27+pixel*(6-y),pixel*(x-start),pixel,.012,25.f);
            }
            pen+=6.*pixel;
        }
    }
}
}
