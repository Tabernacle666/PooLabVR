#pragma once
#include "../../src/core/HairGuides.h"
#include <numeric>

// Offline only. Build the five sets in the actual skin frame and store
// their contact neighbours, follicle assignments and transfer indices.
namespace OASIS::Hair02 {
inline void bakeGuides(Scalp& s,const std::vector<V>& skin,const std::vector<Root>& seeds,
                       const std::filesystem::path& path){
    using Bank=GuideBank;
    using Entry=Bank::Entry;
    using C=HairClips;
    if(s.guides.size()!=Bank::reference)throw std::runtime_error("Unexpected reference guides");
    auto at=[&](const Root& r){
        V a=skin[r.v[0]];
        return a+(skin[r.v[1]]-a)*r.u+(skin[r.v[2]]-a)*r.w;
    };
    auto sq=[](V d){return C::dot(d,d);};
    std::vector<V> sites;
    for(auto& r:seeds)sites.push_back(at(r));
    std::vector<V> centers;
    for(auto& r:s.guides)centers.push_back(at(r));
    std::array<std::vector<unsigned>,Bank::levels> ids;
    // Thin the reference by farthest insertion, starting at the apex.
    // Retain the original indexing at the middle and both higher levels.
    auto highest=std::max_element(centers.begin(),centers.end(),[](V a,V b){return a.y<b.y;});
    unsigned start=unsigned(highest-centers.begin());
    std::vector<double> minD(centers.size(),std::numeric_limits<double>::max());
    for(unsigned k=0;k<Bank::middle;k++){
        if(k)ids[k]=ids[k-1];
        while(ids[k].size()<Bank::sizes[k]){
            ids[k].push_back(start);
            for(unsigned i=0;i<centers.size();i++)minD[i]=std::min(minD[i],sq(centers[i]-centers[start]));
            start=unsigned(std::max_element(minD.begin(),minD.end())-minD.begin());
        }
    }
    minD.assign(sites.size(),std::numeric_limits<double>::max());
    auto insert=[&](V q){
        for(unsigned i=0;i<sites.size();i++)minD[i]=std::min(minD[i],sq(sites[i]-q));
    };
    for(auto q:centers)insert(q);
    while(centers.size()<Bank::capacity){
        unsigned i=unsigned(std::max_element(minD.begin(),minD.end())-minD.begin());
        V q=sites[i],d=q-s.headCenter;
        s.origins.push_back({C::dot(d,s.headX),C::dot(d,s.headY),C::dot(d,s.headZ)});
        s.guides.push_back(seeds[i]);s.guides.back().guide=unsigned(centers.size());
        s.reach.push_back(float(std::sqrt(minD[i])));
        centers.push_back(q);insert(q);
    }
    for(unsigned k=Bank::middle;k<Bank::levels;k++){
        ids[k].resize(Bank::sizes[k]);std::iota(ids[k].begin(),ids[k].end(),0u);
    }
    auto write=[](std::ofstream& out,const auto* data,size_t n){
        out.write(reinterpret_cast<const char*>(data),std::streamsize(n*sizeof(*data)));
    };
    for(unsigned k=0;k<Bank::levels;k++){
        const unsigned n=Bank::sizes[k];
        Bank::Set set;
        auto& records=set.headers;
        const unsigned maps=(2+Scalp::levels)*n;
        records.resize(maps+Bank::levels*n);
        for(auto id:ids[k])set.guides.push_back(s.guides[id]);
        // Balanced three-axis tree for the seven complete populations.
        std::vector<unsigned> tree(n);
        std::iota(tree.begin(),tree.end(),0u);
        auto comp=[](V v,unsigned axis){return axis==0?v.x:axis==1?v.y:v.z;};
        auto point=[&](unsigned g){return centers[ids[k][g]];};
        auto divide=[&](auto&& self,unsigned a,unsigned b,unsigned axis)->void{
            if(a>=b)return;
            unsigned m=(a+b)/2;
            std::nth_element(tree.begin()+a,tree.begin()+m,tree.begin()+b,[&](unsigned x,unsigned y){
                double u=comp(point(x),axis),v=comp(point(y),axis);
                return u==v?x<y:u<v;
            });
            self(self,a,m,(axis+1)%3);self(self,m+1,b,(axis+1)%3);
        };
        divide(divide,0,n,0);
        auto find=[&](V q){
            double best=std::numeric_limits<double>::max();
            unsigned id=0;
            auto search=[&](auto&& self,unsigned a,unsigned b,unsigned axis)->void{
                if(a>=b)return;
                unsigned m=(a+b)/2,g=tree[m],next=(axis+1)%3;
                V d=q-point(g);double dist=sq(d),side=comp(d,axis);
                if(dist<best||(dist==best&&g<id)){best=dist;id=g;}
                if(side<0)self(self,a,m,next);else self(self,m+1,b,next);
                if(side*side<=best){
                    if(side<0)self(self,m+1,b,next);else self(self,a,m,next);
                }
            };
            search(search,0,n,0);
            return id;
        };
        std::vector<float> radius(n);
        for(unsigned i=0;i<sites.size();++i){
            auto g=find(sites[i]);
            for(unsigned bit=0;bit<3;bit++)records[g][bit]+=(seeds[i].guide>>bit)&1u;
            radius[g]=std::max(radius[g],float(norm(sites[i]-point(g))));
        }
        // The original 878 retain their physical masses and contacts.
        if(k==Bank::middle)for(unsigned g=0;g<n;g++){
            for(unsigned bit=0;bit<3;bit++)records[g][bit]=s.massCounts[g][bit];
            radius[g]=s.reach[g];
        }
        for(unsigned g=0;g<n;g++){
            records[g][3]=ids[k][g];
            set.guides[g].guide=std::bit_cast<unsigned>(radius[g]);
            records[n+g]={unsigned(records.size()),0,maps+g*Bank::levels,0};
            for(unsigned h=0;h<n;h++)if(g!=h&&norm(point(g)-point(h))<radius[g]+radius[h]){
                records.push_back({h,0,0,0});++records[n+g][1];
            }
            for(unsigned old=0;old<Bank::levels;old++){
                unsigned match=0;
                double best=std::numeric_limits<double>::max();
                for(unsigned j=0;j<ids[old].size();++j){
                    double d=sq(centers[ids[old][j]]-point(g));
                    if(d<best){best=d;match=j;}
                }
                unsigned source=ids[old][match];
                records[maps+g*Bank::levels+old]={match,source,std::bit_cast<unsigned>(s.guides[source].drop),0};
            }
        }
        for(auto& root:s.roots){
            unsigned g=k==Bank::middle?root.guide:find(at(root));
            if(!records[g][2]||!radius[g])throw std::runtime_error("Unpopulated simulation guide");
            set.owner.push_back(uint16_t(g));
        }
        std::ofstream out(Bank::file(path,k),std::ios::binary);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        Entry h{Bank::version,n,unsigned(set.owner.size()),unsigned(records.size())};
        write(out,&h,1);write(out,set.guides.data(),n);
        write(out,records.data(),records.size());write(out,set.owner.data(),set.owner.size());
        std::cout<<n<<" guides, "<<set.owner.size()<<" follicles baked\n"<<std::flush;
    }
    // A single set of accessory dimensions and capture points. Preserve
    // the original reference landmarks when fitting the additional roots.
    C clips;clips.build(s,Bank::reference);
    auto name=path;name.replace_extension(".clips");
    std::ofstream out(name,std::ios::binary);
    out.exceptions(std::ios::failbit|std::ios::badbit);
    Entry h{Bank::version,Bank::capacity,HairStyle::FitCount,unsigned(clips.mesh.size())};
    write(out,&h,1);
    for(auto r:clips.ranges){
        Entry range{r.first,r.count,r.held,0};write(out,&range,1);
    }
    // The triangle list repeats tube vertices six times. Index the
    // exact float records on disk only, leaving the existing draw intact.
    static_assert(sizeof(C::Vertex)==32);
    std::map<std::array<uint32_t,8>,unsigned> byVertex;
    std::vector<C::Vertex> vertices;
    std::vector<uint32_t> index;
    for(auto v:clips.mesh){
        auto key=std::bit_cast<std::array<uint32_t,8>>(v);
        auto [it,added]=byVertex.emplace(key,unsigned(vertices.size()));
        if(added)vertices.push_back(v);
        index.push_back(it->second);
    }
    uint32_t unique=unsigned(vertices.size());
    write(out,&unique,1);write(out,vertices.data(),vertices.size());write(out,index.data(),index.size());
    for(size_t j=0;j<clips.paths.size();j+=C::samples){
        auto* f=clips.paths.data()+j;
        uint8_t count=f[0].w?uint8_t(f[1].w+1):0;
        if(count>1&&count<=C::samples)f[count-1]=f[C::samples-1];
        else if(count)throw std::runtime_error("Invalid guide attachment");
        write(out,&count,1);write(out,f,count);
    }
}
}
