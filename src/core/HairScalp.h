#pragma once
#include "HairStyle.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <limits>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace OASIS::Hair02 {
struct V { double x,y,z; };
inline V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline V operator*(V a,double k){return {a.x*k,a.y*k,a.z*k};}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double norm(V a){return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);}
struct Site { double mean,sd,um; };
inline constexpr Site sites[]={{153.9,13.5,81.2},{162.6,12.9,80.7},{133.2,14.2,80.3},{160.1,13.6,80.1}};
struct Root {
    uint32_t v[3],guide;
    float u,w,diameter,drop;
};
static_assert(sizeof(Root)==32);
struct Scalp {
    static constexpr unsigned pointsPerGuide=38;
    // The existing cull group has 64 lanes, one per node. Also offer
    // the midpoint between the original resolution and that capacity.
    static constexpr unsigned grids[]={pointsPerGuide,(pointsPerGuide+64)/2,64};
    static constexpr double cutStep=.05;
    double reference()const{return rim[ring/2].y-tip;}
    double span()const{return rim[0].y-tip;}
    int cutRange()const{return int(std::ceil(span()/cutStep));}
    double cut(int notch)const{return reference()+std::clamp(notch*cutStep,-span(),span());}
    static constexpr unsigned gauges[]={60,65,70,75,80,85};
    static constexpr unsigned normalGauge=4;
    // Drawing-only, same skin triangle as its source. Zero means that
    // this triangle had no distinct candidate inside the guide envelope.
    struct Infill {float u,w; unsigned group;};
    // Two additive cohorts per source. Long keeps the scalp layer.
    static constexpr unsigned drawLayers=3; // original, scalp, length
    std::array<std::vector<Infill>,drawLayers-1> infill;
    std::array<unsigned,HairStyle::Full+1> additional{};
    unsigned drawCount(unsigned level,unsigned cover)const{
        return drawCount(level)+additional[cover];
    }
    unsigned sparse=0;
    unsigned drawCount(unsigned level)const{
        if(!level)return sparse;
        if(level==4)return unsigned(roots.size());
        auto& c=counts[level-1];return c[0]+c[1]+c[2]+c[3];
    }
    static constexpr unsigned ring=112, start=31*ring;
    std::array<V,ring> rim{};
    std::array<double,ring+1> angles{};
    double axisZ=0,tip=0;
    struct Sample { V p,b; double height; };
    struct Patch { uint32_t v[3],zone; V a,b,c; double area; };
    std::vector<Patch> patches;
    double area[4]{};
    uint32_t left=0,right=0,front=0,rear=0,discarded=0;
    uint32_t counts[3][4]{};
    std::vector<Root> guides,roots;
    // Only this immutable prefix contributes to mass, drag and friction.
    unsigned physicalRoots=0;
    std::vector<float> reach;
    std::vector<std::array<float,2>> dye; // independent grain and coherent wave in bind space
    // Drawing attributes only. Root and guide data stay independent of them.
    struct Detail {float end,phase,grain,bend;float lockX{},lockY{},lockZ{};};
    static_assert(sizeof(Detail)==28);
    std::vector<Detail> details;
    std::vector<V> origins; // guide roots in the local head frame
    std::vector<std::vector<unsigned>> adjacent;
    // Support planes of the head in a rigid frame obtained from four scalp
    // landmarks. The six cube faces share their edge samples. The spacing
    // follows the existing crown ring, one quadrant per face.
    static constexpr unsigned headGrid=ring/4+1;
    using Plane=std::array<float,4>;
    std::vector<V> headPoints,eyePoints,earPoints;
    // Lara17's two pairs of pinch channels (tools/social/export.py).
    // Include triangles meeting each patch, so the attachment is covered too.
    // Existing Lara17 pinch travel in metres, also used by Controls.
    static constexpr float lowerEarTravel=.017f,upperEarTravel=.012f;
    static bool pinna(unsigned channel){
        return channel==38||channel==39||channel==43||channel==44;
    }
    template<class Channel>
    void addEarPatch(const std::vector<V>& p,const std::vector<uint16_t>& ids,Channel channel){
        for(size_t i=0;i<ids.size();i+=3){
            if(!pinna(channel(ids[i]))&&!pinna(channel(ids[i+1]))&&!pinna(channel(ids[i+2])))continue;
            for(unsigned j=0;j<3;j++)earPoints.push_back(p[ids[i+j]]);
        }
    }
    // Fold both sides onto the positive lateral axis in the same frame as
    // headPlaneH. The search box is only a broad phase, never a contact.
    V earMin{},earMax{};
    void splitHead(){
        if(earPoints.empty()||eyePoints.empty())throw std::runtime_error("Missing Lara17 ear or eye geometry");
        auto local=[this](V p){
            auto dot=[](V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;};
            V d=p-headCenter;
            return V{std::abs(dot(d,headX)),dot(d,headY),dot(d,headZ)};
        };
        earMin=earMax=local(earPoints.front());
        for(auto v:earPoints){
            V p=local(v);
            earMin={std::min(earMin.x,p.x),std::min(earMin.y,p.y),std::min(earMin.z,p.z)};
            earMax={std::max(earMax.x,p.x),std::max(earMax.y,p.y),std::max(earMax.z,p.z)};
        }
        // Exclude the pinna and its intervening skull samples from the
        // convex fit. The intact skin triangles still participate in the BVH.
        std::erase_if(headPoints,[&](V v){
            V p=local(v);
            return p.x>=earMin.x&&p.y>=earMin.y&&p.y<=earMax.y&&p.z>=earMin.z&&p.z<=earMax.z;
        });
        // Every support inequality must contain both complete eyes, even
        // when the near ear and an eye overlap in a projected view.
        headPoints.insert(headPoints.end(),eyePoints.begin(),eyePoints.end());
        std::vector<V>().swap(earPoints);
        std::vector<V>().swap(eyePoints);
    }
    std::vector<Plane> headMap;
    V headCenter{},headX{},headY{},headZ{};
    void headFrame(const std::vector<V>& p){
        auto unit=[](V v){return v*(1/norm(v));};
        headCenter=(p[left]+p[right])*.5;
        headX=unit(p[right]-p[left]);
        headY=unit(cross(p[rear]-p[front],headX));
        headZ=cross(headX,headY);
    }
    void buildHead(){
        auto dot=[](V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        double radius=0;
        for(auto& p:headPoints){
            V v=p-headCenter;
            p={dot(v,headX),dot(v,headY),dot(v,headZ)};
            radius=std::max(radius,norm(p));
        }
        if(!(radius>0))throw std::runtime_error("Empty head surface");
        std::vector<V> rays;
        std::vector<double> support;
        for(unsigned face=0;face<6;face++)for(unsigned y=0;y<headGrid;y++)for(unsigned x=0;x<headGrid;x++){
            double a=face%2?-1.:1.,b=2.*x/(headGrid-1)-1,c=2.*y/(headGrid-1)-1;
            V v=face<2?V{a,b,c}:face<4?V{c,a,b}:V{b,c,a};
            v=v*(1/norm(v));
            double distance=0;
            for(auto p:headPoints)distance=std::max(distance,dot(p,v));
            rays.push_back(v);support.push_back(distance);
        }
        // For each radial direction find the first supporting plane reached
        // from inside. Any convex blend of the resulting inequalities still
        // encloses every input vertex, including across gaps in the eyelids.
        headMap.clear();
        headMap.push_back({float(headGrid),float(radius),0,0});
        for(auto ray:rays){
            size_t best=0;
            double slope=0;
            for(size_t j=0;j<rays.size();j++){
                double d=dot(ray,rays[j]);
                if(d>slope*support[j]){best=j;slope=d/support[j];}
            }
            V n=rays[best];
            headMap.push_back({float(n.x),float(n.y),float(n.z),float(support[best])});
        }
        std::vector<V>().swap(headPoints);
    }
    void crown(const std::vector<V>& points){
        for(unsigned k=0;k<ring;k++)rim[k]=points.at(start+k);
        axisZ=(rim[ring/4].z+rim[3*ring/4].z)*.5;
        for(unsigned k=0;k<ring;k++)angles[k]=angle(rim[k]);
        angles[ring]=2*std::acos(-1.);
        if(!std::is_sorted(angles.begin(),angles.end()))throw std::runtime_error("Lara17 crown topology");
    }
    double angle(V p)const{
        double a=std::atan2(p.x,p.z-axisZ);
        return a<0?a+2*std::acos(-1.):a;
    }
    double distance(V p)const{
        double a=angle(p);
        auto k=unsigned(std::upper_bound(angles.begin(),angles.end()-1,a)-angles.begin())-1;
        return p.y-std::lerp(rim[k].y,rim[(k+1)%ring].y,(a-angles[k])/(angles[k+1]-angles[k]));
    }
    void measure(const std::vector<V>& p,const std::vector<uint16_t>& indices,uint32_t first){
        std::vector<double> heights;
        for(auto v:p)heights.push_back(distance(v));
        std::vector<unsigned> parent(p.size());
        for(unsigned i=0;i<p.size();++i)parent[i]=i;
        auto find=[&](unsigned k){
            while(k!=parent[k]){parent[k]=parent[parent[k]];k=parent[k];}
            return k;
        };
        for(size_t i=0;i<indices.size();i+=3)for(int j=0;j<3;j++){
            auto a=indices[i+j],b=indices[i+(j+1)%3];
            if(heights[a]>0&&heights[b]>0)parent[find(a)]=find(b);
        }
        auto apex=unsigned(std::max_element(p.begin(),p.end(),[](V a,V b){return a.y<b.y;})-p.begin());
        auto component=find(apex);
        for(unsigned i=0;i<p.size();++i)if(heights[i]>0&&find(i)!=component)++discarded;
        left=right=front=rear=apex;
        for(uint32_t i=0;i<p.size();++i)if(heights[i]>0&&find(i)==component){
            if(heights[left]<=0||p[i].x<p[left].x)left=i;
            if(heights[right]<=0||p[i].x>p[right].x)right=i;
            if(heights[front]<=0||p[i].z<p[front].z)front=i;
            if(heights[rear]<=0||p[i].z>p[rear].z)rear=i;
        }
        headFrame(p);
        for(size_t i=0;i<indices.size();i+=3){
            auto a=indices[i],b=indices[i+1],c=indices[i+2];
            if(find(a)!=component&&find(b)!=component&&find(c)!=component)continue;
            Sample tri[]={{p[a],{1,0,0},heights[a]},{p[b],{0,1,0},heights[b]},{p[c],{0,0,1},heights[c]}};
            Sample poly[4];unsigned size=0;
            auto prev=tri[2];
            for(auto cur:tri){
                if((cur.height>0)!=(prev.height>0)){
                    double t=prev.height/(prev.height-cur.height);
                    poly[size++]={prev.p+(cur.p-prev.p)*t,prev.b+(cur.b-prev.b)*t,0};
                }
                if(cur.height>0)poly[size++]=cur;
                prev=cur;
            }
            for(unsigned k=2;k<size;k++){
                auto A=poly[0],B=poly[k-1],C=poly[k];
                auto n=cross(B.p-A.p,C.p-A.p);
                double cm2=norm(n)*.5*10000;
                if(!(cm2>0))continue;
                unsigned zone=n.y>=std::max(std::abs(n.x),std::abs(n.z))?1u:
                    std::abs(n.x)>=std::abs(n.z)?2u:n.z<0?0u:3u;
                patches.push_back({{first+a,first+b,first+c},zone,A.b,B.b,C.b,cm2});
                area[zone]+=cm2;
            }
        }
    }
    static double radical(unsigned n,unsigned base){
        double f=1,r=0;
        while(n){f/=base;r+=double(n%base)*f;n/=base;}
        return r;
    }
    void populate(const std::vector<V>& p,uint32_t first){
        double sum[4]{};uint32_t extra[2][4]{};
        struct Candidate {Root root;unsigned zone;};
        std::vector<Candidate> fill;
        std::vector<const Patch*> cells,denseCells;
        for(auto& t:patches){
            auto z=t.zone;
            sum[z]+=t.area;
            unsigned n[3]{};
            for(int k=0;k<3;++k){
                double density=sites[z].mean+(k-1)*sites[z].sd;
                if(!k)n[k]=uint32_t(std::lround(sum[z]*density))-counts[k][z];
                else{
                    auto increment=uint32_t(std::lround(area[z]*density))-uint32_t(std::lround(area[z]*(density-sites[z].sd)));
                    auto target=uint32_t(std::lround(sum[z]*increment/area[z]));
                    n[k]=n[k-1]+target-extra[k-1][z];
                    extra[k-1][z]=target;
                }
                counts[k][z]+=n[k];
            }
            if(!n[2]&&!n[1]&&!n[0])continue;
            auto make=[&](V b){
                double y=p[t.v[0]-first].y*b.x+p[t.v[1]-first].y*b.y+p[t.v[2]-first].y*b.z;
                return Root{{t.v[0],t.v[1],t.v[2]},0,float(b.y),float(b.z),float(sites[z].um*1e-6),float(y-tip)};
            };
            for(unsigned j=0;j<std::max({n[0],n[1],n[2]});j++){
                unsigned key=unsigned(roots.size())+1;
                double u=std::sqrt(radical(key,2)),w=radical(key,3);
                Root r=make(t.a*(1-u)+(t.b*(1-w)+t.c*w)*u);
                r.guide|=((unsigned(j<n[0])|(unsigned(j<n[1])<<1)|(unsigned(j<n[2])<<2))<<29);
                roots.push_back(r);cells.push_back(&t);
                // Cycle the three barycentric weights within the clipped
                // triangle. This preserves area and never crosses the rim.
                fill.push_back({make(t.b*(1-u)+(t.c*(1-w)+t.a*w)*u),z});
            }
        }
        // The sampling pitch follows the longitudinal discretization. A
        // bundle spans at most one rest segment, never across the part.
        // The grid is only a lookup accelerator during asset loading.
        auto position=[&](const Root& r){
            auto a=p[r.v[0]-first];
            return a+(p[r.v[1]-first]-a)*r.u+(p[r.v[2]-first]-a)*r.w;
        };
        double cell=0;
        for(auto& r:roots)cell=std::max(cell,.5*r.drop/(pointsPerGuide-1));
        if(!(cell>0))throw std::runtime_error("Missing hair length");
        double part=(p[left].x+p[right].x)*.5;
        std::map<std::array<int,3>,std::vector<unsigned>> grid;
        std::vector<V> centers;
        for(auto& r:roots){
            V q=position(r);
            int x=int(std::floor(q.x/cell)),y=int(std::floor(q.y/cell)),z=int(std::floor(q.z/cell));
            unsigned best=unsigned(guides.size());
            double dist=cell;
            for(int i=x-1;i<=x+1;i++)for(int j=y-1;j<=y+1;j++)for(int k=z-1;k<=z+1;k++){
                auto it=grid.find({i,j,k});
                if(it==grid.end())continue;
                for(auto g:it->second){
                    if(guides[g].diameter!=r.diameter||(centers[g].x<part)!=(q.x<part))continue;
                    double d=norm(centers[g]-q);
                    if(d<dist&&d<=.5*guides[g].drop/(pointsPerGuide-1)){dist=d;best=g;}
                }
            }
            if(best==guides.size()){
                grid[{x,y,z}].push_back(best);
                guides.push_back(r);guides.back().guide=best;
                centers.push_back(q);reach.push_back(0);dist=0;
            }
            reach[best]=std::max(reach[best],float(dist));
            r.guide|=best;
        }
        for(auto q:centers){
            V d=q-headCenter;
            auto project=[&](V a){return d.x*a.x+d.y*a.y+d.z*a.z;};
            origins.push_back({project(headX),project(headY),project(headZ)});
        }
        // Finish the physical partition before adding render roots. Use
        // one rest edge on each side of the part and along the hairline.
        // Away from these bands, sample one regional density increment
        // with Halton's next independent prime base.
        physicalRoots=unsigned(roots.size());
        std::vector<Root> dense;
        std::vector<unsigned> original(guides.size()),added(guides.size());
        for(unsigned i=0;i<physicalRoots;i++){
            const Root source=roots[i];
            unsigned g=source.guide&0x1fffffffu,z=fill[i].zone;
            ++original[g];
            Root r=fill[i].root;
            V q=position(r);
            double ds=guides[g].drop/(pointsPerGuide-1);
            bool extended=std::abs(q.x-part)>ds&&distance(q)>ds&&
                          radical(i+1,5)*sites[z].mean>=sites[z].sd;
            // Never widen a contact envelope or couple the two sides of
            // a brushed part. Each added root inherits an active guide.
            if((q.x<part)!=(centers[g].x<part)||norm(q-centers[g])>reach[g])continue;
            if(r.u==source.u&&r.w==source.w)continue;
            if(extended){
                // A zero density mask is the new maximum's suffix.
                r.guide=g;
                dense.push_back(r);denseCells.push_back(cells[i]);
                continue;
            }
            r.guide=source.guide;
            roots.push_back(r);cells.push_back(cells[i]);
            ++added[g];
            for(unsigned k=0;k<3;k++)counts[k][z]+=(r.guide>>(29+k))&1;
        }
        // Preserve the total cross-section of each complete bundle while
        // sharing it over finer ribbons. The solver keeps the original
        // diameter stored in guides, even when changing density in game.
        std::vector<float> width(guides.size());
        for(unsigned g=0;g<guides.size();g++)
            width[g]=guides[g].diameter*std::sqrt(float(original[g])/(original[g]+added[g]));
        roots.insert(roots.end(),dense.begin(),dense.end());
        cells.insert(cells.end(),denseCells.begin(),denseCells.end());
        // Greedy best candidate, once at load. Try the cyclic permutations
        // of a fresh area-uniform sample on this clipped scalp triangle.
        // Bound the search to the guide, including earlier infill points.
        std::vector<std::vector<V>> occupied(guides.size());
        for(auto& r:roots)occupied[r.guide&0x1fffffffu].push_back(position(r));
        for(unsigned layer=0;layer<infill.size();++layer){
            auto& sitesForLayer=infill[layer];
            sitesForLayer.resize(roots.size());
            for(unsigned i=0;i<roots.size();++i){
                auto r=roots[i];
                unsigned g=r.guide&0x1fffffffu;
                const auto& t=*cells[i];
                unsigned key=(layer+1)*unsigned(roots.size())+i+1;
                double u=std::sqrt(radical(key,2));
                double w=radical(key,3);
                V weights{1-u,u*(1-w),u*w},best{};
                double room=0;
                auto square=[](V d){return d.x*d.x+d.y*d.y+d.z*d.z;};
                for(unsigned k=0;k<3;++k){
                    V b=t.a*weights.x+t.b*weights.y+t.c*weights.z;
                    weights={weights.y,weights.z,weights.x};
                    r.u=float(b.y);r.w=float(b.z);
                    V q=position(r);
                    if((q.x<part)!=(centers[g].x<part)||norm(q-centers[g])>reach[g])continue;
                    double nearest=std::numeric_limits<double>::max();
                    for(auto v:occupied[g]){
                        nearest=std::min(nearest,square(q-v));
                        if(nearest<=room)break;
                    }
                    if(nearest<=room)continue;
                    room=nearest;best=q;
                    // CRANE also fills the opposite side for every physical
                    // source. LONG opens the remaining render-only sites.
                    bool longOnly=layer&&i>=physicalRoots;
                    sitesForLayer[i]={r.u,r.w,longOnly?HairStyle::Full:HairStyle::ScalpCover};
                }
                if(!room)continue;
                occupied[g].push_back(best);
                double pitch=guides[g].drop/(pointsPerGuide-1);
                auto& group=sitesForLayer[i].group;
                if(!layer&&(std::abs(best.x-part)<=pitch||distance(best)<=pitch))group=HairStyle::Part;
                for(unsigned mode=group;mode<=HairStyle::Full;++mode)++additional[mode];
            }
        }
        std::vector<unsigned> lowDensityByGuide(guides.size());
        const double tau=2*std::acos(-1.);
        const double breadth=norm(p[right]-p[left]),depth=norm(p[rear]-p[front]);
        dye.reserve(roots.size());
        details.reserve(roots.size());
        // Bin once on the bind surface. A cell spans the geometric mean
        // of one follicle and the area per guide. Never cross a guide.
        struct Lock {V sum{};unsigned count=0;};
        std::map<std::array<int,4>,Lock> locks;
        std::vector<Lock*> membership;
        membership.reserve(roots.size());
        for(auto& r:roots){
            // One wavelength across the scalp, bent through one cycle
            // front to back. Never use a view, frame time or coverage rank.
            V v=position(r)-headCenter;
            auto axis=[&](V d){return v.x*d.x+v.y*d.y+v.z*d.z;};
            double wave=std::sin(tau*axis(headX)/breadth+std::sin(tau*axis(headZ)/depth));
            dye.push_back({float(2*radical(unsigned(dye.size())+1,7)-1),float(wave)});
            unsigned g=r.guide&0x1fffffffu;
            // Independent Halton dimensions after position, fill and dye.
            // The existing reference pitch sets trim and taper, independent
            // of the live node count. Only reinforcement roots can become
            // wisps on the lateral, forward part of the real hairline.
            unsigned id=unsigned(details.size()),key=id+1;
            double pitch=guides[g].drop/(pointsPerGuide-1);
            double end=std::min(1.,(r.drop-pitch*radical(key,11))/guides[g].drop);
            if(id>=physicalRoots&&axis(headZ)<0&&std::abs(axis(headX))>std::abs(axis(headZ))){
                double rimDistance=std::max(0.,distance(v+headCenter));
                if(rimDistance<pitch){
                    double local=(pitch+rimDistance)/guides[g].drop;
                    end=std::lerp(local,end,rimDistance/pitch);
                }
            }
            // A characteristic follicle spacing from guide area and
            // population. The tail of the distribution uses the remaining
            // radial clearance for individual flyaways.
            double n=original[g]+added[g];
            double space=reach[g]*std::sqrt(std::acos(-1.)/n);
            V delta=v+headCenter-centers[g];
            double cell=space*std::sqrt(std::sqrt(n));
            auto bin=[cell](double x){return cell>0?int(std::round(x/cell)):0;};
            Lock& lock=locks[{int(g),bin(delta.x),bin(delta.y),bin(delta.z)}];
            lock.sum=lock.sum+delta;
            ++lock.count;
            membership.push_back(&lock);
            double bend=space*std::sqrt(-std::log(radical(key,13)));
            details.push_back({float(end),float(radical(key,17)),float(2*radical(key,19)-1),float(bend)});
            r.diameter=width[g];
            if(r.guide&(1u<<29))++lowDensityByGuide[g];
        }
        for(unsigned i=0;i<details.size();i++){
            auto& detail=details[i];
            unsigned g=roots[i].guide&0x1fffffffu;
            const Lock& lock=*membership[i];
            V delta=position(roots[i])-centers[g],mean=lock.sum*(1./lock.count);
            // Projected area of one gathered section vs its members.
            // Keep individual offsets inside the section. Never extend the
            // contact envelope, even where the centre is near its edge.
            V target=mean+(delta-mean)*(1./std::sqrt(double(lock.count)));
            detail.bend=std::min(detail.bend,float(std::max(0.,reach[g]-std::max(norm(delta),norm(target)))));
            auto axis=[&](V d){return float(target.x*d.x+target.y*d.y+target.z*d.z);};
            detail.lockX=axis(headX);detail.lockY=axis(headY);detail.lockZ=axis(headZ);
        }
        for(auto n:lowDensityByGuide)sparse+=(n+1)/2;
        // Rest neighbours only. Contact additionally requires the moving
        // sections of the two bundles to overlap in the current frame.
        adjacent.resize(guides.size());
        for(unsigned a=0;a<guides.size();a++)for(unsigned b=0;b<a;b++){
            if(norm(centers[a]-centers[b])>=reach[a]+reach[b])continue;
            adjacent[a].push_back(b);
            adjacent[b].push_back(a);
        }
        if(guides.empty()||!(tip>0))throw std::runtime_error("Missing Lara17 scalp or plait landmarks");
    }
};
}
