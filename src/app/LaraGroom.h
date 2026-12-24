#pragma once
#include "SocialGroom.h"
#include "LaraPhysics.h"
#include <cstring>
#include <execution>
#include <numeric>
namespace OASIS::Social::Review {
struct Groom {
    struct Short {Vec p;unsigned char bone[4],weight[4];};
    struct Node {Vec rest,now,old;};
    struct Patch {Vec a,b,c; double end;};
    std::vector<Patch> patches;
    std::vector<float> spacing;
    std::vector<unsigned> guideIDs;
    void sampleSkin(const unsigned char* data,const std::vector<uint16_t>& idx){
        auto vertex=[&](unsigned k){
            int16_t v[3];std::memcpy(v,data+9*k,6);
            return Vec(v[0],v[1],v[2])/16000.f;
        };
        for(size_t k=0;k+2<idx.size();k+=3){
            Vec a=vertex(idx[k]),b=vertex(idx[k+1]),c=vertex(idx[k+2]);
            Vec p=(a+b+c)/3.f;
            float x=std::abs(p.x()),z=p.z(),y=p.y();
            if(y<1.59f||x>.093f)continue;
            // Forehead, temporal recess, arch over pinna and nape, in asset space.
            float border=z<-.105f?1.741f+7.f*x*x:
                z<-.075f?1.697f+(.044f+7.f*x*x)*(-.075f-z)/.030f:
                z<.004f?1.697f+.014f*std::sin(39.f*(z+.075f)):
                std::max(1.596f,1.697f-2.65f*(z-.004f));
            if(y<border|| (x>.076f&&y<1.715f&&z<.008f))continue;
            float temple=std::clamp((x-.045f)*30.f,0.f,1.f)*std::clamp((1.77f-y)*20.f,0.f,1.f);
            double w=(b-a).cross(c-a).length()*(1-.32f*temple)*std::clamp((y-border)*85.f,.12f,1.f);
            if(w>0)patches.push_back({a,b,c,w+(patches.empty()?0.:patches.back().end)});
        }
    }
    std::vector<Node> points;
    std::vector<Short> eyebrows,pits;
    std::vector<SocialGroom::Point> out;
    Vec last{0,0,0};
    float previousStep=0;
    unsigned style=6; // high, low, single, double, short, medium, long, extra long
    bool fresh=true;
    void reset(){
        fresh=true;patches.clear();spacing.clear();eyebrows.clear();pits.clear();points.clear();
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
        unsigned seed=23461;
        auto randf=[&](){seed=1664525u*seed+1013904223u;return float(seed>>8)/16777216.f-.5f;};
        auto put=[&](Vec v){points.push_back({v,v,v});};
        // One stratified surface sample per hair. Spatial partitioning only assigns dynamics.
        std::vector<Vec> roots;
        roots.reserve(scalp);
        for(unsigned i=0;i<scalp;i++){
            unsigned stratum=i<scalp-fineFibres?5*(i/4)+i%4:5*(i-(scalp-fineFibres))+4;
            double key=(stratum+.5+.999*randf())*patches.back().end/scalp;
            auto& t=*std::lower_bound(patches.begin(),patches.end(),key,[](const Patch& p,double v){return p.end<v;});
            float u=std::sqrt(randf()+.5f);
            roots.push_back(t.a.lerp(t.b.lerp(t.c,randf()+.5f),u)*metric);
        }
        struct Cell {unsigned first,count;};
        std::vector<Cell> cells;
        auto split=[&](auto& self,unsigned a,unsigned b)->void{

            Vec lo=roots[a],hi=lo;
            for(unsigned k=a+1;k<b;k++){lo.setMin(roots[k]);hi.setMax(roots[k]);}
            int ax=(hi-lo).maxAxis();
            // Subdivide until the cell fits within a 5 mm scalp span per axis.
            // A cell may contain a single follicle. No fixed guide quota.
            if(b-a==1||hi[ax]-lo[ax]<=.005f){cells.push_back({a,b-a});return;}
            unsigned m=a+(b-a)/2;
            std::nth_element(roots.begin()+a,roots.begin()+m,roots.begin()+b,[ax](const Vec& x,const Vec& y){return x[ax]<y[ax];});
            self(self,a,m);self(self,m,b);
        };
        split(split,0,scalp-fineFibres);
        unsigned coarse=unsigned(cells.size());
        split(split,scalp-fineFibres,scalp);
        std::lock_guard guard(SocialGroom::mutex);
        guides=unsigned(cells.size());longGuides=guides-coarse;
        guideIDs.resize(guides);
        std::iota(guideIDs.begin(),guideIDs.end(),0u);
        guidePoints=coarse*17+longGuides*41;
        nodes=guidePoints+5*(brows+axilla);
        out.resize(nodes+scalp);
        for(unsigned i=0;i<guides;i++){
            unsigned first=cells[i].first,followers=cells[i].count;
            Vec mean(0,0,0);
            for(unsigned j=0;j<followers;j++)mean+=roots[first+j];
            mean/=float(followers);
            Vec base=roots[first];
            for(unsigned j=0;j<followers;j++){
                Vec v=roots[first+j];
                if((v-mean).length2()<(base-mean).length2())base=v;
                Vec local=v-metric*Vec(0,1.688f,-.048f);
                out[nodes+first+j]={local.x(),local.y(),local.z(),float(points.size())};
            }
            base/=metric;
            unsigned n=i<guides-longGuides?16:40;
            float ds=(.32f+.105f*randf()+.55f*(base.y()-1.70f))/n;
            spacing.push_back(ds);
            for(unsigned j=0;j<=n;j++)put(base*metric-Vec(0,j*ds,0));
        }
        if(points.size()!=guidePoints)throw AssetImportError("Hair guide topology mismatch");

    }
    void update(Vec root,const Tr* delta,float dt,const Grip* hands){
        using namespace SocialGroom;
        if(points.empty())return;
        const Vec head=delta[3]*(root+metric*Vec(0,1.688f,-.048f));
        bool snap=fresh||(head-last).length2()>.0625f;
        if(dt<=0&&!fresh)return;
        last=head;fresh=false;
        const Tr frame=delta[3]*at(root+metric*Vec(0,1.688f,-.048f));
        const Tr inverse=frame.inverse();
        auto store=[&](unsigned i,Vec p,float r){
            Vec local=inverse*p;out[i]={local.x(),local.y(),local.z(),r};
        };
        unsigned idx=guidePoints;

        auto project=[](Vec& p,Vec c,float r){
            Vec v=p-c;float d=v.length2();
            if(d<r*r&&d>1.e-12f)p=c+v*(r/std::sqrt(d));
        };
        const Vec shoulderL=delta[7]*(root+anchors[0][7]),shoulderR=delta[13]*(root+anchors[0][13]);
        const Vec elbowL=delta[8]*(root+anchors[0][8]),elbowR=delta[14]*(root+anchors[0][14]);
        const Vec neck=delta[1]*(root+metric*Vec(0,1.48f,-.035f));
        const Vec back=delta[1]*(root+metric*Vec(0,1.30f,-.023f));
        auto capsule=[&](Vec& p,Vec a,Vec b,float radius){
            const Vec d=b-a;
            Vec c=a+d*std::clamp((p-a).dot(d)/std::max(1.e-8f,d.length2()),0.f,1.f);
            if((p-c).length2()<1.e-12f)p=c+Vec(0,0,radius);
            else project(p,c,radius);
        };
        auto contact=[&](Vec& x,float pad){
            capsule(x,neck,back,.092f+pad);
            capsule(x,neck,shoulderL,.065f+pad);
            capsule(x,neck,shoulderR,.065f+pad);
            capsule(x,shoulderL,elbowL,.059f+pad);
            capsule(x,shoulderR,elbowR,.059f+pad);
            capsule(x,neck,head,.051f+pad);

            project(x,hands[0].p,.047f+pad);
            project(x,hands[1].p,.047f+pad);
        };
        // Only roots are kinematic. Seed a downhill path along the head on resets.
        const float h=std::clamp(dt,.001f,1.f/30.f);
        const float damp=std::exp(-6.f*h)*(previousStep>0?h/previousStep:1.f);
        previousStep=h;
        const Vec radii=metric*Vec(.089f,.119f,.108f);
        // Each work item exclusively owns its contiguous range of guide points.
        std::for_each(std::execution::par,guideIDs.begin(),guideIDs.end(),[&](unsigned i){
            unsigned cursor=i*17+24*(i>guides-longGuides?i-(guides-longGuides):0);
            unsigned len=i<guides-longGuides?16:40;
            constexpr float scales[]={1.55f,1.55f,1.55f,1.55f,.48f,.75f,1.f,1.66f};
            float ds=spacing[i]*scales[style];
            Vec prev=delta[3]*(root+points[cursor].rest);
            Vec start=(inverse*prev)/radii;
            float side=style==3?(start.x()<0?-1.f:1.f):0.f;
            Vec knot(side*.52f,style==0?.59f:-.61f,1.f);
            Vec unit=start.normalized(),end=knot.normalized();
            float angle=std::acos(std::clamp(unit.dot(end),-1.f,1.f));
            Vec tangent=end-unit*unit.dot(end);
            if(tangent.length2()<1.e-8f)tangent=unit.cross(Vec(1,0,0));
            tangent.normalize();
            unsigned tied=style<4?unsigned(.48f*len):0;
            if(tied)ds=.32f/(len-tied);
            points[cursor].old=points[cursor].now=prev;
            store(cursor++,prev,.000047f);
            float layer=.002f+.009f*float((i*73)%101)/100.f;
            for(unsigned j=1;j<=len;j++,cursor++){
                Node& p=points[cursor];
                if(j<=tied){
                    float u=float(j)/tied;
                    Vec arc=unit*std::cos(angle*u)+tangent*std::sin(angle*u);
                    Vec cap=arc*(1.04f+.055f*u)*radii;
                    cap+=Vec(.008f*start.x(),.006f*start.y(),0)*u;
                    prev=p.old=p.now=frame*cap;
                    store(cursor,prev,.000047f);
                    continue;
                }
                Vec v=snap?Vec(0,0,0):(p.now-p.old)*damp;
                if(v.length2()>16*h*h)v=v.normalized()*(4*h);
                Vec pred=p.now+v+Vec(0,-9.81f*h*h,0);
                Vec d=pred-prev;
                if(snap){
                    Vec q=(inverse*prev)/radii;
                    d=Vec(0,-1,0);
                    if(q.length2()<1.35f&&q.length2()>1.e-8f){
                        Vec normal=frame.getBasis()*(q/radii).normalized();
                        d-=normal*std::min(0.f,d.dot(normal));
                    }
                }
                if(!tied&&j*ds<.11f&&start.y()>.52f){
                    // Growth at the crown breaks radial symmetry before gravity takes over.
                    float fade=(1-j*ds/.11f)*std::min(1.f,(start.y()-.52f)*3.f);
                    Vec flow=frame.getBasis()*Vec(.26f-start.z(),0,.84f+start.x());
                    d+=flow*(fade*(snap?.92f:ds*std::min(1.f,6*h)));
                }
                Vec x=prev+(d.length2()>1.e-12f?d.normalized():Vec(0,-1,0))*ds;
                float pad=layer*std::min(1.f,j*ds*25.f);
                Vec q=(inverse*x)/radii;
                float limit=1.f+pad/.10f;
                if(q.length2()<limit*limit&&q.length2()>1.e-10f)x=frame*(q.normalized()*limit*radii);
                // Facial envelope protects the brow and nose during forward swings.
                if(q.z()<-.48f&&q.y()<.47f){
                    Vec face=frame*(metric*Vec(0,-.039f,-.060f));
                    project(x,face,.058f+pad);
                    project(x,frame*(metric*Vec(0,-.046f,-.119f)),.018f+pad);
                }
                contact(x,pad);
                // Dissipate projection impulses instead of launching the next link.
                p.old=snap?x:p.now+(x-pred)*.85f;
                p.now=prev=x;
                store(cursor,x,.000047f);
            }
        });
        if(style==2||style==3){
            // Resample the moving tails on a common arc before weaving three bundles.
            Vec axis[2][22];unsigned counts[2]{};
            for(auto& a:axis)for(auto& p:a)p.setZero();
            for(int pass=0;pass<2;pass++){
                unsigned first=0;
                for(unsigned i=0;i<guides;i++){
                    unsigned n=i<guides-longGuides?16:40,t=unsigned(.48f*n);
                    unsigned b=style==3&&points[first].rest.x()>0?1:0;
                    if(!pass){
                        counts[b]++;
                        for(int j=0;j<=21;j++){
                            float u=j*(n-t)/21.f;unsigned k=unsigned(u);
                            auto* a=&points[first+t];
                            axis[b][j]+=a[k].now.lerp(a[std::min(k+1,n-t)].now,u-k);
                        }
                    }else for(unsigned j=t+1;j<=n;j++){
                        float u=float(j-t)/(n-t),v=21*u;
                        unsigned k=std::min(20u,unsigned(v));
                        Vec c=axis[b][k].lerp(axis[b][k+1],v-k)/float(counts[b]);
                        float angle=15.f*u+2.094395f*(i%3);
                        Vec offset(.009f*std::sin(angle),0,.005f*std::sin(2*angle));
                        offset+=Vec(.035f*points[first].rest.x(),0,.03f*(points[first].rest.z()+.04f));
                        Vec x=c+frame.getBasis()*offset*(1-.55f*u);
                        contact(x,.005f);
                        auto& p=points[first+j];p.old+=x-p.now;p.now=x;
                        store(first+j,x,.000047f);
                    }
                    first+=n+1;
                }
            }
        }
        for(auto list:{&eyebrows,&pits})for(auto& s:*list){
            Vec p(0,0,0);float total=0;
            for(int j=0;j<4;j++)if(s.weight[j]){
                p+=delta[s.bone[j]]*(root+s.p)*s.weight[j];total+=s.weight[j];
            }
            store(idx++,p/std::max(1.f,total),list==&eyebrows?.000095f:.000057f);
        }
        std::lock_guard lock(SocialGroom::mutex);
        for(int r=0;r<3;r++){
            for(int c=0;c<3;c++)SocialGroom::headFrame[4*r+c]=frame.getBasis()[r][c];
            SocialGroom::headFrame[4*r+3]=frame.getOrigin()[r];
        }
        SocialGroom::packet=out;SocialGroom::active.store(true,std::memory_order_release);
    }
};
inline Groom groom;
}
