#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Fairlady Devil, 48 kHz. Same code for the lab and the GT94 sound worker.
// Gains are frozen from the reference runs. No live RMS normalizer or PCM.
namespace fairlady::devil {
inline constexpr std::array<int,12> crossPlane{1,8,4,3,6,5,7,2,9,10,11,12};
struct Recipe {
    std::array<float,12> trim{.122f,.176f,.033f,.058f,-.078f,-.052f,-.109f,-.091f};
    float rise=4, left=1.81f,right=1.88f, hp=30,lp=3300,edge=670,bright=1.12f;
    float intake=.14f, cross=.4f, delay=22;
    float side=.0028073614f,drive=443.52544f,level=.32359366f;
    float decay=17, blow=1, reflection=-.29f, echo=.11f, saturation=59;
    float common=4, ambience=1, block=1, edgeLoss=1650, shadow=2500;
};
inline constexpr Recipe v8{};
inline constexpr Recipe v6{{.092f,.131f,.009f,.052f,-.055f,-.028f},
    4,2.63f,2.54f,32,2550,690,.93f,.13f,.58f,12,.003249961f,388.3914f,.28840315f};
inline constexpr Recipe viper{{.164f,.189f,.096f,.133f,.027f,.038f,-.056f,-.030f,-.099f,-.094f},
    3.5f,1.68f,1.73f,32,4000,760,1.28f,.035f,.38f,23,.0031519368f,446.26085f,.2660725f};
inline constexpr Recipe gallardo{{.021f,.006f,.003f,-.008f,-.014f,.031f,.016f,.013f,.002f,-.004f},
    2.7f,1.18f,1.14f,43,6600,980,1.58f,.09f,.54f,14,.001521654f,920.316f,.25409727f};

template<unsigned N> struct Delay {
    static_assert((N&(N-1))==0);
    float data[N]{};
    unsigned pos{};
    void Push(float x){data[++pos&(N-1)]=x;}
    float Read(float samples)const{
        samples=std::clamp(samples,0.f,float(N-2));
        unsigned i=unsigned(samples);
        return std::lerp(data[(pos-i)&(N-1)],data[(pos-i-1)&(N-1)],samples-i);
    }
};
struct Filter {
    double b0{},b1{},b2{},a1{},a2{},z1{},z2{};
    void Set(float hz,bool high=false,bool first=false) {
        const double k=std::tan(3.141592653589793*hz/48000.);
        const double q=first?1.:1.4142135623730951, k2=first?0.:k*k;
        const double norm=1/(1+q*k+k2);
        b0=(high?1.:(first?k:k2))*norm;
        b1=b0*(high?-1:1)*(first?1:2);
        b2=first?0:b0;
        a1=(first?k-1:2*(k2-1))*norm;
        a2=first?0:(1-q*k+k2)*norm;
    }
    float Tick(double x){
        const double y=b0*x+z1;
        z1=b1*x-a1*y+z2; z2=b2*x-a2*y;
        return float(y);
    }
};
inline float Valve(float age,float base,float load,float amplitude,const Recipe& p){
    const float u=age/p.rise;
    const float puff=age<160?(1-std::exp(-u*u))*std::exp(-age/p.decay):0;
    return (.28f*base+p.blow*(.55f+.95f*load)*puff)*amplitude;
}
struct Pipes {
    Delay<512> primary[12];
    Delay<4096> line[2];
    Filter hp[2],lp[2],edge[2],bounce[2];
    float loss[12]{},length[12]{};
    void Prepare(const Recipe& p,float runner,float absorption){
        for(unsigned i=0;i<12;i++){
            length[i]=std::max(.03f,runner+p.trim[i]);
            loss[i]=std::exp(-absorption*length[i]);
        }
        for(int b=0;b<2;b++){
            hp[b].Set(p.hp,true);lp[b].Set(p.lp);
            edge[b].Set(p.edge,true,true);bounce[b].Set(p.edgeLoss);
        }
    }
    float Primary(int i,float pressure,float samplesPerMetre){
        primary[i].Push(pressure);
        return primary[i].Read(length[i]*samplesPerMetre)*loss[i];
    }
    float Exit(int b,float x,float samplesPerMetre,const Recipe& p){
        auto& d=line[b];
        d.Push(hp[b].Tick(x));
        const float t=(b?p.right:p.left)*samplesPerMetre;
        const float refl=p.reflection*d.Read(3*t)+p.echo*d.Read(5*t);
        const float y=d.Read(t)+bounce[b].Tick(refl);
        return p.side*std::tanh(p.saturation*lp[b].Tick(y+p.bright*edge[b].Tick(y)));
    }
};
// The game uses its positional listener in place of this fixed stereo seat.
struct Seat {
    Filter core,shadow[2],room[2],dc[2];
    Delay<64> head[2];
    Delay<2048> ground[2];
    void Prepare(const Recipe& p){
        core.Set(22,true,true);
        for(int i=0;i<2;i++){
            shadow[i].Set(p.shadow,false,true);room[i].Set(1600);dc[i].Set(18,true);
        }
    }
    std::array<float,2> Tick(float centre,std::array<float,2> side,const Recipe& p){
        centre=core.Tick(centre);
        for(int i=0;i<2;i++) head[i].Push(shadow[i].Tick(side[i]));
        for(int i=0;i<2;i++) ground[i].Push(centre+side[i]+p.cross*head[1-i].Read(p.delay));
        for(int i=0;i<2;i++){
            auto& a=ground[i];auto& b=ground[1-i];
            const float echo=.082f*a.Read(329)-.043f*b.Read(617)+.033f*a.Read(1194)+.019f*b.Read(1713);
            side[i]=p.level*dc[i].Tick(std::tanh(p.drive*(a.Read(0)+p.ambience*room[i].Tick(echo))));
        }
        return side;
    }
};
}
