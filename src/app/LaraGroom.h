#pragma once
#include "SocialGroom.h"
#include "LaraPhysics.h"
#include <cstring>
#include <algorithm>
#include <utility>
namespace OASIS::Social::Review {
struct Groom {
    struct Short {Vec p;unsigned char bone[4],weight[4];};
    struct Patch {Vec a,b,c; double weight,front,rear,end;};
    std::vector<Patch> patches;
    void sampleSkin(const unsigned char* data,const std::vector<uint16_t>& idx){
        auto vertex=[&](unsigned k){
            int16_t v[3];std::memcpy(v,data+9*k,6);
            return Vec(v[0],v[1],v[2])/16000.f;
        };
        // Clip the actual skin triangles against the existing artistic hairline.
        // Keep the authored boundary, but do not discard a whole triangle
        // merely because its centroid lies outside the scalp.
        auto border=[](Vec p){
            float x=std::abs(p.x()),z=p.z();
            return z<-.105f?1.741f+7.f*x*x:
                z<-.075f?1.697f+(.044f+7.f*x*x)*(-.075f-z)/.030f:
                z<.004f?1.697f+.014f*std::sin(39.f*(z+.075f)):
                std::max(1.596f,1.697f-2.65f*(z-.004f));
        };
        auto clip=[](std::vector<Vec> poly,auto field){
            std::vector<Vec> result;
            if(poly.empty())return result;
            Vec a=poly.back();float da=field(a);
            for(Vec b:poly){
                float db=field(b);
                if((da>=0)!=(db>=0))result.push_back(a.lerp(b,da/(da-db)));
                if(db>=0)result.push_back(b);
                a=b;da=db;
            }
            return result;
        };
        for(size_t k=0;k+2<idx.size();k+=3){
            std::vector<Vec> poly={vertex(idx[k]),vertex(idx[k+1]),vertex(idx[k+2])};
            poly=clip(std::move(poly),[](Vec p){return p.y()-1.59f;});
            poly=clip(std::move(poly),[](Vec p){return .093f-std::abs(p.x());});
            poly=clip(std::move(poly),[&](Vec p){return p.y()-border(p);});
            poly=clip(std::move(poly),[](Vec p){
                return std::max({.076f-std::abs(p.x()),p.y()-1.715f,p.z()-.008f});
            });
            for(size_t j=1;j+1<poly.size();++j){
                Vec a=poly[0],b=poly[j],c=poly[j+1];
                Vec p=(a+b+c)/3.f;
                float x=std::abs(p.x()),z=p.z(),y=p.y();
                float temple=std::clamp((x-.045f)*30.f,0.f,1.f)*std::clamp((1.77f-y)*20.f,0.f,1.f);
                float crown=std::clamp((y-1.741f)/(1.806f-1.741f),0.f,1.f);
                float rear=std::clamp(z/.048f,0.f,1.f)*(1-crown);
                // The frontal boundary must not be thinned by the old edge fade.
                float edge=z<-.075f?1.f:std::clamp((y-border(p))*85.f,.12f,1.f);
                double w=(1.f+crown*crown)*(1.f-.32f*rear)*(b-a).cross(c-a).length()*(1-.32f*temple)*edge;
                double front=z<-.075f?w*(.32f*temple)/(1.f-.32f*temple):0.;
                if(w>0)patches.push_back({a,b,c,w,front,w*rear,0.});
            }
        }
    }
    std::vector<Short> eyebrows,pits;
    std::vector<SocialGroom::Point> out;
    Vec last{0,0,0};
    unsigned style=6; // high, low, single, double, short, medium, long, extra long
    bool fresh=true;
    void reset(){
        fresh=true;patches.clear();eyebrows.clear();pits.clear();out.clear();
        std::lock_guard lock(SocialGroom::mutex);SocialGroom::packet.clear();SocialGroom::active.store(false);
    }
    bool read(unsigned rgb,unsigned n,const unsigned char* data,const unsigned char* weights){
        auto vertex=[&](unsigned k){
            int16_t v[3];std::memcpy(v,data+9*k,6);
            return Vec(v[0],v[1],v[2])*(metric/16000.f);
        };
        auto center=[&](unsigned k){return (vertex(k)+vertex(k+1)+vertex(k+2))/3.f;};
        if(rgb==0x502c1a&&(n==2250||n==3540)){
            auto& a=n==2250?eyebrows:pits;
            for(unsigned k=0;k<n;k+=3){
                Short b{};b.p=center(k);
                std::memcpy(b.bone,weights+8*k,4);std::memcpy(b.weight,weights+8*k+4,4);
                a.push_back(b);
            }
            return true;
        }
        // Discard accessories bound to the retired braid chain, including ties.
        bool onBraid=n!=0;
        for(unsigned k=0;k<n&&onBraid;k++){
            const auto* w=weights+8*k;
            unsigned braidWeight=0;
            for(int j=0;j<4;j++)if(w[j]>=16&&w[j]<=20)braidWeight+=w[4+j];
            onBraid=braidWeight>0;
        }
        if(onBraid)return true;
        if(n==34428||n==14478)return true;
        return (rgb==0x44271c&&(n==54388||n==1216))||(rgb==0x74432c&&n==8736)||(rgb==0x301911&&n==5040);
    }
    void build(){
        using namespace SocialGroom;
        if(patches.empty()||eyebrows.size()!=brows*5||pits.size()!=axilla*5)
            throw AssetImportError("Lara groom source count mismatch");
        double wanted=0,available=0,total=0;
        for(const auto& p:patches){wanted+=p.front;available+=p.rear;}
        const double transfer=std::min(wanted,available);
        for(auto& p:patches){
            p.end=p.weight;
            if(transfer>0)p.end+=transfer*(p.front/wanted-p.rear/available);
            total+=p.end;p.end=total;
        }
        unsigned seed=23461;
        auto randf=[&](){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f-.5f;};
        out.resize(nodes);
        // Preserve the exact stratified roots and the two LSS resolutions.
        for(unsigned i=0;i<scalp;i++){
            unsigned stratum=i<scalp-fineFibres?5*(i/4)+i%4:5*(i-(scalp-fineFibres))+4;
            double key=(stratum+.5+.999*randf())*patches.back().end/scalp;
            auto& t=*std::lower_bound(patches.begin(),patches.end(),key,[](const Patch& p,double v){return p.end<v;});
            float u=std::sqrt(randf()+.5f);
            Vec local=(t.a.lerp(t.b.lerp(t.c,randf()+.5f),u)-Vec(0,1.688f,-.048f))*metric;
            out[i]={local.x(),local.y(),local.z(),0};
        }
        for(unsigned i=0;i<scalp;i++)
            out[i].r=.32f+.105f*randf()+.55f*(out[i].y/metric+1.688f-1.70f);
    }
    void update(Vec root,const Tr* delta,float dt,const Grip* hands,bool ears,float lift){
        using namespace SocialGroom;
        if(out.empty())return;
        const Vec head=delta[3]*(root+metric*Vec(0,1.688f,-.048f));
        bool snap=fresh||(head-last).length2()>.0625f;
        if(dt<=0&&!fresh)return;
        last=head;fresh=false;
        const Tr frame=delta[3]*at(root+metric*Vec(0,1.688f,-.048f));
        const Tr inverse=frame.inverse();
        auto store=[&](unsigned i,Vec p,float r){
            Vec local=inverse*p;out[i]={local.x(),local.y(),local.z(),r};
        };
        unsigned idx=scalp;
        const Vec shoulderL=delta[7]*(root+anchors[0][7]),shoulderR=delta[13]*(root+anchors[0][13]);
        const Vec elbowL=delta[8]*(root+anchors[0][8]),elbowR=delta[14]*(root+anchors[0][14]);
        const Vec neck=delta[1]*(root+metric*Vec(0,1.48f,-.035f));
        const Vec back=delta[1]*(root+metric*Vec(0,1.30f,-.023f));
        for(auto list:{&eyebrows,&pits})for(auto& s:*list){
            Vec p(0,0,0);float total=0;
            for(int j=0;j<4;j++)if(s.weight[j]){
                p+=delta[s.bone[j]]*(root+s.p)*s.weight[j];total+=s.weight[j];
            }
            store(idx++,p/std::max(1.f,total),list==&eyebrows?.000095f:.000057f);
        }
        std::lock_guard lock(SocialGroom::mutex);
        const Vec centers[]={neck,back,shoulderL,shoulderR,elbowL,elbowR,hands[0].p,hands[1].p};
        for(int i=0;i<8;i++){
            Vec p=inverse*(centers[i]-Vec(0,i>=6?lift:0.f,0));
            contacts[i]={p.x(),p.y(),p.z(),0};
        }
        if(catBand!=ears){catBand=ears;snap=true;}
        bodyScale=metric;simulationStep=std::clamp(dt,.001f,1.f/30.f);
        styleIndex=style;++revision;
        if(snap)++resetRevision;
        for(int r=0;r<3;r++){
            for(int c=0;c<3;c++)SocialGroom::headFrame[4*r+c]=frame.getBasis()[r][c];
            SocialGroom::headFrame[4*r+3]=frame.getOrigin()[r]+(r==1?lift:0.f);
        }
        SocialGroom::packet=out;SocialGroom::active.store(true,std::memory_order_release);
    }
};
inline Groom groom;
}
