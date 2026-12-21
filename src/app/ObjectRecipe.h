#pragma once
#include "ObjectCausality.h"
#include <map>
#include <numbers>
#include <string_view>

namespace OASIS::Objects94 {
enum Paint { Siding,Trim,Roof,Bark,Leaf,Pine,Oak,Asphalt,Iron,Steel,Cream,Blue,Red,Amber,
    Glass,Soot,Light,Hot,Water,Cheddar,Green,Cyan,Violet,Yellow,White,Gray };
struct Finish {float r,g,b,rough=.78f,metal=0,glow=0;};
inline constexpr Finish palette[]{
    {.39f,.48f,.43f},{.84f,.76f,.58f},{.16f,.047f,.028f},{.17f,.067f,.025f},
    {.14f,.32f,.054f},{.052f,.173f,.046f},{.46f,.22f,.089f},{.063f,.058f,.055f},
    {.032f,.026f,.021f,.32f,.55f},{.62f,.65f,.68f,.24f,.89f},{.82f,.78f,.65f,.36f},
    {.026f,.098f,.47f,.41f},{.75f,.045f,.016f,.35f},{.98f,.39f,.035f},
    {.35f,.72f,.79f,.095f},{.008f,.009f,.011f,.46f},{1,.73f,.39f,.28f,0,3},
    {1,.055f,.005f,.38f,0,2},{.13f,.43f,.57f,.1f},{.99f,.45f,.023f},
    {.03f,.87f,.11f},{0,.86f,.92f},{.8f,.02f,.68f},{.96f,.83f,.02f},{.92f,.92f,.92f},{.21f,.22f,.23f}
};
enum Part { Fixed,Pane,Shards,LightOn,Element,Fluid,Noodles,Cooked,Sauce,Serving,
    SnowA,SnowB,SnowC,TestCard,Tip,Load,GripSpade,GripPliers,GripKnife,GripStone,GripKettle,GripDinner };
inline bool Visible(Part part,const Lab& lab,int phase){
    const auto& k=lab.kitchen;
    switch(part){
    case Fixed:return true;
    case Pane:return !lab.shattered;
    case Shards:return lab.shattered;
    case LightOn:return lab.Light();
    case Element:return lab.Heat();
    case Fluid:return k.water>0.;
    case Noodles:return k.pasta&&k.cooked<1.;
    case Cooked:return k.cooked>=1.&&!k.cheese;
    case Sauce:return k.cheese&&!k.served;
    case Serving:return k.served;
    case SnowA:case SnowB:case SnowC:return lab.Screen()==Picture::Snow&&int(part)-SnowA==phase;
    case TestCard:return lab.Screen()==Picture::Bars;
    default:return false;
    }
}
struct Triangle {V a,b,c;};
using Pieces=std::map<std::pair<Part,Paint>,std::vector<Triangle>>;
struct Recipe {
    Pieces pieces;
    Part part{Fixed};
    void Quad(Paint m,V a,V b,V c,V d){
        auto& out=pieces[{part,m}];out.push_back({a,b,c});out.push_back({a,c,d});
    }
    void Block(Paint m,V c,V s){
        V x{s.x*.5,0,0},y{0,s.y*.5,0},z{0,0,s.z*.5};
        for(double sign:{-1.,1.}){
            auto side=[&](V a,V b,V h){
                auto o=c+h*sign;a=a*sign;Quad(m,o-a-b,o+a-b,o+a+b,o-a+b);
            };
            side(x,y,z);side(y,z,x);side(z,x,y);
        }
    }
    void Rod(Paint m,V a,V b,double radius,double endRadius=0.,int sides=12){
        if(endRadius==0.)endRadius=radius;
        const V n=unit(b-a),x=unit(cross(n,std::abs(n.y)<.9?V{0,1,0}:V{1,0,0})),y=cross(n,x);
        auto ring=[&](int i){double t=2.*std::numbers::pi*i/sides;return x*std::cos(t)+y*std::sin(t);};
        for(int i=0;i<sides;++i){
            auto p=ring(i),q=ring(i+1);
            Quad(m,a+p*radius,a+q*radius,b+q*endRadius,b+p*endRadius);
            auto& out=pieces[{part,m}];
            out.push_back({a,a+q*radius,a+p*radius});out.push_back({b,b+p*endRadius,b+q*endRadius});
        }
    }
    void Orb(Paint m,V c,V r,int n=10){
        auto pt=[&](int row,int col){
            double t=std::numbers::pi*(double(row)/6.-.5),u=2.*std::numbers::pi*col/n;
            return c+V{r.x*std::cos(t)*std::cos(u),r.y*std::sin(t),r.z*std::cos(t)*std::sin(u)};
        };
        auto& out=pieces[{part,m}];
        for(int j=0;j<6;++j)for(int i=0;i<n;++i){
            const auto a=pt(j,i),b=pt(j+1,i),d=pt(j,i+1),e=pt(j+1,i+1);
            if(j<5)out.push_back({a,b,e});
            if(j>0)out.push_back({a,e,d});
        }
    }
    void Lettering(std::string_view text,V at,double pitch){
        constexpr std::string_view letters="STANDBY KD";
        constexpr unsigned glyph[][5]={{7,4,7,1,7},{7,2,2,2,2},{2,5,7,5,5},{5,7,7,7,5},
            {6,5,5,5,6},{6,5,6,5,6},{5,5,2,2,2},{},{5,5,6,5,5}};
        for(char ch:text){
            auto i=letters.find(ch);
            if(i<9)for(int r=0;r<5;++r)for(int x=0;x<3;++x)if(glyph[i][r]&(4>>x))
                Block(White,at+V{x*pitch,-r*pitch,0},{pitch,pitch,.001});
            at.x+=4*pitch;
        }
    }
    void Television(){
        part=Fixed;
        Block(Oak,{1.43,1.33,6.52},{1.2,.84,.62});
        Block(Iron,{1.43,1.33,6.194},{1.14,.78,.043});
        Block(Soot,{1.32,1.33,6.165},{.86,.662,.024});
        for(double y:{1.52,1.36})Rod(Gray,{1.87,y,6.18},{1.87,y,6.113},.063);
        for(int i=0;i<10;++i)Block(Soot,{1.87,1.03+i*.021,6.17},{.17,.012,.014});
        // Short, independent RF loop on the left of the receiver.
        Rod(Blue,{.27,1.18,5.98},{.27,1.18,6.89},.013);
        Rod(Blue,{.99,1.18,5.98},{.99,1.18,6.19},.013);
        part=TestCard;
        constexpr Paint bars[]{White,Yellow,Cyan,Green,Violet,Red,Blue};
        for(int i=0;i<7;++i)Block(bars[i],{1.32+(i-3)*.116,1.33,6.148},{.116,.61,.006});
        Block(Soot,{1.32,1.33,6.14},{.58,.136,.006});
        Lettering("STAND BY",{1.08,1.362,6.135},.016);
        unsigned seed=1994;
        for(int f=0;f<3;++f){
            part=Part(int(SnowA)+f);
            for(int j=0;j<36;++j)for(int i=0;i<48;++i){
                seed=1664525u*seed+1013904223u;
                constexpr Paint noise[]{Soot,Gray,Cream,White};
                V p{.912+i*.017,1.024+j*.017,6.145},x{.017,0,0},y{0,.017,0};
                Quad(noise[seed>>30],p,p+y,p+y+x,p+x);
            }
        }
    }
    void Kitchenette(){
        part=Fixed;
        Block(Oak,bench.c,bench.size);Block(Cream,{0,.91,6.53},{4.45,.05,.79});
        for(int i=-2;i<=2;++i){
            Block(Trim,{i*.86,.48,6.15},{.83,.71,.045});
            Block(Iron,{i*.86,.72,6.11},{.17,.025,.042});
        }
        Block(Iron,{-1.24,.95,6.39},{.65,.03,.53});
        Rod(Gray,{-1.24,.96,6.39},{-1.24,.979,6.39},.225);
        Rod(Steel,{-1.24,.98,6.39},{-1.24,1.15,6.39},.177,.188,24);
        Rod(Iron,{-1.24,1.15,6.39},{-1.24,1.154,6.39},.173,0,24);
        for(double x:{-.22,.22})Block(Soot,{-1.24+x,1.09,6.39},{.11,.04,.076});
        Block(Steel,{-.34,.939,6.54},{.59,.018,.51});Block(Gray,{-.34,.949,6.54},{.49,.01,.43});
        Rod(Steel,{-.34,.94,6.76},{-.34,1.27,6.76},.022);
        Rod(Steel,{-.34,1.27,6.76},{-.34,1.27,6.53},.022);
        Rod(Steel,{-.34,1.27,6.53},{-.34,1.21,6.53},.022);
        Rod(Cream,{.23,.94,6.36},{.23,.995,6.36},.127,.16);
        part=Element;Rod(Hot,{-1.24,.97,6.39},{-1.24,.982,6.39},.217);
        part=Fluid;Rod(Water,{-1.24,1.154,6.39},{-1.24,1.157,6.39},.168);
        for(Part state:{Noodles,Cooked,Sauce,Serving}){
            part=state;
            V at=state==Serving?V{.23,.996,6.36}:V{-1.24,1.158,6.39};
            for(int i=0;i<39;++i){
                double r=.019*std::sqrt(i),u=i*2.4;
                V p=at+V{r*std::cos(u),.022-r*.14,r*std::sin(u)};
                Rod(state==Noodles?Cream:state==Cooked?Yellow:Cheddar,p,p+V{.02*std::sin(u),.006,.02*std::cos(u)},.012,0,6);
            }
        }
    }
    void House(){
        part=Fixed;
        for(auto b:walls)Block(b.size.y<.2?Roof:Siding,b.c,b.size);
        Block(Trim,{0,.008,5},{4.78,.02,4.});
        for(int i=0;i<13;++i){
            double y=.17+.205*i;
            for(auto b:walls)if(b.c.z==3&&std::abs(b.c.y-y)<b.size.y*.5)
                Block(Siding,{b.c.x,y,2.915},{b.size.x,.025,.036});
        }
        for(double x:{-2.01,-.98,-.72,.72})Block(Trim,{x,1.39,2.895},{.074,2.78,.076});
        for(double y:{.86,2.02})Block(Trim,{-1.495,y,2.93},{1.12,.063,.25});
        for(int i=0;i<2;++i)Block(Iron,{i?.90:2.16,1.34,2.85},{.14,.29,.13});
        Block(Iron,{0,2.69,5},{.36,.18,.36});
        Orb(Cream,{0,2.54,5},{.16,.13,.16});
        Orb(Cream,{0,2.48,2.79},{.116,.092,.116});
        part=LightOn;
        Orb(Light,{0,2.54,5},{.164,.134,.164});
        Orb(Light,{0,2.48,2.79},{.12,.096,.12});
        part=Pane;Block(Glass,glass.c,glass.size);
        part=Shards;
        for(int i=0;i<24;++i){
            V p{-1.92+.83*std::abs(std::sin(57.*i)),.026,3+.53*std::sin(12.*i)};
            pieces[{part,Glass}].push_back({p,p+V{.014,.006,.066},p+V{.058,0,.014}});
        }
        part=Fixed;Block(Asphalt,drive.c,drive.size);
        for(int i=0;i<95;++i)Block(i%3?Iron:Gray,{1.96+std::sin(i*98.),.0224,.55+1.72*std::cos(i*25.7)},{.016,.001,.011});
        Block(Bark,trunk.c,trunk.size);
        // Keep a broad face for engraving while rounding the silhouette.
        for(double x:{-.31,.31})for(double z:{-.31,.31})
            Rod(Bark,{-2.25+x,0,.8+z},{-2.25+x,2.81,.8+z},.045,.025,8);
        for(int i=0;i<14;++i){
            const double t=i*2.4;
            V p=trunk.c+V{1.06*std::sin(t),1.63+.15*i,1.06*std::cos(t)};
            Rod(Bark,{-2.25,2.12+.05*i,.8},p,.102,.026,8);
            Orb(i%3?Leaf:Pine,p,{1.05,.86,1.09});
            Rod(Bark,{-2.25,.45,.8},{-2.25+.67*std::sin(t),0,.8+.67*std::cos(t)},.147,.033,7);
        }
        Rod(Bark,{-2.25,2.8,.8},{-2.25,4.38,.8},.32,.12);
        // Ridges leave a smooth, uninterrupted writing face on the south side.
        for(int i=0;i<9;++i)for(double side:{-1.,1.})
            Rod(Bark,{-2.25+side*.312,.23,.55+i*.064},{-2.25+side*.312,2.87,.54+i*.064},.015,.023,6);
    }
    void Equipment(){
        part=GripSpade;
        Rod(Oak,{0,0,-.06},{0,0,1.15},.019);
        Rod(Red,{0,0,-.08},{0,0,.21},.022);
        Block(Steel,{0,0,1.24},{.255,.019,.285});
        for(double x:{-.12,.12})Block(Steel,{x,.023,1.227},{.012,.045,.235});
        Rod(Iron,{0,0,.97},{0,0,1.16},.027);
        part=Load;Orb(Oak,{0,.043,1.23},{.11,.056,.129});
        part=GripPliers;
        for(double s:{-1.,1.}){
            Rod(Red,{s*.04,0,-.042},{s*.012,0,.129},.015);
            Rod(Steel,{s*.012,0,.129},{-s*.018,0,.21},.016,.006);
        }
        Rod(Iron,{0,-.017,.139},{0,.017,.139},.012);
        part=GripKnife;
        Block(Oak,{0,0,.027},{.03,.043,.137});
        Block(Steel,{0,0,.173},{.006,.047,.16});
        for(double x:{-.003,.003})pieces[{part,Steel}].push_back({{x,.023,.25},{x,.021,.284},{x,-.023,.25}});
        part=GripStone;Orb(Gray,{0,.018,.077},{.093,.065,.079},7);
        part=GripKettle;
        Orb(Cream,{0,-.084,.155},{.109,.093,.11},18);
        Rod(Steel,{0,-.023,.21},{0,.04,.31},.042,.022);
        Rod(Iron,{0,-.004,.155},{0,.018,.155},.062);
        Rod(Red,{0,.019,.155},{0,.039,.155},.021);
        Rod(Soot,{0,0,-.047},{0,0,.06},.017);
        Rod(Soot,{0,0,-.047},{0,-.106,.004},.017);
        Rod(Soot,{0,-.106,.004},{0,-.106,.092},.017);
        part=GripDinner;
        Block(Blue,{0,.02,.114},{.133,.202,.055});
        Block(Amber,{0,-.034,.083},{.123,.045,.009});
        Lettering("KD",{-.044,.078,.081},.013);
        part=Tip;Orb(White,{},{.005,.005,.005},6);
    }
    Recipe(){House();Kitchenette();Television();Equipment();}
};
}
