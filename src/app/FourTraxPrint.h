#pragma once
#include "SoilContact.h"
#include <array>
#include <bit>
#include <cstdint>
#include <memory>
#include <numbers>

namespace OASIS {
// A contact supplies endpoints, never a list of lug hits. The two axles have
// different patterns in PATCH-026: five staggered rows, 30/25 repeats per turn.
class FourTraxPrint {
    using Point=Matter::Tangent2;
    struct Contact {
        Point p{},forward{};
        double phase{},radius{},halfLength{},sinkage{},slip{},speed{},width{};
    };
    struct Sweep {Contact first{},last{};bool connected{},pending{};};
    std::array<Sweep,4> wheels_{};
    bool industrial_{};
public:
    FourTraxPrint()=default;
    explicit FourTraxPrint(bool industrial):industrial_(industrial){}
    // One local frame per affected 10 cm cell. No per-frame history or GPU page.
    struct Mark {
        int16_t side{},arc{}; // tenths of a millimetre from the cell centre
        int8_t fx{},fy{};
        uint8_t code{}; // quarter mm + 64 rear. Codes 129..255 carry industrial tread
        bool operator==(const Mark&)const=default;
        Point Encode(double x,double y)const{
            // Dry Earth detail has constant coast -100 and integral biome.
            // Keep the sign and the rounded biome. Decode before hydro shading.
            // One turn segment fits in +/- 2048 tenths of a mm. The
            // upper bits select road, motorcycle or heavy dual treads.
            const int family=(arc+2048)/4096;
            return {-256.-code-family*256.+(arc-4096*family)*.0001+(x*fx+y*fy)/127.,
                    side*.0001+(x*fy-y*fx)/127.};
        }
    };
    using Page=std::array<Mark,400>;
    static_assert(sizeof(Mark)==8);
    using Image=std::shared_ptr<const Page>;
    void Observe(unsigned wheel,Point center,Point forward,double phase,double radius,
                 double length,double sinkage,double slip,double speed,bool loaded,double width=0.){
        auto& s=wheels_[wheel];
        if(!loaded){s.connected=false;return;}
        Contact sample{center,forward,phase,radius,length*.5,sinkage,slip,speed,width};
        // Reject discontinuities, including a reset within the same chart.
        const auto dx=center.x-s.last.p.x,dy=center.y-s.last.p.y;
        if(!s.connected||dx*dx+dy*dy>1.)s.first=sample;
        else{
            if(!s.pending)s.first=s.last;
            // Unwrap consecutive physics samples. An MT2 sweep at 80 km/h
            // can travel more than half a revolution between publications.
            constexpr double turn=2.*std::numbers::pi;
            sample.phase+=turn*std::round((s.last.phase-phase)/turn);
        }
        s.last=sample;s.connected=s.pending=true;
    }
    bool Moving()const{
        for(const auto& s:wheels_)if(s.pending&&(s.last.speed>.025||s.last.slip>.055))return true;
        return false;
    }
    template<class F> void ContactPages(F visit)const{
        for(const auto& s:wheels_)if(s.pending&&(s.last.speed>.025||s.last.slip>.055)){
            const auto a=s.first.p,b=s.last.p;
            const auto page=[](double x){return int(std::floor(x*.5));};
            const double span=.32+std::max(s.first.halfLength,s.last.halfLength);
            for(int j=page(std::min(a.y,b.y)-span);j<=page(std::max(a.y,b.y)+span);++j)
                for(int i=page(std::min(a.x,b.x)-span);i<=page(std::max(a.x,b.x)+span);++i)visit(i,j);
        }
    }
    void Finish(){
        for(auto& s:wheels_){if(!s.pending)s.connected=false;s.pending=false;}
    }

    // Called only AFTER a leaf has passed its existing publication threshold.
    // Copy on the first actual write, keeping older worker snapshots immutable.
    template<class Leaf> void Apply(Leaf& leaf,const Leaf* old,const std::array<uint32_t,20>* changed=nullptr)const{
        if(old)leaf.print=old->print;
        std::shared_ptr<Page> edit;
        const auto write=[&](int i,Mark mark){
            const auto previous=edit?(*edit)[i]:leaf.print?(*leaf.print)[i]:Mark{};
            if(mark==previous)return;
            if(!edit)edit=leaf.print?std::make_shared<Page>(*leaf.print):std::make_shared<Page>();
            (*edit)[i]=mark;
        };
        if(old&&old->print){
            // Only revisit the columns already changed by MT2. A deposit
            // covering the relief or a new material replaces the old print.
            for(int y=0;y<20;++y){
                uint32_t mask=changed?(*changed)[y]:0xfffffu;
                for(;mask;mask&=mask-1){
                    const int i=y*20+std::countr_zero(mask),j=i+y;
                    if(!(*old->print)[i].code)continue;
                    if(old->cover[i]!=leaf.cover[i]||leaf.height[j]-old->height[j]>.016f)write(i,{});
                }
            }
        }
        const double ox=leaf.key.x*2.,oy=leaf.key.y*2.;
        // A following rear wheel owns the overlap of the two tire paths.
        for(unsigned w:{0u,3u,1u,2u}){
            const auto& s=wheels_[w];
            if(!s.pending)continue;
            const auto& a=s.first;const auto& b=s.last;
            const bool rear=w==1||w==2;
            const int family=b.width<=0.?0:b.width<.15?1:b.width<.23?2:3;
            const double pitch=family==1?.082:family==2?.032:family==3?.061:2.*std::numbers::pi*b.radius/(industrial_?(rear?22.:18.):(rear?25.:30.));
            const double vx=b.p.x-a.p.x,vy=b.p.y-a.p.y,len2=vx*vx+vy*vy;
            const double pad=std::max(a.halfLength,b.halfLength)+std::max(b.width*.5+.071,industrial_?.31:.2);
            const auto cell=[](double x){return std::clamp(int(std::floor(x*10.)), -1,20);};
            const int x0=std::max(0,cell(std::min(a.p.x,b.p.x)-pad-ox));
            const int y0=std::max(0,cell(std::min(a.p.y,b.p.y)-pad-oy));
            const int x1=std::min(19,cell(std::max(a.p.x,b.p.x)+pad-ox));
            const int y1=std::min(19,cell(std::max(a.p.y,b.p.y)+pad-oy));
            if(x1<x0||y1<y0)continue;
            const double roll=b.radius*(b.phase-a.phase);
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
                const double rx=ox+(x+.5)*.1-a.p.x,ry=oy+(y+.5)*.1-a.p.y;
                const double t=len2>1.e-10?std::clamp((rx*vx+ry*vy)/len2,0.,1.):1.;
                const double dx=rx-t*vx,dy=ry-t*vy;
                const double fx=std::lerp(a.forward.x,b.forward.x,t),fy=std::lerp(a.forward.y,b.forward.y,t);
                const double side=dx*fy-dy*fx,along=dx*fx+dy*fy;
                const double margin=family?b.width*.5+.071:industrial_?((rear?.497:.32)*.46+.071):(rear?.178:.167);
                if(industrial_&&leaf.cover[y*20+x]>=9)continue;
                if(std::abs(side)>margin||std::abs(along)>b.halfLength+.05)continue;
                // Wheel spin or lateral scraping washes out the block edges.
                const double strength=1./(1.+3.*std::lerp(a.slip,b.slip,t)/(1.+std::lerp(a.speed,b.speed,t)));
                const double depth=std::min(.016,std::lerp(a.sinkage,b.sinkage,t))*strength;
                // Pavement or bare rock carries a dark rubber transfer, never a rut of that depth.
                const auto cover=leaf.cover[y*20+x];
                const int d=(cover==9||cover==3)?int(14.+24.*(1.-strength)):
                    int(std::round(4000.*depth));
                const double arc=std::remainder(a.phase*a.radius+t*roll+along,pitch);
                if(d<1){if(std::abs(side)<.1)write(y*20+x,{});continue;}
                write(y*20+x,{int16_t(std::round(side*10000.)),int16_t(4096*family+std::round(arc*10000.)),
                    int8_t(std::round(127.*fx)),int8_t(std::round(127.*fy)),uint8_t((industrial_?128+std::min(63,d):d)+(rear?64:0))});
            }
        }
        if(edit)leaf.print=std::move(edit);
    }
};
}
