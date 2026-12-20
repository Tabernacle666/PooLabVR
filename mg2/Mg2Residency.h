#pragma once
#include "Mg2Data.h"
#include <algorithm>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

namespace OASIS::MG2 {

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
        std::vector<uint32_t> parents,children;
    };
    struct Transfer {uint32_t group;ResidentGroup mapping;uint32_t vertices,indices;};
private:
    std::vector<Source> sources_;
    std::vector<ResidentGroup> table_;
    std::vector<uint32_t> order_,wanted_;
    Arena vertices_,indices_;
    uint32_t vertexCapacity_{},indexCapacity_{},resident_{},persistent_{},loaded_{};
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
        ++resident_;++loaded_;bytes_+=Size(s);uploadedBytes_+=Size(s);dirty_=true;return true;
    }
public:

    void Init(std::span<const Group> groups,std::span<const Cluster> clusters,uint32_t vertexCount,uint32_t indexCount){
        const uint32_t count=uint32_t(groups.size());
        Check(count&&groups.size()<Invalid,"Mg2 residency group count");
        sources_.resize(count);table_.resize(count);wanted_.resize(count);
        order_.reserve(count);pending_.reserve(count);
        uint64_t sumV=0,sumI=0;
        for(uint32_t g=0;g<count;++g){
            const auto& group=groups[g];auto& src=sources_[g];src.depth=group.depth;
            Check(group.clusterCount&&uint64_t(group.firstCluster)+group.clusterCount<=clusters.size(),"Mg2 residency group bounds");
            const auto& first=clusters[group.firstCluster];
            src.firstVertex=first.firstVertex;src.firstIndex=first.firstIndex;
            uint64_t v=src.firstVertex,i=src.firstIndex;
            for(uint32_t j=0;j<group.clusterCount;++j){
                const auto& c=clusters[group.firstCluster+j];
                Check(c.group==g&&c.firstVertex==v&&c.firstIndex==i&&c.vertexCount&&c.indexCount,"Mg2 residency contiguous group payload");
                v+=c.vertexCount;i+=c.indexCount;
                Check(v<=vertexCount&&i<=indexCount,"Mg2 residency payload bounds");
                if(c.refinedGroup!=Invalid){
                    Check(c.refinedGroup<count&&groups[c.refinedGroup].depth<group.depth,"Mg2 residency refinement ordering");
                    src.children.push_back(c.refinedGroup);
                }
            }
            src.vertexCount=uint32_t(v-src.firstVertex);src.indexCount=uint32_t(i-src.firstIndex);
            std::sort(src.children.begin(),src.children.end());src.children.erase(std::unique(src.children.begin(),src.children.end()),src.children.end());
            for(auto child:src.children)sources_[child].parents.push_back(g);
            sumV+=src.vertexCount;sumI+=src.indexCount;
            order_.push_back(g);
        }
        Check(sumV==vertexCount&&sumI==indexCount,"Mg2 residency payload coverage");
        for(uint32_t g=0;g<count;++g){
            auto& src=sources_[g];
            src.persistent=src.parents.empty();

            Check(src.persistent==(groups[g].error==std::numeric_limits<float>::max()),"Mg2 terminal DAG cut incomplete");
            if(src.persistent)++persistent_;
        }
        Check(persistent_!=0,"Mg2 residency has no terminal groups");

        vertexCapacity_=vertexCount;indexCapacity_=indexCount;
        vertices_.Init(vertexCapacity_);indices_.Init(indexCapacity_);
        std::stable_sort(order_.begin(),order_.end(),[&](uint32_t a,uint32_t b){
            const auto rank=[&](uint32_t g){return sources_[g].depth;};
            return rank(a)>rank(b);
        });
        for(auto g:order_)if(sources_[g].persistent)Check(Load(g),"Mg2 terminal residency budget");
    }

    void CompleteDemand(std::span<uint32_t> demand)const{
        Check(demand.size()==sources_.size(),"Mg2 cone demand length");
        for(uint32_t g=0;g<sources_.size();++g)if(sources_[g].persistent)demand[g]=1;
        for(auto it=order_.rbegin();it!=order_.rend();++it)
            if(demand[*it])for(auto p:sources_[*it].parents)demand[p]=1;
    }
    void Advance(std::span<const uint32_t> requests){
        Check(requests.size()==sources_.size(),"Mg2 residency request length");
        Check(pending_.empty(),"Mg2 residency update before prior publication");
        loaded_=0;uploadedBytes_=0;dirty_=false;
        for(uint32_t g=0;g<sources_.size();++g)wanted_[g]=requests[g]!=0;

        for(auto it=order_.rbegin();it!=order_.rend();++it)if(wanted_[*it])for(auto p:sources_[*it].parents)wanted_[p]=1;

        for(auto g:order_){
            const auto& s=sources_[g];
            if(!wanted_[g]||table_[g].Loaded())continue;
            if(std::any_of(s.parents.begin(),s.parents.end(),[&](uint32_t p){return !table_[p].Loaded();}))continue;
            Load(g);
        }
    }
    const auto& Table()const{return table_;}
    const auto& Pending()const{return pending_;}
    bool Dirty()const{return dirty_;}
    void Published(){pending_.clear();dirty_=false;}
    uint32_t VertexCapacity()const{return vertexCapacity_;}
    uint32_t IndexCapacity()const{return indexCapacity_;}
    uint32_t Resident()const{return resident_;}
    uint32_t Persistent()const{return persistent_;}
    uint32_t Loaded()const{return loaded_;}
    uint64_t PayloadBytes()const{return bytes_;}
    uint64_t UploadedBytes()const{return uploadedBytes_;}
};
}
