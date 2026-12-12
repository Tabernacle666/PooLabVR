// Discrete DAG cuts and spatial partitions: adapted from the pinned Vulkan
// ForestBlas.cpp and ForestTlas.cpp. No per-frame CPU instance classification.
#include "ForestCuts.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace OASIS::Forest {
namespace {
void Check(bool condition,const char* why){if(!condition)throw std::runtime_error(why);}
uint32_t PartitionAxis(float value,float origin,double span,uint32_t side){
    const double normalized=std::clamp((double(value)-double(origin))/span,0.0,1.0);
    return std::min(side-1u,uint32_t(normalized*double(side)));
}
}
Cuts BuildCuts(const Catalog& catalog,const Residency& residency){
    Check(catalog.modelCount>0&&catalog.modelCount<=ModelSlots,"forest model demand ABI");
    Cuts result;
    result.models.resize(catalog.modelCount);
    result.groupGeometry.assign(catalog.groups.size(),Invalid);
    for(uint32_t species=0;species<catalog.modelCount;++species){
        auto& sp=result.models[species];sp.first=uint32_t(result.variants.size());
        uint32_t depth=0;bool found=false;
        float lo[3]{1e30f,1e30f,1e30f},hi[3]{-1e30f,-1e30f,-1e30f};
        for(const auto& geo:catalog.geometry)if(geo.species==species&&geo.pad[1]==0){
            found=true;
            for(int d=0;d<3;++d){lo[d]=std::min(lo[d],geo.center[d]-geo.radius);hi[d]=std::max(hi[d],geo.center[d]+geo.radius);}
            if(geo.pad[1]==0)for(uint32_t g=geo.firstGroup;g<geo.firstGroup+geo.groupCount;++g){depth=std::max(depth,catalog.groups[g].depth);sp.groups.push_back(g);}
        }
        if(!found)Check(false,"BLAS species geometry missing");
        float radius2=0;
        for(int d=0;d<3;++d){const float e=(hi[d]-lo[d])*.5f;radius2+=e*e;}
        sp.sphere={(hi[0]+lo[0])*.5f,(hi[1]+lo[1])*.5f,(hi[2]+lo[2])*.5f,std::sqrt(radius2)};
        // A level cut is the actual DAG cut, not simply all clusters in
        // one depth. Retain terminal branches that stopped simplifying.
        // Coarse to fine; remove identical cuts.
        for(int level=int(depth)+1;level>=0;--level){
            Variant v;v.species=species;v.level=uint32_t(level);
            for(const auto& geo:catalog.geometry)if(geo.species==species&&geo.pad[1]==0){
                for(uint32_t g=geo.firstGroup;g<geo.firstGroup+geo.groupCount;++g){
                    const auto& group=catalog.groups[g];
                    if(group.depth<uint32_t(level)&&group.error!=std::numeric_limits<float>::max())continue;
                    bool used=false;
                    for(uint32_t j=0;j<group.clusterCount;++j){
                        const auto id=group.firstCluster+j;const auto& cluster=catalog.clusters[id];
                        if(cluster.refinedGroup!=Invalid){
                            const auto& generating=catalog.groups[cluster.refinedGroup];
                            if(generating.depth>=uint32_t(level)||generating.error==std::numeric_limits<float>::max())continue;
                            v.error=std::max(v.error,generating.error);
                        }
                        v.clusters.push_back(id);used=true;
                    }
                    if(used)v.groups.push_back(g);
                }
            }
            if(v.clusters.empty())Check(false,"Empty discrete cluster DAG cut");
            if(result.variants.size()>sp.first&&result.variants.back().clusters==v.clusters)continue;

            result.variants.push_back(std::move(v));
        }
        sp.count=uint32_t(result.variants.size())-sp.first;
        Check(sp.count&&result.variants.back().error==0.f,"forest reference cut missing");
        for(auto g:result.variants[sp.first].groups)Check(residency.Table()[g].Loaded(),"forest terminal cut not resident");
        constexpr float inf=std::numeric_limits<float>::infinity();
        for(int d=0;d<3;++d){sp.bounds.lo[d]=inf;sp.bounds.hi[d]=-inf;}
        for(uint32_t gi=0;gi<catalog.geometry.size();++gi){
            const auto& geo=catalog.geometry[gi];if(geo.species!=species)continue;
            for(uint32_t g=geo.firstGroup;g<geo.firstGroup+geo.groupCount;++g){
                Check(result.groupGeometry.at(g)==Invalid,"forest group geometry duplicated");
                result.groupGeometry[g]=gi;
                const auto& group=catalog.groups[g];
                for(uint32_t k=0;k<group.clusterCount;++k){
                    const auto& cluster=catalog.clusters.at(group.firstCluster+k);
                    for(uint32_t j=0;j<cluster.vertexCount;++j){
                        const auto& p=catalog.vertices.at(cluster.firstVertex+j).position;
                        for(int d=0;d<3;++d){
                            sp.bounds.lo[d]=std::min(sp.bounds.lo[d],p[d]);
                            sp.bounds.hi[d]=std::max(sp.bounds.hi[d],p[d]);
                        }
                    }
                }
            }
        }
        for(int d=0;d<3;++d)Check(sp.bounds.lo[d]<=sp.bounds.hi[d],"forest model bounds");
    }
    for(uint32_t species=0;species<result.models.size();++species){
        auto& sp=result.models[species];if(sp.count<=1)continue;
        Variant v;v.species=species;v.merged=true;
        sp.mergedIndex=uint32_t(result.variants.size());result.variants.push_back(std::move(v));
    }
    Check(std::find(result.groupGeometry.begin(),result.groupGeometry.end(),Invalid)==result.groupGeometry.end(),"forest hit material mapping");
    return result;
}
std::vector<std::array<uint32_t,4>> Cuts::Metadata()const{
    std::vector<std::array<uint32_t,4>> words(models.size()*4+variants.size());
    for(size_t i=0;i<models.size();++i){
        const auto& m=models[i];
        for(int d=0;d<4;++d)words[2*i][d]=std::bit_cast<uint32_t>(m.sphere[d]);
        words[2*i+1]={m.first,m.count,m.mergedIndex,0};
        const size_t bounds=models.size()*2+variants.size()+i*2;
        for(int d=0;d<4;++d){words[bounds][d]=std::bit_cast<uint32_t>(m.bounds.lo[d]);words[bounds+1][d]=std::bit_cast<uint32_t>(m.bounds.hi[d]);}
    }
    for(size_t i=0;i<variants.size();++i){
        const auto& v=variants[i];
        words[models.size()*2+i]={std::bit_cast<uint32_t>(v.error),0,v.level,uint32_t(v.clusters.size())};
    }
    return words;
}
std::vector<uint32_t> RefreshMergedCuts(const Catalog& catalog,Cuts& cuts,const Residency& residency,std::span<const uint32_t> hitCut){
    Check(hitCut.size()==catalog.groups.size(),"forest hit cut size");
    std::vector<uint32_t> changed;
    const auto& table=residency.Table();
    auto open=[&](uint32_t g){return table[g].Loaded()&&hitCut[g]!=0u;};
    for(const auto& sp:cuts.models){
        if(sp.mergedIndex==Invalid)continue;
        auto& v=cuts.variants[sp.mergedIndex];
        std::vector<uint32_t> cut,used;float error=0.f;
        for(auto g:sp.groups){
            if(!open(g))continue;
            const auto& group=catalog.groups[g];bool included=false;
            for(uint32_t j=0;j<group.clusterCount;++j){
                uint32_t id=group.firstCluster+j;const auto& c=catalog.clusters[id];
                if(c.refinedGroup!=Invalid){
                    if(open(c.refinedGroup))continue;
                    error=std::max(error,catalog.groups[c.refinedGroup].error);
                }
                cut.push_back(id);included=true;
            }
            if(included)used.push_back(g);
        }
        Check(!cut.empty(),"Merged BLAS empty resident DAG cut");
        if(v.clusters==cut)continue;
        v.clusters=std::move(cut);v.groups=std::move(used);v.error=error;
        changed.push_back(sp.mergedIndex);
    }
    return changed;
}

void MarkBlasRequests(const Cuts& cuts,std::span<uint32_t> requests,std::span<const uint32_t> demand){
    Check(demand.size()>=cuts.models.size(),"forest BLAS demand size");
    for(uint32_t model=0;model<cuts.models.size();++model){
        const auto& sp=cuts.models[model];if(!demand[model])continue;
        const uint32_t desired=demand[model]-1;
        Check(desired>=sp.first&&desired<sp.first+sp.count,"forest BLAS GPU demand");
        for(uint32_t i=sp.first;i<=desired;++i)for(auto g:cuts.variants[i].groups)requests[g]|=1u;
    }
}
std::vector<uint32_t> BuildHitLinks(const Catalog& catalog){
    std::vector<std::vector<uint32_t>> parents(catalog.groups.size());
    for(uint32_t g=0;g<catalog.groups.size();++g){
        const auto& group=catalog.groups[g];
        for(uint32_t j=0;j<group.clusterCount;++j){
            const auto finer=catalog.clusters.at(group.firstCluster+j).refinedGroup;
            if(finer!=Invalid)parents.at(finer).push_back(g);
        }
    }
    std::vector<uint32_t> links(catalog.groups.size()*2);
    for(uint32_t g=0;g<parents.size();++g){
        auto& p=parents[g];std::sort(p.begin(),p.end());p.erase(std::unique(p.begin(),p.end()),p.end());
        Check(links.size()+p.size()<Invalid,"forest hit link range");
        links[g*2]=uint32_t(links.size());links[g*2+1]=uint32_t(p.size());
        links.insert(links.end(),p.begin(),p.end());
    }
    return links;
}
HitFeedback ApplyFeedback(const Cuts& cuts,Residency& residency,std::span<const uint32_t> speciesDemand,
    std::span<const uint32_t> groupDemand,std::span<const uint32_t> hits,std::vector<uint32_t>& hitCut,
    std::span<const uint32_t> liveInteractiveGroups){
    Check(groupDemand.size()==residency.Table().size()&&hits.size()==groupDemand.size(),"forest GPU feedback range");
    std::vector<uint32_t> requests(groupDemand.begin(),groupDemand.end());
    MarkBlasRequests(cuts,requests,speciesDemand);
    HitFeedback feedback;
    for(size_t g=0;g<requests.size();++g){
        feedback.hitGroups+=(hits[g]&2u)!=0;feedback.eligibleGroups+=(hits[g]&1u)!=0;
        requests[g]&=hits[g]&1u;
    }
    residency.CompleteDemand(requests);
    feedback.cutChanged=hitCut!=requests;
    hitCut=requests;
    // Keep precisely the live/pending interactive references alive. Also
    // prefetch state alternatives for the source groups MG2 has requested,
    // so a first tire hit need not start admission from an empty palette.
    Check(liveInteractiveGroups.empty()||liveInteractiveGroups.size()==requests.size(),"interactive residency demand size");
    for(uint32_t g=0;g<requests.size();++g){
        const auto source=residency.AuxiliaryOrigin(g);
        if(source!=Invalid&&hitCut[source])requests[g]=1;
        if(!liveInteractiveGroups.empty()&&liveInteractiveGroups[g])requests[g]=1;
    }
    residency.CompleteDemand(requests);
    residency.Advance(requests);
    return feedback;
}
uint32_t PartitionedPopulation::SortedIndex(const Instance& source) const {
    if(!gridSide)return Invalid;
    const auto x=PartitionAxis(source.x,gridMinX,gridSpanX,gridSide);
    const auto z=PartitionAxis(source.z,gridMinZ,gridSpanZ,gridSide);
    const auto p=gridToPartition[z*gridSide+x];
    if(p==Invalid)return Invalid;
    const auto& range=partitions[p].range;
    const auto first=instances.begin()+range[0],last=first+range[1];
    const auto found=std::lower_bound(first,last,source.id,[](const Instance& i,uint32_t id){return i.id<id;});
    return found!=last&&found->id==source.id?uint32_t(found-instances.begin()):Invalid;
}
PartitionedPopulation BuildPartitions(const Population& source,const Cuts& cuts,uint32_t maxPartitions){
    PartitionedPopulation out;out.instances=source.instances;out.groundY=source.groundY;out.fernBakedDensity=source.fernBakedDensity;
    Check(maxPartitions&& !out.instances.empty()&&out.instances.size()<0x1000000u,"forest PTLAS instance/partition capacity");
    constexpr uint32_t target=1024;
    const uint32_t limit=uint32_t(std::sqrt(double(maxPartitions)));
    const uint32_t side=std::max(1u,std::min(limit,uint32_t(std::ceil(std::sqrt(double(out.instances.size())/target)))));
    // Partition by real positions. Botanical identity is independent of
    // GPU array indices and may encode several specimens per spatial cell.
    // The PTLAS InstanceID is the sorted GPU index, not i.id.
    float minX=std::numeric_limits<float>::infinity(),minZ=minX;
    float maxX=-minX,maxZ=-minX;
    uint32_t previousId=0;
    for(const auto& i:out.instances){
        Check(i.id>previousId&&i.species<cuts.models.size(),"forest instance identity/model");
        Check(std::isfinite(i.x)&&std::isfinite(i.z)&&std::isfinite(i.scale)&&
              i.scale>0.f&&std::isfinite(i.yaw),"forest instance transform");
        previousId=i.id;
        minX=std::min(minX,i.x);maxX=std::max(maxX,i.x);
        minZ=std::min(minZ,i.z);maxZ=std::max(maxZ,i.z);
    }
    const double spanX=std::max(1.0,double(maxX)-double(minX));
    const double spanZ=std::max(1.0,double(maxZ)-double(minZ));
    Check(uint64_t(side)*side<=uint64_t(PartitionMask)+1u,"forest packed partition range");
    out.gridSide=side;out.gridMinX=minX;out.gridMinZ=minZ;
    out.gridSpanX=spanX;out.gridSpanZ=spanZ;
    const auto axis=[&](float value,float origin,double span){return PartitionAxis(value,origin,span,side);};
    std::vector<uint32_t> counts(size_t(side)*side),remap(counts.size(),Invalid);
    for(auto& i:out.instances){
        const uint32_t x=axis(i.x,minX,spanX),z=axis(i.z,minZ,spanZ);
        i.pad[0]=z*side+x;++counts[i.pad[0]];
    }
    for(uint32_t i=0;i<counts.size();++i)if(counts[i]){
        remap[i]=uint32_t(out.partitions.size());out.largest=std::max(out.largest,counts[i]);
        Partition p{};for(int d=0;d<3;++d){p.lo[d]=1e30f;p.hi[d]=-1e30f;}out.partitions.push_back(p);
    }
    for(auto& i:out.instances)i.pad[0]=remap[i.pad[0]];
    std::stable_sort(out.instances.begin(),out.instances.end(),[](const Instance& a,const Instance& b){return a.pad[0]<b.pad[0];});
    for(uint32_t id=0;id<out.instances.size();++id){
        const auto& i=out.instances[id];auto& p=out.partitions.at(i.pad[0]);
        if(!p.range[1])p.range[0]=id;++p.range[1];
        const auto& b=cuts.models[i.species].bounds;
        const float c=std::cos(i.yaw)*i.scale,s=std::sin(i.yaw)*i.scale;
        const float cx=(b.lo[0]+b.hi[0])*.5f,cz=(b.lo[2]+b.hi[2])*.5f;
        const float dx=(b.hi[0]-b.lo[0])*.5f,dz=(b.hi[2]-b.lo[2])*.5f;
        const float x=i.x+c*cx+s*cz,z=i.z-s*cx+c*cz;
        const float ex=std::abs(c)*dx+std::abs(s)*dz+.02f,ez=std::abs(s)*dx+std::abs(c)*dz+.02f;
        const float sy=i.species==14u?std::bit_cast<float>(i.pad[1]):i.scale;
        Check(std::isfinite(sy)&&sy>0.f,"forest vertical scale");
        const float low[3]{x-ex,source.groundY+b.lo[1]*sy-.02f,z-ez};
        const float high[3]{x+ex,source.groundY+b.hi[1]*sy+.02f,z+ez};
        for(int d=0;d<3;++d){p.lo[d]=std::min(p.lo[d],low[d]);p.hi[d]=std::max(p.hi[d],high[d]);}
    }
    out.gridToPartition=std::move(remap);
    for(const auto& p:out.partitions)out.blocks+=(p.range[1]+1023u)/1024u;
    Check(out.blocks&&uint64_t(out.blocks)*8u<=uint64_t(65535)*65535,"forest indirect dispatch capacity");
    return out;
}
}
