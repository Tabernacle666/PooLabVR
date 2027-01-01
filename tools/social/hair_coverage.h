#pragma once
#include "../../src/core/HairClips.h"
#include <iostream>

namespace OASIS::Hair02 {
// Geometric coverage, independent of lighting and pixel filtering. Rebuild
// the first dry, loose edge of the reset pose, before the contact solve.
// shapeCrown leaves both of these nodes untouched. Later lengths are
// deliberately excluded so they can't hide a hole at the roots.
inline void measureCoverage(const Scalp& hair,const std::vector<V>& skin,double pitch){
    auto dot=HairClips::dot;
    auto unit=HairClips::unit;
    auto point=[&](const Root& r){
        V a=skin[r.v[0]];
        return a+(skin[r.v[1]]-a)*r.u+(skin[r.v[2]]-a)*r.w;
    };
    struct Edge {V a,b;double radius;unsigned mode;};
    std::vector<Edge> edges;
    double turn=norm(skin[hair.right]-skin[hair.left])*.5;
    for(unsigned i=0;i<hair.roots.size();++i){
        auto r=hair.roots[i];
        unsigned g=r.guide&0x1fffffffu;
        auto guide=hair.guides[g];
        V origin=point(guide),a=skin[guide.v[0]];
        V n=unit(cross(skin[guide.v[1]]-a,skin[guide.v[2]]-a));
        V parted=hair.headX*(dot(origin-hair.headCenter,hair.headX)<0?-1:1);
        V comb=unit(n+parted+hair.headZ),axis=unit({comb.x,0,comb.z});
        double start=std::atan2(comb.y,std::hypot(comb.x,comb.z));
        double ds=guide.drop/(Scalp::pointsPerGuide-1);
        double angle=start-ds/turn;
        V step=axis*(turn*(std::sin(start)-std::sin(angle)));
        step.y=turn*(std::cos(angle)-std::cos(start));
        V along=unit(step);
        along=along-n*dot(along,n);
        auto emit=[&](V q,unsigned mode,unsigned layer){
            V delta=q-origin;
            if(layer)delta=cross(n,delta)*(layer==1?1:-1);
            V flat=delta-along*dot(delta,along);
            flat=flat-n*dot(flat,n);
            V loft=flat+n*std::sqrt(std::max(0.,dot(delta,delta)-dot(flat,flat)));
            edges.push_back({q,origin+step+loft,r.diameter*.5,mode});
        };
        if(r.guide&(1u<<30))emit(point(r),HairStyle::None,0);
        for(unsigned layer=0;layer<hair.infill.size();++layer){
            auto extra=hair.infill[layer][i];
            if(!extra.group)continue;
            r.u=extra.u;r.w=extra.w;
            emit(point(r),extra.group,layer+1);
        }
    }
    // Per view, keep the frontmost clipped scalp triangle at each sample.
    // Record the earliest slider setting covering this point, never the sum
    // of projected areas. All projected distances below are in sample units.
    auto view=[&](const char* label,V eye,V x){
        V y=cross(eye,x);
        auto local=[&](V p){
            V d=(p-hair.headCenter)*(1/pitch);
            return V{dot(d,x),dot(d,y),dot(d,eye)};
        };
        double extent=0;
        for(auto& t:hair.patches)for(auto v:t.v)extent=std::max(extent,norm(skin[v]-hair.headCenter));
        int half=int(std::ceil(extent/pitch)),size=half*2;
        std::vector<float> depth(size_t(size)*size,-std::numeric_limits<float>::infinity());
        std::vector<unsigned char> first(depth.size(),HairStyle::Full+1);
        auto index=[&](int x,int y){return size_t(y+half)*size+x+half;};
        auto low=[&](double v){return std::max(-half,int(std::floor(v)));};
        auto high=[&](double v){return std::min(half-1,int(std::ceil(v)));};
        for(auto& t:hair.patches){
            auto vertex=[&](V w){return local(skin[t.v[0]]*w.x+skin[t.v[1]]*w.y+skin[t.v[2]]*w.z);};
            V a=vertex(t.a),b=vertex(t.b),c=vertex(t.c),u=b-a,v=c-a;
            double det=u.x*v.y-u.y*v.x;
            if(det<=0)continue;
            for(int j=low(std::min({a.y,b.y,c.y}));j<=high(std::max({a.y,b.y,c.y}));++j)
            for(int k=low(std::min({a.x,b.x,c.x}));k<=high(std::max({a.x,b.x,c.x}));++k){
                double dx=k+.5-a.x,dy=j+.5-a.y;
                double s=(dx*v.y-dy*v.x)/det,tb=(dy*u.x-dx*u.y)/det;
                if(s>=0&&tb>=0&&s+tb<=1){
                    auto& z=depth[index(k,j)];
                    z=std::max(z,float(a.z+s*u.z+tb*v.z));
                }
            }
        }
        // Scan the major axis of the projected ribbon, testing distance,
        // depth and both ends exactly on the sample grid.
        for(auto& edge:edges){
            V a=local(edge.a),b=local(edge.b);
            bool swap=std::abs(b.x-a.x)<std::abs(b.y-a.y);
            if(swap){std::swap(a.x,a.y);std::swap(b.x,b.y);}
            if(a.x>b.x)std::swap(a,b);
            V d=b-a;
            if(!d.x)continue;
            double len2=d.x*d.x+d.y*d.y,r=edge.radius/pitch,w=r*std::sqrt(len2)/d.x;
            for(int k=low(a.x-r);k<=high(b.x+r);++k){
                double dx=k+.5-a.x,mid=a.y+dx*d.y/d.x;
                for(int j=low(mid-w);j<=high(mid+w);++j){
                    double dy=j+.5-a.y,t=(dx*d.x+dy*d.y)/len2;
                    double side=dy*d.x-dx*d.y;
                    if(t<0||t>1||side*side>r*r*len2)continue;
                    auto id=swap?index(j,k):index(k,j);
                    if(a.z+t*d.z>=depth[id]&&edge.mode<first[id])first[id]=(unsigned char)edge.mode;
                }
            }
        }
        size_t total=0,hit[HairStyle::Full+2]{};
        for(size_t i=0;i<depth.size();++i)if(std::isfinite(depth[i])){++total;++hit[first[i]];}
        std::cout<<label<<" samples "<<total;
        size_t sum=0;
        for(unsigned mode=0;mode<=HairStyle::Full;++mode){
            sum+=hit[mode];
            std::cout<<" "<<HairStyle::covers[mode]<<" "<<100.*sum/total<<"%";
        }
        std::cout<<std::endl;
    };
    std::cout<<"Loose reset, first edge, nominal diameter, central density, sample pitch "<<pitch*1e6<<" um\n";
    for(unsigned mode=0;mode<=HairStyle::Full;++mode)
        std::cout<<HairStyle::covers[mode]<<" "<<hair.drawCount(2,mode)<<" roots\n";
    view("top",hair.headY,hair.headX);
    view("front",hair.headZ*(-1),hair.headX);
    view("left",hair.headX*(-1),hair.headZ);
    view("right",hair.headX,hair.headZ);
    view("back",hair.headZ,hair.headX);
}
}
