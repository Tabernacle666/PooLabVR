#pragma once
#include "EarthSoilMesh.h"

namespace OASIS::Yard {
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
    case '2':return "01110100010000100010001000100011111";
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
    constexpr Stock marker{YardTrench::X-Mid+5.8,-YardTrench::HalfLength,0.,0.,"EAU 2 M",Bed::Asphalt};
    for(size_t i=0;i<=std::size(Stocks);++i){
        const bool trench=i==std::size(Stocks);
        const auto& pile=trench?marker:Stocks[i];
        const bool row=trench||std::abs(pile.z)==36.;
        const auto p=surface.body.center+Point(row?pile.x:std::copysign(44.,pile.x),
                                               row&&!trench?std::copysign(44.,pile.z):pile.z);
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
