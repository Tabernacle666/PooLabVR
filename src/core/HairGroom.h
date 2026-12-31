#pragma once
#include <utility>
#include "HairScalp.h"
#include <limits>
#include <numbers>

namespace OASIS::Hair02 {
// Render-only follicles. Body indices are relative to the active Lara17
// sample. The four lids have one sample each and use absolute indices.
struct HairGroom {
    static constexpr double longest=.060; // metres, upper end of the pelvic length range
    // Values starting at upperBase index the upper-lid mounts.
    enum SiteId : uint32_t { axilla, pelvis, lash, browLeft, browRight, upperBase };
    using Axis=std::array<float,3>;
    struct UpperLash {Axis shift,forward,up;};
    static_assert(sizeof(UpperLash)==36);
    std::vector<UpperLash> upper;
    using Ids=std::array<uint32_t,3>;
    using Pair=std::array<float,2>;
    struct Strand {
        Ids v;
        uint32_t part;
        Pair uv,dir;
        float length,turn;
        Pair dye;
    };
    // At fixed x, the barycentrics of a point moving up the forehead are
    // affine in the brow channel's displacement. One interval per triangle.
    struct Span {
        Ids v;
        float lo;
        Pair uv,rate,dir;
        float hi,depth;
    };
    static_assert(sizeof(Strand)==48&&sizeof(Span)==48);
    std::vector<Strand> roots;
    std::vector<Span> spans;
    std::array<unsigned,5> counts{};
};

struct GroomBuilder : HairGroom {
    using Points=std::vector<V>;
    using Indices=std::vector<uint16_t>;
    struct Surface {Points p;Indices ids;std::vector<unsigned> joint;};
    Surface skin[3],brows;
    struct Lid {Points p;unsigned first,row;bool upper;};
    std::vector<Lid> lids;
    struct Face {Ids v;V a,b,c;};
    struct Band {double lo,hi;};
    static constexpr double pi=std::numbers::pi;
    static constexpr auto sample=Scalp::radical;
    unsigned key=0;
    double scale=0;
    static double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static Face face(const Surface& s,size_t i){
        unsigned a=s.ids[i],b=s.ids[i+1],c=s.ids[i+2];
        return {{a,b,c},s.p[a],s.p[b],s.p[c]};
    }
    static V normal(const Face& f){return cross(f.b-f.a,f.c-f.a);}
    static Pair direction(const Face& f,V d){
        V b=f.b-f.a,c=f.c-f.a,n=cross(b,c);
        double den=dot(n,n);
        if(!den)return {};
        return {float(dot(cross(d,c),n)/den),float(dot(cross(b,d),n)/den)};
    }
    static Band empty(){
        constexpr double inf=std::numeric_limits<double>::infinity();
        return {inf,-inf};
    }
    static void include(Band& b,double y){b.lo=std::min(b.lo,y);b.hi=std::max(b.hi,y);}
    // Intersection of a projected triangle with a vertical line, in metres.
    static Band slice(const Face& f,double x){
        Band y=empty();
        auto edge=[&](V a,V b){
            if(a.x==b.x||x<std::min(a.x,b.x)||x>std::max(a.x,b.x))return;
            include(y,a.y+(x-a.x)*(b.y-a.y)/(b.x-a.x));
        };
        edge(f.a,f.b);edge(f.b,f.c);edge(f.c,f.a);
        return y;
    }
    // One wave in local rest coordinates, with the same independent grain
    // as the long hair. Neither key depends on the eye or the current pose.
    Pair tint(double x,double y)const{
        return {float(2*sample(key,7)-1),float(std::sin(2*pi*x+std::sin(2*pi*y)))};
    }
    static double edgeFade(double radius){
        double a=std::max(0.,1-radius*radius);
        return a*a*(3-2*a);
    }
    // Carry fractional surface area across triangles, including very small
    // ones. Generate the densest prefix once, then thin by a separate rank.
    template<class Accept,class Emit>
    void scatter(const Surface& s,Accept accept,Emit emit){
        double sum=0;
        for(size_t i=0;i<s.ids.size();i+=3){
            Face f=face(s,i);
            if(!accept(f))continue;
            V n=normal(f);
            double area=norm(n)/2;
            if(!area)continue;
            sum+=area*1e4*(2*sites[1].mean)*scale;
            while(sum>=1){
                sum-=1;++key;
                double r=std::sqrt(sample(key,2)),u=r*(1-sample(key,3)),w=r-u;
                V p=f.a+(f.b-f.a)*u+(f.c-f.a)*w;
                emit(f,p,n*(.5/area),Pair{float(u),float(w)});
            }
        }
    }
    void forehead(){
        Band width=empty(),height=empty();
        for(V p:brows.p){include(width,std::abs(p.x));include(height,p.y);}
        const double span=width.hi-width.lo,travel=height.hi-height.lo;
        // Use the old silhouette only as a 2D stencil. Its plastic depth
        // never enters the root, the normal or the expression trajectory.
        auto profile=[&](double x){
            Band y=empty();
            for(size_t i=0;i<brows.ids.size();i+=3){
                Band q=slice(face(brows,i),x);
                if(q.lo<=q.hi){include(y,q.lo);include(y,q.hi);}
            }
            return y;
        };
        std::vector<Face> front;
        auto relevant=[&](const Face& f){
            return std::min({f.a.y,f.b.y,f.c.y})<=height.hi+travel&&
                   std::max({f.a.y,f.b.y,f.c.y})>=height.lo-travel&&
                   std::min({f.a.x,f.b.x,f.c.x})<=width.hi&&
                   std::max({f.a.x,f.b.x,f.c.x})>=-width.hi&&
                   std::max({f.a.z,f.b.z,f.c.z})<0&&normal(f).z<0;
        };
        const auto& s=skin[0];
        for(size_t i=0;i<s.ids.size();i+=3){
            auto f=face(s,i);
            if(relevant(f))front.push_back(f);
        }
        scatter(s,relevant,[&](const Face& f,V p,V,Pair){
            if(p.y<height.lo||p.y>height.hi||std::abs(p.x)<width.lo||std::abs(p.x)>width.hi)return;
            Band y=profile(p.x);
            if(y.lo>=y.hi||p.y<y.lo||p.y>y.hi)return;
            double side=p.x<0?-1:1,x=(std::abs(p.x)-width.lo)/span;
            double h=(p.y-y.lo)/(y.hi-y.lo);
            // Thickness of an elliptical section, zero at either outline.
            if(sample(key,11)>=2*std::sqrt(h*(1-h)))return;
            // Follow the arch, with ascending inner hairs and opposing
            // upper and lower rows that merge towards the temple.
            double half=(y.hi-y.lo)/2;
            double a=std::max(width.lo,std::abs(p.x)-half);
            double b=std::min(width.hi,std::abs(p.x)+half);
            auto l=profile(a*side),r=profile(b*side);
            double slope=(l.lo<=l.hi&&r.lo<=r.hi)?(r.hi+r.lo-l.hi-l.lo)/(2*(b-a)):0;
            double rise=(1-x)*std::exp(-x*span/(y.hi-y.lo));
            V d{side*(1-rise),slope+rise+(1-2*h)*(1-x),0};
            unsigned start=unsigned(spans.size());
            double nearest=std::numeric_limits<double>::infinity();
            Ids owner{};
            for(const auto& section:front){
                auto ys=slice(section,p.x);
                if(ys.lo>=ys.hi)continue;
                V e=section.b-section.a,g=section.c-section.a;
                double det=e.x*g.y-e.y*g.x;
                double u=((p.x-section.a.x)*g.y-(p.y-section.a.y)*g.x)/det;
                double w=((p.y-section.a.y)*e.x-(p.x-section.a.x)*e.y)/det;
                double z=section.a.z+e.z*u+g.z*w;
                if(ys.lo<=p.y&&ys.hi>=p.y&&z<nearest){nearest=z;owner=section.v;}
                double mid=(ys.lo+ys.hi)/2-p.y;
                spans.push_back({section.v,float(ys.lo-p.y),{float(u),float(w)},
                    {float(-g.x/det),float(e.x/det)},direction(section,d),float(ys.hi-p.y),
                    float(z+mid*(g.z*e.x-e.z*g.x)/det)});
            }
            if(owner!=f.v){spans.resize(start);return;} // exclude the inside of the orbit
            std::sort(spans.begin()+start,spans.end(),[](auto& i,auto& j){return i.depth<j.depth;});
            double length=.010*(1-x*x)*(1-h*sample(key,5)/2);
            roots.push_back({{start,unsigned(spans.size()),0},p.x<0?browLeft:browRight,
                {},{},float(length),float(std::atan2(half,length)),tint(x,h)});
        });
    }
    // Find the clear vertical aperture at each column of the animated lid.
    // The socket and cheek overlap the shell at both corners. Occluders
    // are triangles in front of the blink axis, never the eyeball itself.
    template<class Add>
    void eyelashes(V pivot,Add add){
        Band eyeY=empty();
        for(const auto& lid:lids)for(unsigned j=0;j<lid.row;j++)include(eyeY,lid.p[j].y);
        std::vector<Face> rim;
        for(const auto* s:{&skin[0],&skin[2]})for(size_t i=0;i<s->ids.size();i+=3){
            auto f=face(*s,i);
            if(std::max({f.a.y,f.b.y,f.c.y})>=eyeY.lo&&std::min({f.a.y,f.b.y,f.c.y})<=eyeY.hi&&
               std::max({f.a.z,f.b.z,f.c.z})<=pivot.z)rim.push_back(f);
        }
        auto opening=[&](double x){
            std::vector<Band> spansY;
            for(const auto& f:rim){
                Band q=slice(f,x);
                if(q.lo<q.hi)spansY.push_back(q);
            }
            std::sort(spansY.begin(),spansY.end(),[](Band a,Band b){return a.lo<b.lo;});
            Band clear{eyeY.lo,eyeY.lo};
            double from=eyeY.lo;
            auto gap=[&](double to){
                if(to-from>clear.hi-clear.lo)clear={from,to};
            };
            for(auto q:spansY){
                gap(std::min(eyeY.hi,q.lo));
                from=std::max(q.hi,from);
            }
            gap(eyeY.hi);
            return clear;
        };
        // The rolling shell starts behind the upper fold. Locate the
        // exposed edge on the front surface, including the width of each
        // row. Use the moving shell wherever it already forms the contour.
        auto margin=[&](V root,double rowRise){
            Band slit=opening(root.x);
            if(slit.hi<=slit.lo||root.y<=slit.hi)return root;
            V edge{root.x,std::min(root.y,slit.hi+rowRise),root.z};
            for(const auto& face:rim){
                V b=face.b-face.a,c=face.c-face.a,d=edge-face.a;
                double det=b.x*c.y-b.y*c.x;
                if(!det)continue;
                double u=(d.x*c.y-d.y*c.x)/det,w=(b.x*d.y-b.y*d.x)/det;
                if(u>=0&&w>=0&&u+w<=1)edge.z=std::min(edge.z,face.a.z+u*b.z+w*c.z);
            }
            return edge;
        };
        for(const auto& lid:lids){
            size_t firstRoot=roots.size();
            const auto& p=lid.p;
            std::vector<double> arc(lid.row),gap;
            for(unsigned j=0;j<lid.row;j++){
                auto slit=opening(p[j].x);
                gap.push_back(slit.hi-slit.lo);
                if(j)arc[j]=arc[j-1]+(gap[j]&&gap[j-1]?norm(p[j]-p[j-1]):0);
            }
            if(!arc.back())throw std::runtime_error("Lara17 eyelid has no visible margin");
            double widest=*std::max_element(gap.begin(),gap.end());
            const unsigned rows=lid.upper?6:4;
            const unsigned total=unsigned(std::lround(scale*(lid.upper?160:80)));
            for(unsigned i=0;i<total;i++){
                ++key;
                double x=(i+.5)/total;
                double distance=x*arc.back();
                auto it=std::upper_bound(arc.begin(),arc.end(),distance);
                unsigned j=unsigned(it-arc.begin())-1;
                double u=(distance-arc[j])/(arc[j+1]-arc[j]);
                double w=((i%rows)+sample(key,3))/rows;
                // Same diagonal and winding as the exported 64x18 shell.
                unsigned b=j+(u>=w?1:lid.row),c=j+lid.row+1;
                Face f{{lid.first+j,lid.first+b,lid.first+c},p[j],p[b],p[c]};
                Pair bary{float(std::abs(u-w)),float(std::min(u,w))};
                double fan=(p[j].x-p[lid.row/2].x)/std::abs(p[0].x-p[lid.row/2].x);
                double width=std::lerp(gap[j],gap[j+1],u)/widest;
                double length=(lid.upper?.00747:.00556)*std::sqrt(width);
                double angle=std::atan2(std::abs(p[j].y-pivot.y),pivot.z-p[j].z);
                unsigned site=lash;
                if(lid.upper){
                    V root=f.a+(f.b-f.a)*bary[0]+(f.c-f.a)*bary[1];
                    V edge=margin(root,root.y-std::lerp(p[j].y,p[j+1].y,u));
                    // Encode in an orthonormal frame of this lid triangle.
                    // Rebuild it from finalSkin so the entire fan rotates
                    // with the blink, independently of the camera and pose.
                    V ab=f.b-f.a,n=normal(f);
                    if(!norm(ab)||!norm(n))continue;
                    V xAxis=ab*(1/norm(ab)),zAxis=n*(1/norm(n)),yAxis=cross(zAxis,xAxis);
                    auto local=[&](V d){
                        return Axis{float(dot(d,xAxis)),float(dot(d,yAxis)),float(dot(d,zAxis))};
                    };
                    site=upperBase+unsigned(upper.size());
                    upper.push_back({local(edge-root),local({fan,0,-1}),local({0,1,0})});
                }
                roots.push_back({f.v,site,bary,direction(f,{fan,lid.upper?1.:-1.,0}),
                    float(length),float(angle*(1+sample(key,5))),tint(x,w)});
            }
            add(firstRoot);
        }
    }
    void underarm(unsigned joint,V shoulder){
        const auto& s=skin[0];
        // Follow the lower seam between the thorax and this humerus. The
        // opposite half of the same seam goes over the shoulder cap.
        Points seam;
        for(size_t i=0;i<s.ids.size();i+=3){
            auto f=face(s,i);
            bool arm=false,trunk=false;
            for(auto j:f.v){arm|=s.joint[j]==joint;trunk|=s.joint[j]==1;}
            if(arm&&trunk)for(auto j:f.v)seam.push_back(s.p[j]);
        }
        if(seam.empty())throw std::runtime_error("Missing Lara17 axillary crease");
        double bottom=std::min_element(seam.begin(),seam.end(),[](V a,V b){return a.y<b.y;})->y;
        double radius=(shoulder.y-bottom)/2;
        V center{};unsigned count=0;
        Band z=empty();
        for(auto p:seam)if(p.y<bottom+radius){include(z,p.z);center=center+p;++count;}
        if(!count||z.lo>=z.hi)throw std::runtime_error("Invalid Lara17 axillary span");
        center=center*(1./count);
        center.z=(z.lo+z.hi)/2;
        // Retain the inner half of the elliptical field. Both axes
        // scale by sqrt(1/2), preserving the shape of the measured vault.
        auto local=[&](V p){
            V d=p-center;
            return V{d.x/radius,d.y/radius,2*d.z/(z.hi-z.lo)}*std::sqrt(2.);
        };
        auto jointAt=[&](unsigned j){return s.joint[j]==1||s.joint[j]==joint;};
        scatter(s,[&](const Face& f){
            return std::any_of(f.v.begin(),f.v.end(),jointAt)&&
                std::min({f.a.y,f.b.y,f.c.y})<=center.y+radius&&
                std::max({f.a.y,f.b.y,f.c.y})>=center.y-radius&&
                std::min({f.a.z,f.b.z,f.c.z})<=z.hi&&std::max({f.a.z,f.b.z,f.c.z})>=z.lo;
        },[&](const Face& f,V p,V n,Pair uv){
            V q=local(p);
            double coverage=edgeFade(norm(q));
            if(sample(key,5)>=coverage||n.y>std::abs(n.x))return;
            // Down both walls of the fold, fanning from the vault.
            double grain=2*sample(key,11)-1;
            V d{n.x, -1, q.z+grain};
            double length=std::lerp(.010,.050,coverage*sample(key,13))/2;
            roots.push_back({f.v,axilla,uv,direction(f,d),float(length),
                float(grain*pi/2),tint((q.z+1)/2,q.y)});
        });
    }
    void mons(V hip,V waist){
        const auto& s=skin[1];
        // The central ring of the nine leg samples is shared by index.
        // Its low point locates the crotch, and the hip axes bound the sides.
        double base=waist.y;
        for(auto p:s.p)if(p.x==0)base=std::min(base,p.y);
        if(!(base<waist.y&&hip.x>0))throw std::runtime_error("Invalid Lara17 pelvic landmarks");
        // Lower the stencil in bind space by the requested 20 mm.
        // Re-sample the curved underside instead of translating follicles
        // below the skin. Reject the thigh side of the inguinal crease.
        constexpr double descent=.020;
        const double top=waist.y-descent,tip=base-descent;
        scatter(s,[&](const Face& f){
            return std::min({f.a.y,f.b.y,f.c.y})<=top&&std::max({f.a.y,f.b.y,f.c.y})>=tip&&
                std::min({f.a.z,f.b.z,f.c.z})<hip.z&&
                std::any_of(f.v.begin(),f.v.end(),[&](unsigned i){return s.joint[i]==0;});
        },[&](const Face& f,V p,V n,Pair uv){
            double y=(p.y-tip)/(top-tip),x=p.x/hip.x;
            if(y<=0||y>=1||std::abs(x)>=y||p.z>=hip.z)return;
            if(std::hypot(std::min(n.y,0.),std::min(n.z,0.))<std::abs(n.x))return;
            double pelvic=(s.joint[f.v[0]]==0?1-uv[0]-uv[1]:0)+
                          (s.joint[f.v[1]]==0?uv[0]:0)+(s.joint[f.v[2]]==0?uv[1]:0);
            if(pelvic<1-pelvic)return;
            // Distance to the two groin lines and to the upper edge.
            double inside=std::min(y-std::abs(x),1-y);
            double coverage=edgeFade(1-std::sqrt(2*inside));
            if(sample(key,5)>=coverage)return;
            double grain=2*sample(key,11)-1;
            V d{grain-x,n.z,-n.y}; // follow the meridian around the underside
            double length=std::lerp(.010,longest,coverage*sample(key,13));
            roots.push_back({f.v,pelvis,uv,direction(f,d),float(length),
                float(grain*pi),tint((x+1)/2,y)});
        });
    }
    template<class Joint>
    HairGroom build(const Scalp& hair,Joint pivot,V eye){
        if(brows.p.empty()||lids.size()!=4)throw std::runtime_error("Missing Lara17 facial hair landmarks");
        scale=double(hair.drawCount(4))/hair.drawCount(2);
        // Rank each region independently. Halton base 17 is coprime to
        // both lash row counts and to the sampling bases 2,3,5,7,11,13.
        // The next density only appends roots. No surviving rank changes.
        std::array<std::vector<Strand>,5> layers;
        auto append=[&](size_t start){
            std::vector<std::pair<double,size_t>> order;
            for(size_t i=start;i<roots.size();i++)order.emplace_back(sample(unsigned(i+1),17),i);
            std::sort(order.begin(),order.end());
            size_t next=0;
            for(unsigned k=0;k<layers.size();k++){
                size_t end=size_t(std::lround(double(order.size())*hair.drawCount(k)/hair.drawCount(4)));
                while(next<end)layers[k].push_back(roots[order[next++].second]);
            }
        };
        forehead();
        if(spans.empty())throw std::runtime_error("Missing Lara17 forehead");
        append(0);
        eyelashes(eye,append);
        for(unsigned arm:{7u,13u}){
            size_t first=roots.size();
            underarm(arm,pivot(arm));append(first);
        }
        size_t first=roots.size();
        mons(pivot(10),pivot(0));append(first);
        roots.clear();
        for(unsigned k=0;k<layers.size();k++){
            roots.insert(roots.end(),layers[k].begin(),layers[k].end());
            counts[k]=unsigned(roots.size());
        }
        return std::move(static_cast<HairGroom&>(*this));
    }
};
}
