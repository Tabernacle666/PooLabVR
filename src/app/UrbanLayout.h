#pragma once
#include "BuildingCampus.h"
#include "../../patches/PATCH-020-rue-1994/StreetProfile.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace OASIS {
// Shared metric plan: publication, ground contact, hydrology and biology read
// the same geometry. Grid phase is chosen once, not moved with the viewer.
class UrbanLayout {
public:
    using Profile=VehicleLab::StreetProfile;
    static constexpr float Spacing=1000.f,HalfRoad=Profile::CurbLine;
    static constexpr float EdgeY=Profile::NormalHeights[4],CrownY=Profile::NormalHeights[5];
    static constexpr float Grass=5.5f,Walk=1.65f,Corner=2.15f,Module=1.2f;
    static constexpr unsigned GridCount=10,AccessSamples=16;
    struct Parvis {
        XMFLOAT3 center{};
        float yaw{},hx{},hz{};
        float CurbX()const{return hx+Grass+Walk;}
        float CurbZ()const{return hz+Grass+Walk;}
        float OuterX()const{return CurbX()+2*HalfRoad;}
        float OuterZ()const{return CurbZ()+2*HalfRoad;}
        XMFLOAT3 Local(XMFLOAT3 p)const{
            const float c=std::cos(yaw),s=std::sin(yaw),x=p.x-center.x,z=p.z-center.z;
            return {c*x-s*z,p.y-center.y,s*x+c*z};
        }
        XMFLOAT3 World(float x,float z,float y=0.f)const{
            const float c=std::cos(yaw),s=std::sin(yaw);
            return {center.x+c*x+s*z,center.y+y,center.z-s*x+c*z};
        }
        static float Distance(float x,float z,float a,float b,float r){
            const float qx=std::abs(x)-(a-r),qz=std::abs(z)-(b-r);
            return std::hypot(std::max(qx,0.f),std::max(qz,0.f))+std::min(std::max(qx,qz),0.f)-r;
        }
        float OuterDistance(XMFLOAT3 p)const{
            const auto q=Local(p);
            return Distance(q.x,q.z,OuterX(),OuterZ(),Corner+2*HalfRoad);
        }
        float CurbDistance(XMFLOAT3 p)const{
            const auto q=Local(p);
            return Distance(q.x,q.z,CurbX(),CurbZ(),Corner);
        }
        float AxisExtent(bool x)const{
            const float c=std::abs(std::cos(yaw)),s=std::abs(std::sin(yaw));
            return x?c*OuterX()+s*OuterZ():s*OuterX()+c*OuterZ();
        }
    };
    struct Access {
        bool x{};
        float sign{},cross{},end{};
        std::array<float,AccessSamples+1> start{};
        float CrossAt(unsigned i)const{return cross-HalfRoad+2*HalfRoad*float(i)/AccessSamples;}
        XMFLOAT3 Point(float along,float across,float y)const{
            return x?XMFLOAT3{along,y,across}:XMFLOAT3{across,y,along};
        }
        bool Contains(XMFLOAT3 p,float radius=0.f)const{
            const float a=x?p.x:p.z,b=x?p.z:p.x;
            if(std::abs(b-cross)>HalfRoad+radius)return false;
            // Broad-phase for crown/grass envelopes. Exact cross-section for
            // the ground support, from the same samples as the deck.
            if(radius>0.f){
                const auto [lo,hi]=std::minmax_element(start.begin(),start.end());
                return a>=std::min(*lo,end)-radius&&a<=std::max(*hi,end)+radius;
            }
            const float f=std::clamp((b-cross+HalfRoad)*AccessSamples/(2*HalfRoad),0.f,float(AccessSamples));
            const auto k=std::min(unsigned(f),AccessSamples-1);
            const float begin=std::lerp(start[k],start[k+1],f-k);
            return sign*(a-begin)>=0.f&&sign*(end-a)>=0.f;
        }
    };
    TerritorialCatalog::Rect domain{};
    float ground{};
    std::array<float,GridCount> xs{},zs{};
    std::vector<Parvis> parvis;
    std::vector<Access> accesses;
    std::vector<XMFLOAT3> lamps;
private:
    BuildingCampus& campus_;
    bool bound_{};
    static float AxisDistance(float p,const std::array<float,GridCount>& lines){
        const auto i=std::clamp(int(std::lround((p-lines.front())/Spacing)),0,int(GridCount)-1);
        return std::abs(p-lines[unsigned(i)]);
    }
    std::array<float,GridCount> Axis(bool x)const{
        const float edge=float(x?domain.left:domain.front);
        for(unsigned trial=0;trial<36;++trial){
            // Prefer half-kilometre centres, with deterministic alternative
            // phases if a dispersed building or its parvis occupies the line.
            const float offset=50.f+25.f*float((18u+trial)%36u);
            std::array<float,GridCount> lines{};
            bool clear=true;
            for(unsigned i=0;i<GridCount;++i){
                lines[i]=edge+offset+Spacing*i;
                for(const auto& site:parvis){
                    const float center=x?site.center.x:site.center.z;
                    if(std::abs(lines[i]-center)<site.AxisExtent(x)+HalfRoad+6.f)clear=false;
                }
            }
            if(clear)return lines;
        }
        Fail("Urbanisme: no kilometre grid phase clear of OASIS");
        return {};
    }
    bool AccessClear(const Access& a,const Parvis& owner)const{
        const auto [lo,hi]=std::minmax_element(a.start.begin(),a.start.end());
        const float l=std::min(*lo,a.end),r=std::max(*hi,a.end);
        for(const auto& other:parvis){
            if(&other==&owner)continue;
            const float u=a.x?other.center.x:other.center.z;
            const float v=a.x?other.center.z:other.center.x;
            if(u+other.AxisExtent(a.x)>=l&&u-other.AxisExtent(a.x)<=r&&
               std::abs(v-a.cross)<other.AxisExtent(!a.x)+HalfRoad+1.f)return false;
        }
        return true;
    }
    void Connect(const Parvis& site){
        std::optional<Access> best;float bestLength=std::numeric_limits<float>::max();
        for(bool x:{true,false}){
            const auto& lines=x?xs:zs;
            const float center=x?site.center.x:site.center.z;
            for(float sign:{-1.f,1.f}){
                std::optional<float> target;
                for(float line:lines)if(sign*(line-center)>0.f&&
                    (!target||std::abs(line-center)<std::abs(*target-center)))target=line;
                if(!target)continue;
                Access a{};a.x=x;a.sign=sign;a.cross=x?site.center.z:site.center.x;
                a.end=*target-sign*HalfRoad;
                bool valid=true;
                for(unsigned k=0;k<=AccessSamples;++k){
                    const float cross=a.CrossAt(k);
                    float l=0.f,r=site.AxisExtent(x)+1.f;
                    for(unsigned step=0;step<24;++step){
                        const float m=(l+r)*.5f;
                        if(site.OuterDistance(a.Point(center+sign*m,cross,ground))<=0.f)l=m;else r=m;
                    }
                    // The start lies on the outer curb; both decks have the
                    // same edge elevation. No suspended geometry or bridge.
                    a.start[k]=center+sign*(l+r)*.5f;
                    if(sign*(a.end-a.start[k])<=0.f)valid=false;
                }
                const float length=std::abs(a.end-a.start[AccessSamples/2]);
                if(valid&&length<bestLength&&AccessClear(a,site)){best=a;bestLength=length;}
            }
        }
        if(!best)Fail("Urbanisme: parvis cannot reach kilometre grid");
        accesses.push_back(*best);
    }
public:
    explicit UrbanLayout(BuildingCampus& campus):campus_(campus){
        static_assert(TerritorialCatalog::Side==10000);
        domain=campus.Territory().Domain();
        ground=campus.Territory().Position({0,0},0u).y;
        for(const auto& letter:campus.Letters()){
            const auto& d=letter->Definition();
            Parvis site{};
            site.center=letter->Scene({d.width*.5f,0.f,d.depth*.5f});
            site.center.y=ground;
            site.yaw=letter->PlacementYaw();
            site.hx=Length(Sub(letter->Scene({d.width,0.f,0.f}),letter->Scene({0.f,0.f,0.f})))*.5f;
            site.hz=Length(Sub(letter->Scene({0.f,0.f,d.depth}),letter->Scene({0.f,0.f,0.f})))*.5f;
            parvis.push_back(site);
        }
        xs=Axis(true);zs=Axis(false);
        for(float z:zs)for(float x:xs)lamps.push_back({x+5.f,ground,z+5.f});
        for(const auto& site:parvis)Connect(site);
    }
    UrbanLayout(const UrbanLayout&)=delete;
    UrbanLayout& operator=(const UrbanLayout&)=delete;
    ~UrbanLayout(){if(bound_)campus_.SetUrbanGround(nullptr,nullptr);}
    void BindGround(){
        campus_.SetUrbanGround(this,[](const void* context,XMFLOAT3 p){
            return static_cast<const UrbanLayout*>(context)->GroundHeight(p);
        });
        bound_=true;
    }
    bool Inside(XMFLOAT3 p)const{
        return p.x>=domain.left&&p.x<=domain.right&&p.z>=domain.front&&p.z<=domain.back;
    }
    bool Reserved(XMFLOAT3 p,float radius=0.f)const{
        if(!Inside(p))return false;
        const float dx=AxisDistance(p.x,xs),dz=AxisDistance(p.z,zs);
        if(std::min(dx,dz)<=HalfRoad+radius)return true;
        // The lamp corner is an additional dry, vegetation-free anchor.
        if(dx<=6.5f+radius&&dz<=6.5f+radius){
            const float x=xs.front()+Spacing*std::round((p.x-xs.front())/Spacing)+5.f;
            const float z=zs.front()+Spacing*std::round((p.z-zs.front())/Spacing)+5.f;
            if(std::hypot(p.x-x,p.z-z)<=1.5f+radius)return true;
        }
        for(const auto& site:parvis)if(site.OuterDistance(p)<=radius)return true;
        for(const auto& a:accesses)if(a.Contains(p,radius))return true;
        return false;
    }
    std::optional<float> GroundHeight(XMFLOAT3 p)const{
        auto h=campus_.TerrainSupport(p);
        if(!h)return h;
        const float distance=std::min(AxisDistance(p.x,xs),AxisDistance(p.z,zs));
        if(distance<=HalfRoad)return *h+std::lerp(CrownY,EdgeY,distance/HalfRoad);
        for(const auto& site:parvis){
            if(site.OuterDistance(p)>0.f)continue;
            const float d=site.CurbDistance(p);
            if(d>=0.f)return *h+EdgeY;
            if(d>=-Walk)return *h+EdgeY+(d>=-.185f?.175f:.155f);
        }
        for(const auto& a:accesses)if(a.Contains(p))return *h+EdgeY;
        return h;
    }
};
}
