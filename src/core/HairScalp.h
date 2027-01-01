#pragma once
#include "HairStyle.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <limits>
#include <filesystem>
#include <fstream>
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
    // Approved full-length populations, centred on the previous maximum
    // with no infill. Each level owns a contiguous, independent set.
    static constexpr unsigned densities[]={35190,55861,88674,140761,223444,354695,563044};
    static constexpr unsigned levels=sizeof(densities)/sizeof(densities[0]);
    static constexpr unsigned middle=levels/2;
    static constexpr unsigned drawCount(unsigned level){return densities[level];}
    static constexpr unsigned capacity=densities[levels-1];
    static constexpr unsigned rootStart(unsigned level){
        unsigned n=0;
        for(unsigned k=0;k<level;++k)n+=densities[k];
        return n;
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
    // The physical sampling used by contact and the recorded guide IDs
    // is independent from the uniform scalp sampling used for drawing.
    std::vector<std::array<unsigned,3>> massCounts;
    std::vector<float> reach;
    std::vector<std::array<float,2>> dye; // independent grain and coherent wave in bind space
    // Drawing attributes only. Root and guide data stay independent of them.
    struct Detail {float phaseX,phaseY,rateX,rateY,amplitude,aspect,grain,turn;};
    static_assert(sizeof(Detail)==32);
    std::vector<Detail> details;
    std::vector<V> origins; // guide roots in the local head frame
    std::vector<std::vector<unsigned>> adjacent;
    // Support planes of the head in a rigid frame obtained from four scalp
    // landmarks. The six cube faces share their edge samples. The spacing
    // follows the existing crown ring, one quadrant per face.
    static constexpr unsigned headGrid=ring/4+1;
    using Plane=std::array<float,4>;
    std::vector<V> headPoints,eyePoints,earPoints;
    // Visible head triangles before the convex fit drops the ears.
    std::vector<std::array<V,3>> clipSkin;
    // Lara17's two pairs of pinch channels (tools/social/export.py).
    // Include triangles meeting each patch, so the attachment is covered too.
    // Existing Lara17 pinch travel in metres, also used by Controls.
    static constexpr float lowerEarTravel=.017f,upperEarTravel=.012f;
    static bool pinna(unsigned channel){
        return channel==38||channel==39||channel==43||channel==44;
    }
    template<class Channel>
    void addHeadPatch(const std::vector<V>& p,const std::vector<uint16_t>& ids,Channel channel,bool collect=true){
        for(size_t i=0;i<ids.size();i+=3){
            auto head=[](unsigned c){return c==3||pinna(c);};
            if(collect&&(head(channel(ids[i]))||head(channel(ids[i+1]))||head(channel(ids[i+2]))))
                clipSkin.push_back({p[ids[i]],p[ids[i+1]],p[ids[i+2]]});
            if(!pinna(channel(ids[i]))&&!pinna(channel(ids[i+1]))&&!pinna(channel(ids[i+2])))continue;
            for(unsigned j=0;j<3;j++)earPoints.push_back(p[ids[i+j]]);
        }
    }
    // Fold both sides onto the positive lateral axis in the same frame as
    // headPlaneH. The search box is only a broad phase, never a contact.
    V earMin{},earMax{};
    void splitHead(){
        if(earPoints.empty()||eyePoints.empty())throw std::runtime_error("Missing Lara17 ear or eye geometry");
        auto dot=[](V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        auto local=[this,dot](V p){
            V d=p-headCenter;
            return V{std::abs(dot(d,headX)),dot(d,headY),dot(d,headZ)};
        };
        for(auto& tri:clipSkin)for(V& p:tri){
            V d=p-headCenter;
            p={dot(d,headX),dot(d,headY),dot(d,headZ)};
        }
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
    // Only the offline generator and diagnostic tool construct the
    // reference physics. In game every guide set comes from the bank.
    template<class Position>
    std::vector<V> referenceGuides(const std::vector<V>& p,uint32_t first,Position position,
                                   std::vector<Root>* physical){
        double sum[4]{};uint32_t extra[2][4]{};
        // Reproduce the physical guides, clip fit and brush indices.
        // These seeds are never submitted as render fibres.
        std::vector<Root> seeds;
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
                unsigned key=unsigned(seeds.size())+1;
                double u=std::sqrt(radical(key,2)),w=radical(key,3);
                Root r=make(t.a*(1-u)+(t.b*(1-w)+t.c*w)*u);
                r.guide=unsigned(j<n[0])|(unsigned(j<n[1])<<1)|(unsigned(j<n[2])<<2);
                seeds.push_back(r);
            }
        }
        if(physical)*physical=seeds;
        // The sampling pitch follows the longitudinal discretization. A
        // bundle spans at most one rest segment. Keep the original grid
        // partition for stable physical IDs only, independent of styling.
        // The grid is only a lookup accelerator during asset loading.
        double cell=0;
        for(auto& r:seeds)cell=std::max(cell,.5*r.drop/(pointsPerGuide-1));
        if(!(cell>0))throw std::runtime_error("Missing hair length");
        double splitX=(p[left].x+p[right].x)*.5;
        std::map<std::array<int,3>,std::vector<unsigned>> grid;
        std::vector<V> centers;
        for(auto& r:seeds){
            V q=position(r);
            int x=int(std::floor(q.x/cell)),y=int(std::floor(q.y/cell)),z=int(std::floor(q.z/cell));
            unsigned best=unsigned(guides.size());
            double dist=cell;
            for(int i=x-1;i<=x+1;i++)for(int j=y-1;j<=y+1;j++)for(int k=z-1;k<=z+1;k++){
                auto it=grid.find({i,j,k});
                if(it==grid.end())continue;
                for(auto g:it->second){
                    if(guides[g].diameter!=r.diameter||(centers[g].x<splitX)!=(q.x<splitX))continue;
                    double d=norm(centers[g]-q);
                    if(d<dist&&d<=.5*guides[g].drop/(pointsPerGuide-1)){dist=d;best=g;}
                }
            }
            if(best==guides.size()){
                grid[{x,y,z}].push_back(best);
                guides.push_back(r);guides.back().guide=best;
                centers.push_back(q);reach.push_back(0);massCounts.push_back({});dist=0;
            }
            reach[best]=std::max(reach[best],float(dist));
            for(unsigned k=0;k<3;k++)massCounts[best][k]+=(r.guide>>k)&1u;
        }
        for(auto q:centers){
            V d=q-headCenter;
            auto project=[&](V a){return d.x*a.x+d.y*a.y+d.z*a.z;};
            origins.push_back({project(headX),project(headY),project(headZ)});
        }
        if(guides.empty()||!(tip>0))throw std::runtime_error("Missing Lara17 scalp or plait landmarks");
        return centers;
    }
    void populate(const std::vector<V>& p,uint32_t first,const std::filesystem::path& rootFile,
                  std::vector<Root>* physical=nullptr,bool match=true){
        // HR01, little endian. Read at asset load only. Each pair of
        // UNORM16 coordinates is relative to a clipped scalp triangle.
        std::ifstream baked(rootFile,std::ios::binary);
        auto read=[&](void* dst,size_t bytes){
            if(!baked.read(static_cast<char*>(dst),std::streamsize(bytes)))
                throw std::runtime_error("Missing or truncated Lara17.roots");
        };
        uint32_t header[2+levels];
        read(header,sizeof(header));
        if(header[0]!=0x31305248u||header[1]!=patches.size()||
           !std::equal(header+2,header+2+levels,densities))
            throw std::runtime_error("Incompatible Hair02 root file");
        std::vector<uint16_t> faces(3*patches.size());
        read(faces.data(),faces.size()*sizeof(uint16_t));
        for(size_t i=0;i<patches.size();++i)for(unsigned k=0;k<3;++k)
            if(first+faces[3*i+k]!=patches[i].v[k])
                throw std::runtime_error("Lara17.roots does not match scalp topology");

        auto position=[&](const Root& r){
            auto a=p[r.v[0]-first];
            return a+(p[r.v[1]-first]-a)*r.u+(p[r.v[2]-first]-a)*r.w;
        };
        std::vector<V> centers;
        if(match)centers=referenceGuides(p,first,position,physical);
        // Assign each new follicle to its nearest active guide. For a
        // patch of radius R, a centre farther than nearest + 2R cannot
        // win anywhere on it (triangle inequality). Cache this once.
        std::vector<std::vector<unsigned>> nearby(patches.size());
        if(match)for(size_t j=0;j<patches.size();++j){
            const Patch& t=patches[j];
            auto point=[&](V w){return p[t.v[0]-first]*w.x+p[t.v[1]-first]*w.y+p[t.v[2]-first]*w.z;};
            V a=point(t.a),b=point(t.b),c=point(t.c),mid=(a+b+c)*(1./3);
            double radius=std::max({norm(a-mid),norm(b-mid),norm(c-mid)});
            double nearest=std::numeric_limits<double>::max();
            for(unsigned g=0;g<centers.size();++g)if(massCounts[g][2]&&reach[g]>0)
                nearest=std::min(nearest,norm(centers[g]-mid));
            for(unsigned g=0;g<centers.size();++g)if(massCounts[g][2]&&reach[g]>0&&
                norm(centers[g]-mid)<=nearest+2*radius)nearby[j].push_back(g);
            if(nearby[j].empty())throw std::runtime_error("Missing active scalp guide");
        }

        // Reuse the same guide matching and drawing attributes for all
        // seven relaxed layouts. No neighbourhood search in the renderer.
        std::vector<uint32_t> perPatch(patches.size());
        std::vector<std::array<uint16_t,2>> packed;
        constexpr unsigned unit=std::numeric_limits<uint16_t>::max();
        const double tau=2*std::acos(-1.);
        const double breadth=norm(p[right]-p[left]),depth=norm(p[rear]-p[front]);
        roots.reserve(rootStart(levels));dye.reserve(rootStart(levels));
        for(unsigned level=0;level<levels;++level){
            const unsigned count=drawCount(level),base=rootStart(level);
            read(perPatch.data(),perPatch.size()*sizeof(uint32_t));
            packed.resize(count);
            read(packed.data(),packed.size()*sizeof(packed[0]));
            unsigned cursor=0;
            for(size_t j=0;j<patches.size();++j){
                const auto& t=patches[j];
                if(perPatch[j]>count-cursor)throw std::runtime_error("Invalid Hair02 root count");
                for(unsigned k=0;k<perPatch[j];++k){
                    const auto [u,w]=packed[cursor++];
                    if(unsigned(u)+w>unit)throw std::runtime_error("Invalid Hair02 root coordinates");
                    V b=t.a+(t.b-t.a)*(double(u)/unit)+(t.c-t.a)*(double(w)/unit);
                    Root r{{t.v[0],t.v[1],t.v[2]},0,float(b.y),float(b.z),
                           float(gauges[normalGauge]*1e-6),0};
                    V q=position(r);
                    double best=std::numeric_limits<double>::max();
                    for(auto g:nearby[j]){
                        V d=q-centers[g];
                        double d2=d.x*d.x+d.y*d.y+d.z*d.z;
                        if(d2<best){best=d2;r.guide=g;}
                    }
                    r.drop=match?guides[r.guide].drop:float(q.y-tip);
                    roots.push_back(r);
                    unsigned key=unsigned(roots.size())-base;
                    V v=q-headCenter;
                    auto axis=[&](V d){return v.x*d.x+v.y*d.y+v.z*d.z;};
                    double motif=std::sin(tau*axis(headX)/breadth+std::sin(tau*axis(headZ)/depth));
                    dye.push_back({float(2*radical(key,7)-1),float(motif)});
                }
            }
            if(cursor!=count)throw std::runtime_error("Incomplete Hair02 root distribution");
        }
        // Only one level is drawn at a time. Share the sequence of shape
        // parameters, using a unique local ID for each fibre in that level.
        details.reserve(capacity);
        for(unsigned key=1;key<=capacity;++key){
            // Separate Halton dimensions for both phases, both rates,
            // radius, ellipticity, diameter grain and curl orientation.
            details.push_back({float(radical(key,11)),float(radical(key,13)),
                float(radical(key,17)),float(radical(key,19)),float(radical(key,23)),
                float(radical(key,29)),float(2*radical(key,31)-1),float(radical(key,37))});
        }
        // Rest neighbours only. Contact additionally requires the moving
        // sections of the two bundles to overlap in the current frame.
        adjacent.resize(guides.size());
        for(unsigned a=0;a<guides.size();a++)for(unsigned b=0;b<a;b++){
            if(norm(centers[a]-centers[b])>=reach[a]+reach[b])continue;
            adjacent[a].push_back(b);
            adjacent[b].push_back(a);
        }
    }
};
}
