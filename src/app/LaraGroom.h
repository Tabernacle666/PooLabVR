#pragma once
#include "SocialGroom.h"
#include "LaraPhysics.h"
#include <cstring>
#include <algorithm>
#include <utility>
#include <thread>
#include <atomic>
#include <map>
#include <cstdio>
namespace OASIS::Social::Review {
struct Groom {
    struct Short {Vec p;unsigned char bone[4],weight[4];};
    struct Patch {Vec a,b,c; double weight,front,rear,end;};
    std::vector<Patch> patches;
    struct AnatomyVertex { Vec p; unsigned char bone[4],weight[4]; };
    struct AnatomyTriangle { AnatomyVertex v[3]; };
    std::vector<AnatomyTriangle> anatomy;
    void captureAnatomy(const unsigned char* data,const unsigned char* weights,const std::vector<uint16_t>& idx){
        for(size_t k=0;k+2<idx.size();k+=3){
            AnatomyTriangle t{};
            for(unsigned j=0;j<3;j++){
                unsigned i=idx[k+j];int16_t p[3];std::memcpy(p,data+9*i,6);
                t.v[j].p=metric*Vec(p[0],p[1],p[2])/16000.f;
                std::memcpy(t.v[j].bone,weights+8*i,4);
                std::memcpy(t.v[j].weight,weights+8*i+4,4);
            }
            anatomy.push_back(t);
        }
    }
    // Rest-pose anatomical bounds per rigid region, derived from actual skin.
    // These are broad-phase bounds only, never the collision surface.
    struct AnatomyBounds {
        Vec lo{0,0,0},hi{0,0,0};
        bool valid=false;
        void include(const Vec& p){
            if(!valid){lo=hi=p;valid=true;}
            else {lo.setMin(p);hi.setMax(p);}
        }
    };
    std::array<AnatomyBounds,countBones> anatomyBounds{};
    void buildAnatomy(){
        anatomyBounds={};
        for(const auto& t:anatomy){
            for(const auto& v:t.v){
                for(unsigned j=0;j<4;j++){
                    if(v.weight[j]&&v.bone[j]<countBones){
                        auto& bounds=anatomyBounds[v.bone[j]];
                        // Include the entire incident triangle for conservative bounds.
                        for(const auto& p:t.v)bounds.include(p.p);
                    }
                }
            }
        }
    }
    // Conservative triangle BVH for exact nearest-surface queries.
    struct AnatomyNode { AnatomyBounds bounds; size_t begin=0,end=0,left=0,right=0; uint32_t regions=0; };
    std::vector<size_t> anatomyOrder;
    std::vector<AnatomyNode> anatomyTree;
    size_t buildAnatomyNode(size_t begin,size_t end){
        size_t id=anatomyTree.size();anatomyTree.emplace_back();
        AnatomyBounds bounds;
        for(size_t i=begin;i<end;i++)for(const auto& v:anatomy[anatomyOrder[i]].v){
            bounds.include(v.p);
            for(unsigned j=0;j<4;j++)if(v.weight[j]&&v.bone[j]<countBones)
                anatomyTree[id].regions|=uint32_t(1)<<v.bone[j];
        }
        anatomyTree[id].bounds=bounds;anatomyTree[id].begin=begin;anatomyTree[id].end=end;
        if(end-begin<=1)return id;
        Vec extent=bounds.hi-bounds.lo;
        int axis=extent.maxAxis();size_t mid=begin+(end-begin)/2;
        auto center=[&](size_t i){const auto& t=anatomy[i];return t.v[0].p[axis]+t.v[1].p[axis]+t.v[2].p[axis];};
        std::nth_element(anatomyOrder.begin()+begin,anatomyOrder.begin()+mid,anatomyOrder.begin()+end,
            [&](size_t a,size_t b){return center(a)<center(b);});
        size_t left=buildAnatomyNode(begin,mid),right=buildAnatomyNode(mid,end);
        anatomyTree[id].left=left;anatomyTree[id].right=right;
        return id;
    }
    void buildAnatomyTree(){
        anatomyTree.clear();anatomyOrder.resize(anatomy.size());
        for(size_t i=0;i<anatomy.size();i++)anatomyOrder[i]=i;
        if(!anatomy.empty())buildAnatomyNode(0,anatomy.size());
    }
    static float anatomyBoxDistance2(const AnatomyBounds& b,const Vec& p){
        Vec q(0,0,0);
        for(int i=0;i<3;i++)q[i]=std::max({b.lo[i]-p[i],p[i]-b.hi[i],0.f});
        return q.length2();
    }
    static Vec deformAnatomy(const AnatomyVertex& v,Vec root,const Tr* delta){
        Vec p(0,0,0);float sum=0;
        for(unsigned j=0;j<4;j++)if(v.weight[j]){
            p+=(delta[v.bone[j]]*(root+v.p))*v.weight[j];
            sum+=v.weight[j];
        }
        return sum>0?p/sum:root+v.p;
    }
    // Exact closest point on an anatomical triangle, including edges and vertices.
    static Vec closestAnatomyPoint(const Vec& p,const Vec& a,const Vec& b,const Vec& c){
        const Vec ab=b-a,ac=c-a,ap=p-a;
        const float d1=ab.dot(ap),d2=ac.dot(ap);
        if(d1<=0&&d2<=0)return a;
        const Vec bp=p-b;
        const float d3=ab.dot(bp),d4=ac.dot(bp);
        if(d3>=0&&d4<=d3)return b;
        const float vc=d1*d4-d3*d2;
        if(vc<=0&&d1>=0&&d3<=0)return a+ab*(d1/(d1-d3));
        const Vec cp=p-c;
        const float d5=ab.dot(cp),d6=ac.dot(cp);
        if(d6>=0&&d5<=d6)return c;
        const float vb=d5*d2-d1*d6;
        if(vb<=0&&d2>=0&&d6<=0)return a+ac*(d2/(d2-d6));
        const float va=d3*d6-d5*d4;
        if(va<=0&&d4-d3>=0&&d5-d6>=0)
            return b+(c-b)*((d4-d3)/((d4-d3)+(d5-d6)));
        const float sum=va+vb+vc;
        if(sum==0)return a;
        return a+ab*(vb/sum)+ac*(vc/sum);
    }
    struct AnatomySurface {
        Vec point{0,0,0},normal{0,0,0};
        float distance2=0;
        bool valid=false;
    };
    // Reference query for offline field construction; not called per strand.
    AnatomySurface nearestAnatomy(const Vec& p,int region=-1) const {
        AnatomySurface result;
        auto visitTriangle=[&](const AnatomyTriangle& t){
            if(region>=0){
                bool incident=false;
                for(const auto& v:t.v)for(unsigned j=0;j<4;j++)
                    incident|=v.weight[j]&&v.bone[j]==region;
                if(!incident)return;
            }
            const Vec& a=t.v[0].p;const Vec& b=t.v[1].p;const Vec& c=t.v[2].p;
            Vec n=(b-a).cross(c-a);
            if(n.length2()==0)return;
            Vec q=closestAnatomyPoint(p,a,b,c);
            float d=(p-q).length2();
            if(!result.valid||d<result.distance2){
                result.point=q;result.normal=n.normalized();result.distance2=d;result.valid=true;
            }
        };
        auto visit=[&](auto&& self,size_t id)->void{
            const auto& n=anatomyTree[id];
            if(region>=0&&!(n.regions&(uint32_t(1)<<region)))return;
            if(result.valid&&anatomyBoxDistance2(n.bounds,p)>=result.distance2)return;
            if(n.end-n.begin<=1){visitTriangle(anatomy[anatomyOrder[n.begin]]);return;}
            size_t a=n.left,b=n.right;
            if(anatomyBoxDistance2(anatomyTree[a].bounds,p)>anatomyBoxDistance2(anatomyTree[b].bounds,p))std::swap(a,b);
            self(self,a);self(self,b);
        };
        if(!anatomyTree.empty())visit(visit,0);
        if(region==3)for(const auto& t:cranialCaps){
            const Vec& a=t.v[0].p;const Vec& b=t.v[1].p;const Vec& c=t.v[2].p;
            Vec n=(b-a).cross(c-a);
            if(n.length2()==0)continue;
            Vec q=closestAnatomyPoint(p,a,b,c);
            float d=(p-q).length2();
            if(!result.valid||d<result.distance2){
                result.point=q;result.normal=n.normalized();result.distance2=d;result.valid=true;
            }
        }
        return result;
    }
    // Mesh-derived distance samples in bind space. Resolution is supplied by
    // the consumer's geometric error requirement, not a fixed voxel count.
    // Determine interior against the complete captured surface, not the
    // open subset assigned to an individual articulation.
    // Parity along +X, using half-open projected triangle edges to count
    // shared edges once. BVH rejects nodes outside the ray.
    // Close the rigid head subset independently of the rest of the body.
    std::vector<AnatomyTriangle> cranialCaps;
    void closeCranialSurface(){
        cranialCaps.clear();
        using Key=std::array<float,3>;
        using Edge=std::pair<Key,Key>;
        std::map<Edge,unsigned> edges;
        auto key=[](const Vec& p){return Key{p.x(),p.y(),p.z()};};
        for(const auto& t:anatomy){
            bool head=false;
            for(const auto& v:t.v)for(unsigned j=0;j<4;j++)
                head|=v.weight[j]&&v.bone[j]==3;
            if(!head)continue;
            for(unsigned j=0;j<3;j++){
                Key a=key(t.v[j].p),b=key(t.v[(j+1)%3].p);
                if(a==b)continue;
                if(b<a)std::swap(a,b);
                ++edges[{a,b}];
            }
        }
        std::multimap<Key,Key> boundary;
        for(const auto& e:edges)if(e.second%2){
            boundary.emplace(e.first.first,e.first.second);
            boundary.emplace(e.first.second,e.first.first);
        }
        auto vec=[](const Key& k){return Vec(k[0],k[1],k[2]);};
        while(!boundary.empty()){
            Key first=boundary.begin()->first,current=first;
            std::vector<Key> loop;
            do{
                auto it=boundary.find(current);
                if(it==boundary.end())throw AssetImportError("Lara cranial boundary is not closed");
                Key next=it->second;
                boundary.erase(it);
                auto range=boundary.equal_range(next);
                auto reverse=range.first;
                while(reverse!=range.second&&reverse->second!=current)++reverse;
                if(reverse==range.second)throw AssetImportError("Lara cranial boundary edge mismatch");
                boundary.erase(reverse);
                loop.push_back(current);
                current=next;
            }while(current!=first);
            if(loop.size()<3)continue;
            Vec center(0,0,0);
            for(const auto& k:loop)center+=vec(k);
            center=center/float(loop.size());
            for(size_t j=0;j<loop.size();j++){
                AnatomyTriangle t{};
                t.v[0].p=vec(loop[j]);t.v[1].p=vec(loop[(j+1)%loop.size()]);t.v[2].p=center;
                cranialCaps.push_back(t);
            }
        }
    }
    bool anatomyInside(const Vec& p,bool cranial=false) const {
        bool inside=false;
        auto edge=[](const Vec& a,const Vec& b,const Vec& q){
            return double(b.y()-a.y())*(q.z()-a.z())-double(b.z()-a.z())*(q.y()-a.y());
        };
        auto inclusive=[](const Vec& a,const Vec& b){
            return b.z()>a.z()||(b.z()==a.z()&&b.y()<a.y());
        };
        auto crossing=[&](const AnatomyTriangle& t){
            Vec a=t.v[0].p,b=t.v[1].p,c=t.v[2].p;
            double area=edge(a,b,c);
            if(area==0)return;
            if(area<0){std::swap(b,c);area=-area;}
            double u=edge(b,c,p),v=edge(c,a,p),w=edge(a,b,p);
            if(u<0||v<0||w<0)return;
            if((u==0&&!inclusive(b,c))||(v==0&&!inclusive(c,a))||(w==0&&!inclusive(a,b)))return;
            if(u*a.x()+v*b.x()+w*c.x()>area*p.x())inside=!inside;
        };
        auto visit=[&](auto&& self,size_t id)->void{
            const auto& n=anatomyTree[id];const auto& box=n.bounds;
            if(cranial&&!(n.regions&(uint32_t(1)<<3)))return;
            if(p.x()>=box.hi.x()||p.y()<box.lo.y()||p.y()>box.hi.y()||
               p.z()<box.lo.z()||p.z()>box.hi.z())return;
            if(n.end-n.begin>1){self(self,n.left);self(self,n.right);return;}
            const auto& t=anatomy[anatomyOrder[n.begin]];
            if(cranial){
                bool incident=false;
                for(const auto& v:t.v)for(unsigned j=0;j<4;j++)
                    incident|=v.weight[j]&&v.bone[j]==3;
                if(!incident)return;
            }
            crossing(t);
        };
        if(!anatomyTree.empty())visit(visit,0);
        if(cranial)for(const auto& t:cranialCaps)crossing(t);
        return inside;
    }
    struct AnatomyField {
        Vec origin{0,0,0};
        float spacing=0;
        std::array<unsigned,3> size{};
        std::vector<float> distance;
    };
    AnatomyField makeAnatomyField(float spacing,int region=-1) const {
        AnatomyField field;
        if(!(spacing>0)||anatomy.empty())return field;
        AnatomyBounds bounds;
        if(region>=0){
            if(region>=countBones||!anatomyBounds[region].valid)return field;
            bounds=anatomyBounds[region];
        }else for(const auto& t:anatomy)for(const auto& v:t.v)bounds.include(v.p);
        field.spacing=spacing;
        field.origin=bounds.lo-Vec(spacing,spacing,spacing);
        for(unsigned axis=0;axis<3;axis++)
            field.size[axis]=unsigned(std::ceil((bounds.hi[axis]-field.origin[axis])/spacing))+2;
        const size_t count=size_t(field.size[0])*field.size[1]*field.size[2];
        field.distance.resize(count);
        std::atomic<unsigned> next{0};
        auto sample=[&](){
            for(;;){
                unsigned z=next.fetch_add(1,std::memory_order_relaxed);
                if(z>=field.size[2])break;
            for(unsigned y=0;y<field.size[1];y++)
                for(unsigned x=0;x<field.size[0];x++){
                    Vec p=field.origin+spacing*Vec(float(x),float(y),float(z));
                    auto hit=nearestAnatomy(p,region);
                    float d=hit.valid?std::sqrt(hit.distance2):0.f;
                    // Local oriented distance; closed-surface sign validation
                    // is required before this field is used for collision.
                    if(hit.valid&&anatomyInside(p,region==3))d=-d;
                    field.distance[(size_t(z)*field.size[1]+y)*field.size[0]+x]=d;
                }
            }
        };
        const unsigned workers=std::min(field.size[2],std::max(1u,std::thread::hardware_concurrency()));
        std::vector<std::thread> jobs;
        jobs.reserve(workers-1);
        try{
            for(unsigned i=1;i<workers;i++)jobs.emplace_back(sample);
        }catch(...){
            for(auto& job:jobs)job.join();
            throw;
        }
        sample();
        for(auto& job:jobs)job.join();
        return field;
    }
    // Explicit preparation entry point; caller supplies the approved resolution.
    float anatomySpacing() const {
        // Use the head mesh's area-weighted characteristic edge length.
        double area=0,weighted=0;
        for(const auto& t:anatomy){
            bool head=false;
            for(const auto& v:t.v)for(unsigned j=0;j<4;j++)head|=v.weight[j]&&v.bone[j]==3;
            if(!head)continue;
            Vec a=t.v[1].p-t.v[0].p,b=t.v[2].p-t.v[0].p;
            double w=a.cross(b).length();
            area+=w;weighted+=w*(a.length()+b.length()+(a-b).length())/3;
        }
        return area>0?float(weighted/area):0.f;
    }
    // Exact dense transport footprint, before allocating or sampling.
    size_t anatomySampleCount(float spacing) const {
        if(!(spacing>0))return 0;
        size_t total=0;
        for(const auto& bounds:anatomyBounds){
            if(!bounds.valid)continue;
            size_t count=1;
            for(int axis=0;axis<3;axis++){
                size_t n=size_t(std::ceil((bounds.hi[axis]-bounds.lo[axis]+spacing)/spacing))+2;
                if(n>SIZE_MAX/count)throw AssetImportError("Lara anatomy field size overflow");
                count*=n;
            }
            if(count>SIZE_MAX-total)throw AssetImportError("Lara anatomy field total overflow");
            total+=count;
        }
        return total;
    }
    void prepareAnatomyTransport(float spacing){
        std::vector<SocialGroom::AnatomyRegion> regions(countBones);
        std::vector<float> samples;
        if(!(spacing>0))throw AssetImportError("Lara head anatomy missing");
        const size_t expected=anatomySampleCount(spacing);
        if(expected>UINT32_MAX)throw AssetImportError("Lara anatomy field exceeds GPU index range");
        samples.reserve(expected);
        for(int i=0;i<countBones;i++){
            auto f=makeAnatomyField(spacing,i);
            if(i==3&&!f.distance.empty()){
                size_t vertices=0,outside=0,negative=0,positive=0;
                float maxError=0.f,minDistance=0.f,maxDistance=0.f;
                for(const auto& t:anatomy){
                    bool head=false;
                    for(const auto& v:t.v)for(unsigned j=0;j<4;j++)head|=v.weight[j]&&v.bone[j]==3;
                    if(!head)continue;
                    for(const auto& v:t.v){
                        ++vertices;
                        Vec p=(v.p-f.origin)/f.spacing;
                        unsigned k[3];float w[3];bool valid=true;
                        for(unsigned axis=0;axis<3;axis++){
                            if(p[axis]<0||p[axis]>=float(f.size[axis]-1)){valid=false;break;}
                            k[axis]=unsigned(p[axis]);w[axis]=p[axis]-float(k[axis]);
                        }
                        if(!valid){++outside;continue;}
                        float d=0;
                        for(unsigned z=0;z<2;z++)for(unsigned y=0;y<2;y++)for(unsigned x=0;x<2;x++)
                            d+=f.distance[(size_t(k[2]+z)*f.size[1]+k[1]+y)*f.size[0]+k[0]+x]*
                                (x?w[0]:1-w[0])*(y?w[1]:1-w[1])*(z?w[2]:1-w[2]);
                        maxError=std::max(maxError,std::abs(d));
                        minDistance=std::min(minDistance,d);maxDistance=std::max(maxDistance,d);
                        negative+=d<0;positive+=d>0;
                    }
                }
                std::fprintf(stderr,"hair_cranial_surface vertices=%zu outside=%zu negative=%zu positive=%zu min_m=%g max_m=%g max_abs_m=%g spacing_m=%g caps=%zu\n",vertices,outside,negative,positive,minDistance,maxDistance,maxError,f.spacing,cranialCaps.size());
                std::fflush(stderr);
            }
            auto& r=regions[i];
            r.originSpacing={f.origin.x(),f.origin.y(),f.origin.z(),f.spacing};
            for(int axis=0;axis<3;axis++)r.size[axis]=f.size[axis];
            r.offset=uint32_t(samples.size());
            samples.insert(samples.end(),f.distance.begin(),f.distance.end());
        }
        unsigned covered=0;
        for(const auto& r:regions)if(r.size[0]&&r.size[1]&&r.size[2])++covered;
        if(!covered||samples.empty())throw AssetImportError("Lara anatomy field coverage empty");
        std::lock_guard lock(SocialGroom::mutex);
        SocialGroom::anatomyRegions=std::move(regions);
        SocialGroom::anatomyDistances=std::move(samples);
        ++SocialGroom::anatomyRevision;
    }
    void sampleSkin(const unsigned char* data,const std::vector<uint16_t>& idx){
        auto vertex=[&](unsigned k){
            int16_t v[3];std::memcpy(v,data+9*k,6);
            return Vec(v[0],v[1],v[2])/16000.f;
        };
        // Piecewise linear scalp boundary using existing anatomical landmarks.
        // No lateral parabola: the crown is included across its full width.
        auto border=[](Vec p){
            float z=p.z();
            if(z<-.105f)return 1.741f;
            if(z<-.075f)return 1.697f+(1.741f-1.697f)*(-.075f-z)/.030f;
            if(z<.004f)return 1.697f;
            return std::max(1.596f,1.697f-2.65f*(z-.004f));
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
            poly=clip(std::move(poly),[&](Vec p){return p.y()-border(p);});
            poly=clip(std::move(poly),[](Vec p){
                return std::max({.076f-std::abs(p.x()),p.y()-1.715f,p.z()-.008f});
            });
            for(size_t j=1;j+1<poly.size();++j){
                Vec a=poly[0],b=poly[j],c=poly[j+1];
                // Equal follicle density per actual scalp surface area.
                double w=(b-a).cross(c-a).length();
                if(w>0)patches.push_back({a,b,c,w,0.,0.,0.});
            }
        }
    }
    std::vector<Short> eyebrows,pits;
    std::vector<SocialGroom::Point> out;
    Vec last{0,0,0};
    unsigned style=6; // high, low, single, double, short, medium, long, extra long
    bool fresh=true;
    void reset(){
        fresh=true;anatomy.clear();patches.clear();eyebrows.clear();pits.clear();out.clear();
        std::lock_guard lock(SocialGroom::mutex);SocialGroom::packet.clear();SocialGroom::anatomyRegions.clear();SocialGroom::anatomyDistances.clear();++SocialGroom::anatomyRevision;SocialGroom::active.store(false);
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
        buildAnatomy();buildAnatomyTree();closeCranialSurface();
        prepareAnatomyTransport(anatomySpacing());
        double total=0;
        for(auto& p:patches){total+=p.weight;p.end=total;}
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
        bodyScale=metric;simulationStep=dt;
        styleIndex=style;++revision;
        if(snap)++resetRevision;
        for(int r=0;r<3;r++){
            for(int c=0;c<3;c++)SocialGroom::headFrame[4*r+c]=frame.getBasis()[r][c];
            SocialGroom::headFrame[4*r+3]=frame.getOrigin()[r]+(r==1?lift:0.f);
        }
        for(unsigned i=0;i<SocialGroom::anatomyRegions.size();i++){
            const Tr headToBind=at(-root)*delta[i].inverse()*frame;
            auto& m=SocialGroom::anatomyRegions[i].headToBind;
            for(int row=0;row<3;row++){
                for(int col=0;col<3;col++)m[4*row+col]=headToBind.getBasis()[row][col];
                m[4*row+3]=headToBind.getOrigin()[row];
            }
        }
        SocialGroom::packet=out;SocialGroom::active.store(true,std::memory_order_release);
    }
};
inline Groom groom;
}
