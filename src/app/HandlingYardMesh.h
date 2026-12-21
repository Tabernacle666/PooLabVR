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
    // Use the same anchored geometry feed and material IDs as the yard signs.
    const auto cross=[](WorldPoint a,WorldPoint b){
        return WorldPoint{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    };
    const auto face=[&](WorldPoint a,WorldPoint b,WorldPoint c,WorldPoint outward,float paint){
        auto n=cross(b-a,c-a);
        if(EarthGeo::Dot(n,outward)<0.){std::swap(b,c);n=n*(-1.);}
        emit(a,b,c,n*(1./n.Length()),paint);
    };
    const auto solid=[&](WorldPoint center,WorldPoint u,WorldPoint v,WorldPoint w,int sides,float coat,float ends){
        auto rim=[&](int i){
            const double angle=6.283185307179586*i/sides;
            return u*std::cos(angle)+v*std::sin(angle);
        };
        for(int i=0;i<sides;++i){
            const auto a=rim(i),b=rim(i+1);
            face(center+a-w,center+b-w,center+b+w,a+b,coat);
            face(center+a-w,center+b+w,center+a+w,a+b,coat);
            face(center+w,center+a+w,center+b+w,w,ends);
            face(center-w,center+a-w,center+b-w,w*(-1.),ends);
        }
    };
    const auto e=East(),u=Up(),n=North();
    for(double x:{-1.,1.}){
        const auto g=surface.RadialContact(surface.body.center+Point(FireX+x,FireZ));
        if(!g)continue;
        const auto origin=*g+u*SandHeight;
        for(int j=0;j<13;++j){
            const double a=6.283185307179586*j/13.;
            const auto radial=e*std::cos(a)+n*std::sin(a);
            const auto tangent=n*std::cos(a)-e*std::sin(a);
            const auto p=origin+radial*(.57+.022*std::sin(5.*j))+u*.054;
            solid(p,radial*.122,tangent*.136,u*(.092+.024*std::cos(4.*j))+radial*.03,6,19.f,19.f);
        }
        for(int j=0;j<3;++j){
            const double a=.31+2.094*j;
            const auto axis=e*std::cos(a)+n*std::sin(a);
            const auto side=n*std::cos(a)-e*std::sin(a);
            solid(origin+side*.104+u*(.076+.071*j),side*.071,u*.071,axis*.37+u*.036,8,21.f,20.f);
        }
    }
    // Open waiting shelter on the spawn side of the sand.
    if(const auto g=surface.RadialContact(surface.body.center+Point(-7.,-34.))){
        const auto box=[&](double x,double y,double z,double dx,double dy,double dz,float paint){
            solid(*g+e*x+u*y+n*z,e*dx+n*dz,n*dz-e*dx,u*dy,4,paint,paint);
        };
        for(double side:{-1.,1.}){
            for(double z:{-.65,.65})box(side*1.46,1.1,z,.045,1.22,.045,19.f);
            box(side*1.46,.52,0.,.04,.51,.65,23.f);
            box(side*.93,.18,-.32,.05,.31,.18,19.f);
        }
        box(0.,.47,-.32,1.25,.045,.22,21.f);
        box(0.,.79,-.57,1.25,.17,.035,21.f);
        box(0.,2.33,0.,1.62,.09,.83,23.f);
        box(0.,2.31,.84,1.6,.04,.012,24.f);
    }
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
