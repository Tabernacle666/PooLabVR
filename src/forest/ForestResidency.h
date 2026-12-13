#pragma once
#include "ForestData.h"
#include <algorithm>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

namespace OASIS::Forest {
// Adaptation of NVIDIA vk_lod_clusters, docs/streaming.md and
// traversal_run[_groups].comp.glsl, revision 5da505b45074243de8656f8f05ae63b64cec2211.
// The resident table is immutable during traversal. Offsets rather than device
// addresses are sufficient for the current raster buffers. Whole group storage
// is allocated, uploaded, published and retired as a unit.
struct ResidentGroup {
    uint32_t vertexBase=Invalid,indexBase=Invalid,vertexSource{},indexSource{};
    bool Loaded()const{return vertexBase!=Invalid;}
};
static_assert(sizeof(ResidentGroup)==16);

class Residency {
    struct Range {uint32_t offset{},count{};};
    class Arena {
        std::vector<Range> free_;
    public:
        void Init(uint32_t count){free_={{0,count}};}
        uint32_t Allocate(uint32_t count){
            for(size_t i=0;i<free_.size();++i)if(free_[i].count>=count){
                auto& r=free_[i];const auto offset=r.offset;r.offset+=count;r.count-=count;
                if(!r.count)free_.erase(free_.begin()+i);
                return offset;
            }
            return Invalid;
        }
        void Release(uint32_t offset,uint32_t count){
            auto pos=std::lower_bound(free_.begin(),free_.end(),offset,[](const Range& r,uint32_t n){return r.offset<n;});
            pos=free_.insert(pos,{offset,count});
            if(pos!=free_.begin()&&(pos-1)->offset+(pos-1)->count==pos->offset){
                (pos-1)->count+=pos->count;pos=free_.erase(pos)-1;
            }
            if(pos+1!=free_.end()&&pos->offset+pos->count==(pos+1)->offset){
                pos->count+=(pos+1)->count;free_.erase(pos+1);
            }
        }
    };
public:
    struct Source {
        uint32_t firstVertex{},vertexCount{},firstIndex{},indexCount{},depth{};
        bool persistent{};
        uint32_t auxiliaryOrigin=Invalid;
        std::vector<uint32_t> parents,children;
    };
    struct Transfer {uint32_t group;ResidentGroup mapping;uint32_t vertices,indices;};
private:
    std::vector<Source> sources_;
    std::vector<ResidentGroup> table_;
    std::vector<uint32_t> age_,order_,wanted_;
    Arena vertices_,indices_;
    uint32_t vertexCapacity_{},indexCapacity_{},resident_{},persistent_{},loaded_{},unloaded_{};
    uint64_t bytes_{},uploadedBytes_{};
    bool dirty_{};
    std::vector<Transfer> pending_;
    static void Check(bool condition,const char* reason){if(!condition)throw std::runtime_error(reason);}
    static uint64_t Size(const Source& s){return uint64_t(s.vertexCount)*sizeof(Vertex)+uint64_t(s.indexCount)*sizeof(uint32_t);}
    bool Load(uint32_t group){
        if(table_[group].Loaded())return true;
        const auto& s=sources_[group];
        const auto v=vertices_.Allocate(s.vertexCount);if(v==Invalid)return false;
        const auto i=indices_.Allocate(s.indexCount);
        if(i==Invalid){vertices_.Release(v,s.vertexCount);return false;}
        const ResidentGroup mapping{v,i,s.firstVertex,s.firstIndex};
        table_[group]=mapping;pending_.push_back({group,mapping,s.vertexCount,s.indexCount});
        age_[group]=0;++resident_;++loaded_;bytes_+=Size(s);uploadedBytes_+=Size(s);dirty_=true;return true;
    }
    void Unload(uint32_t group){
        const auto& s=sources_[group];auto& m=table_[group];
        vertices_.Release(m.vertexBase,s.vertexCount);indices_.Release(m.indexBase,s.indexCount);
        m={};--resident_;++unloaded_;bytes_-=Size(s);dirty_=true;
    }
public:
    // Metadata is persistent; positions/attributes/indices are group payload.
    // Capacity is a storage budget, never a tree count or a distance cutoff.
    void Init(std::span<const Group> groups,std::span<const Cluster> clusters,uint32_t vertexCount,uint32_t indexCount,uint32_t extraV=0,uint32_t extraI=0,
        uint32_t grassFirst=Invalid,uint32_t grassCount=0,std::span<const uint32_t> auxiliaryOrigins={},bool fullVirtual=false){
        const uint32_t count=uint32_t(groups.size());
        Check(count&&groups.size()<Invalid,"Forest residency group count");
        sources_.resize(count);table_.resize(count);age_.resize(count);wanted_.resize(count);
        order_.reserve(count);pending_.reserve(count);
        uint64_t sumV=0,sumI=0,rootV=0,rootI=0,grassV=0,grassI=0;
        Check(auxiliaryOrigins.size()<=count,"forest auxiliary group range");
        const uint32_t auxiliaryFirst=count-uint32_t(auxiliaryOrigins.size());
        uint32_t largestV=0,largestI=0;
        for(uint32_t g=0;g<count;++g){
            const auto& group=groups[g];auto& src=sources_[g];src.depth=group.depth;
            Check(group.clusterCount&&uint64_t(group.firstCluster)+group.clusterCount<=clusters.size(),"Forest residency group bounds");
            const auto& first=clusters[group.firstCluster];
            src.firstVertex=first.firstVertex;src.firstIndex=first.firstIndex;
            uint64_t v=src.firstVertex,i=src.firstIndex;
            for(uint32_t j=0;j<group.clusterCount;++j){
                const auto& c=clusters[group.firstCluster+j];
                Check(c.group==g&&c.firstVertex==v&&c.firstIndex==i&&c.vertexCount&&c.indexCount,"Forest residency contiguous group payload");
                v+=c.vertexCount;i+=c.indexCount;
                Check(v<=vertexCount&&i<=indexCount,"Forest residency payload bounds");
                if(c.refinedGroup!=Invalid){
                    Check(c.refinedGroup<count&&groups[c.refinedGroup].depth<group.depth,"Forest residency refinement ordering");
                    src.children.push_back(c.refinedGroup);
                }
            }
            src.vertexCount=uint32_t(v-src.firstVertex);src.indexCount=uint32_t(i-src.firstIndex);
            std::sort(src.children.begin(),src.children.end());src.children.erase(std::unique(src.children.begin(),src.children.end()),src.children.end());
            for(auto child:src.children)sources_[child].parents.push_back(g);
            sumV+=src.vertexCount;sumI+=src.indexCount;
            largestV=std::max(largestV,src.vertexCount);largestI=std::max(largestI,src.indexCount);order_.push_back(g);
        }
        Check(sumV==vertexCount&&sumI==indexCount,"Forest residency payload coverage");
        // The auxiliary payload has a real dependency on the source DAG
        // group. This is a residency edge, not an extra rendered DAG node.
        for(uint32_t g=auxiliaryFirst;g<count;++g){
            const uint32_t parent=auxiliaryOrigins[g-auxiliaryFirst];
            Check(parent<auxiliaryFirst&&groups[g].depth==groups[parent].depth&&sources_[g].parents.empty()&&sources_[g].children.empty(),"forest auxiliary source group");
            sources_[g].auxiliaryOrigin=parent;sources_[g].parents.push_back(parent);sources_[parent].children.push_back(g);
        }
        for(uint32_t g=0;g<count;++g){
            auto& src=sources_[g];
            src.persistent=src.auxiliaryOrigin==Invalid?src.parents.empty():sources_[src.auxiliaryOrigin].parents.empty();
            // Only the complete coarse cut and its state alternatives are
            // permanently resident. Fine alternatives stream with the DAG.
            Check(src.persistent==(groups[g].error==std::numeric_limits<float>::max()),"Forest terminal DAG cut incomplete");
            if(src.persistent){rootV+=src.vertexCount;rootI+=src.indexCount;++persistent_;}
            if(grassFirst!=Invalid&&g>=grassFirst&&g-grassFirst<grassCount){grassV+=src.vertexCount;grassI+=src.indexCount;}
        }
        Check(persistent_!=0,"Forest residency has no terminal groups");
        constexpr uint64_t VertexPoolBytes=64ull*1024*1024,IndexPoolBytes=32ull*1024*1024;
        // A full virtual arena is not a commitment of physical memory.
        // The GPU owner backs only compact allocations actually admitted.
        vertexCapacity_=uint32_t(fullVirtual?sumV:std::min(sumV,std::max(rootV+largestV,VertexPoolBytes/sizeof(Vertex)+extraV+grassV)));
        indexCapacity_=uint32_t(fullVirtual?sumI:std::min(sumI,std::max(rootI+largestI,IndexPoolBytes/sizeof(uint32_t)+extraI+grassI)));
        vertices_.Init(vertexCapacity_);indices_.Init(indexCapacity_);
        std::stable_sort(order_.begin(),order_.end(),[&](uint32_t a,uint32_t b){
            const auto rank=[&](uint32_t g){return uint64_t(sources_[g].depth)*2+(sources_[g].auxiliaryOrigin==Invalid?1u:0u);};
            return rank(a)>rank(b);
        });
        for(auto g:order_)if(sources_[g].persistent)Check(Load(g),"Forest terminal residency budget");
    }
    // The same parent closure controls both residency and the rendered
    // cut. In particular, a demanded finer group may never bypass one of
    // its multiple coarser parents, even if their hit signal is stale.
    void CompleteDemand(std::span<uint32_t> demand)const{
        Check(demand.size()==sources_.size(),"Forest cone demand length");
        for(uint32_t g=0;g<sources_.size();++g)if(sources_[g].persistent)demand[g]=1;
        for(auto it=order_.rbegin();it!=order_.rend();++it)
            if(demand[*it])for(auto p:sources_[*it].parents)demand[p]=1;
    }
    void Advance(std::span<const uint32_t> requests){
        Check(requests.size()==sources_.size(),"Forest residency request length");
        Check(pending_.empty(),"Forest residency update before prior publication");
        loaded_=unloaded_=0;uploadedBytes_=0;dirty_=false;
        for(uint32_t g=0;g<sources_.size();++g)wanted_[g]=requests[g]!=0;
        // A finer group may only be resident when ALL coarser groups that
        // reference it are resident. This is essential for shared DAG cuts.
        // Propagate requests fine -> coarse, then publish coarse -> fine.
        for(auto it=order_.rbegin();it!=order_.rend();++it)if(wanted_[*it])for(auto p:sources_[*it].parents)wanted_[p]=1;
        constexpr uint32_t AgeThreshold=120;
        for(uint32_t g=0;g<sources_.size();++g){
            if(wanted_[g])age_[g]=0;else if(table_[g].Loaded()&&age_[g]<UINT32_MAX)++age_[g];
        }
        // Retire fine -> coarse after the previous frame fence. Preserve the
        // coarse closure for every still-resident finer group.
        for(auto it=order_.rbegin();it!=order_.rend();++it){
            const auto g=*it;const auto& s=sources_[g];
            if(!table_[g].Loaded()||s.persistent||age_[g]<=AgeThreshold||wanted_[g])continue;
            if(std::any_of(s.children.begin(),s.children.end(),[&](uint32_t c){return table_[c].Loaded();}))continue;
            Unload(g);
        }
        constexpr uint64_t TransferBudget=8ull*1024*1024;
        for(auto g:order_){
            const auto& s=sources_[g];
            if(!wanted_[g]||table_[g].Loaded())continue;
            if(std::any_of(s.parents.begin(),s.parents.end(),[&](uint32_t p){return !table_[p].Loaded();}))continue;
            // Admit a single large group if needed; never split a group.
            if(loaded_&&uploadedBytes_+Size(s)>TransferBudget)continue;
            Load(g); // if the arena is full, retain the coarser resident cut
        }
    }
    uint32_t AuxiliaryOrigin(uint32_t g)const{return sources_.at(g).auxiliaryOrigin;}
    const auto& Table()const{return table_;}
    const auto& Pending()const{return pending_;}
    bool Dirty()const{return dirty_;}
    void Published(){pending_.clear();dirty_=false;}
    uint32_t VertexCapacity()const{return vertexCapacity_;}
    uint32_t IndexCapacity()const{return indexCapacity_;}
    uint32_t Resident()const{return resident_;}
    uint32_t Persistent()const{return persistent_;}
    uint32_t Loaded()const{return loaded_;}
    uint32_t Unloaded()const{return unloaded_;}
    uint64_t PayloadBytes()const{return bytes_;}
    uint64_t UploadedBytes()const{return uploadedBytes_;}
};
}
