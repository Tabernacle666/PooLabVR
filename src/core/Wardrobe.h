#pragma once
#include <algorithm>
#include <map>
#include <string>
#include <iterator>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <span>
#include <filesystem>

namespace OASIS::Hair02 {
struct Design {
    const char* label;
    const char* id;
    uint32_t color;
    bool street=false,topOnly=false;
};
inline constexpr Design tops[]={
    {"BRUME HD","brume_realhd",0xd1b7a9},
    {"BUSTIER","brume_bustier",0xd1b7a9},
    {"BRUME V","brume_v",0xd1b7a9},
    {"ELAN","elan",0x14716b},
    {"AUBE","aube",0xffefd8},
    {"SILLAGE","sillage",0xa42136},
    {"RIVAGE","rivage",0x2952bc},
    {"IRIS","iris",0x702e65},
    {"INTELLO","intello",0xffffff,true},
    {"ARTISTE","artiste",0xffffff,true},
    {"TEE LAGON","lagon",0x37a9aa,false,true},
    {"COTE CERISE","cerise",0xa92948,false,true}
};
// The first three archives in Brume contain the very same bottom.
inline constexpr unsigned bottomSource[]={0,3,4,5,6,7,8,9};
inline constexpr unsigned topCount=unsigned(std::size(tops)),bottomCount=unsigned(std::size(bottomSource));
inline constexpr unsigned pairIndex(unsigned top,unsigned bottom){return top+topCount*bottom;}
struct Look {std::string id;};
inline const auto looks=[]{
    std::array<Look,topCount*bottomCount> table;
    for(unsigned b=0;b<bottomCount;b++)for(unsigned t=0;t<topCount;t++){
        auto& id=table[pairIndex(t,b)].id;
        id=tops[t].id;
        if(b)id+="_"+std::string(tops[bottomSource[b]].id);
        else if(t>=bottomSource[1])id+="_brume";
    }
    return table;
}();
struct Swatch {
    std::string name;
    float tensor[4]{};
    float breakWork{}; // J/m², unset without a destructive material test
};
struct PatternVertex {
    uint32_t bind[4];
    float offset[3],inverseMass;
    float start[3],radius;
};
struct MaterialRow {uint32_t id[4];float u[4],v[4];};
static_assert(sizeof(PatternVertex)==48&&sizeof(MaterialRow)==48);
struct Outfit {
    uint32_t split{},firstFaces{},tiles{},joins{},rimEdges{};
    Swatch swatch[2];
    // A semicircle bisected in each quadrant joins the two faces in Brume realHD.
    // The three intermediate sections share the radius of the physical edge.
    static constexpr unsigned rimSections=3;
    std::vector<uint8_t> rim;
    void boundaries(){
        std::map<std::pair<unsigned,unsigned>,size_t> edges;
        rim.assign(indices.size()/3,0);
        for(size_t i=0;i<indices.size();i++){
            unsigned a=indices[i],b=indices[(i/3)*3+(i+1)%3];
            if(!edges.erase({b,a})&&!edges.emplace(std::make_pair(a,b),i).second)
                throw std::runtime_error("Duplicate oriented textile edge");
        }
        for(auto& entry:edges){
            auto i=entry.second;
            rim[i/3]|=uint8_t(1u<<(i%3));
        }
        rimEdges=uint32_t(edges.size());
    }
    float tapeModulus{}; // N/m of rubber, independent of the casing
    std::vector<PatternVertex> vertices;
    std::vector<std::array<float,2>> yarnUV; // one pair per triangle corner
    std::vector<uint32_t> indices,batches;
    std::vector<MaterialRow> rows;
};
struct DrapeLink {uint32_t face;float u,v;};
static_assert(sizeof(DrapeLink)==12);
struct Wardrobe {
    std::array<Outfit,topCount> outfits,grids;
    std::array<std::vector<DrapeLink>,topCount> links;
    unsigned firstMesh{};
    std::array<unsigned,topCount+bottomCount> firstVertex{};
    bool textile(unsigned mesh)const{return mesh>=firstMesh&&mesh-firstMesh<firstVertex.size();}
    // Keep a single copy of every detailed garment, even when mixed with
    // different partners. File-local indices are validated before assembly.
    static void load(std::istream& file,const std::array<unsigned,3>& sizes,std::span<Outfit> dest,bool topOnly=false){
        auto check=[](bool ok){if(!ok)throw std::runtime_error("Invalid Lara17 textile archive");};
        auto read=[&](void* p,size_t n){check(bool(file.read(static_cast<char*>(p),std::streamsize(n))));};
        auto word=[&](){uint32_t x;read(&x,4);return x;};
        // XPT4 stores just the top record of XPD4, with the same row layout.
        check(word()==(topOnly?0x34545058u:0x34445058u)&&word()==dest.size());
        float tape;
        read(&tape,sizeof tape);
        check(tape>0&&std::isfinite(tape));
        for(auto& o:dest){
            o.tapeModulus=tape;
            o.batches.resize(4); // two (first colour, first bend) pairs
            for(unsigned part=0;part<(topOnly?1u:2u);part++){
                char name[9]{};read(name,8);
                auto& swatch=o.swatch[part];swatch.name=name;
                auto& tensor=swatch.tensor;read(tensor,sizeof tensor);
                check(tensor[0]>0&&tensor[0]*tensor[2]>tensor[1]*tensor[1]&&tensor[3]>0);
                unsigned n=word(),faces=word(),count=word(),stretch=word();
                (void)word(); // Reserved in XPD2, formerly a per-material frequency.
                check(n&&n<=65535&&faces&&faces<=2*n&&count>stretch+1&&stretch>0&&
                      count<=1+4*faces);
                auto first=unsigned(o.vertices.size());
                if(part)o.split=first;else o.firstFaces=faces;
                o.vertices.resize(first+n);
                read(&o.vertices[first],n*sizeof(PatternVertex));
                for(unsigned j=first;j<first+n;j++){
                    auto& v=o.vertices[j];
                    check(v.inverseMass>0&&std::isfinite(v.inverseMass)&&v.radius>0&&std::isfinite(v.radius)&&v.bind[3]<sizes.size());
                    for(unsigned k=0;k<3;k++)check(v.bind[k]<sizes[v.bind[3]]&&
                        std::isfinite(v.offset[k])&&std::isfinite(v.start[k]));
                }
                std::vector<uint32_t> ids(faces*3);
                read(ids.data(),ids.size()*4);
                for(auto i:ids){check(i<n);o.indices.push_back(first+i);}
                size_t corner=o.yarnUV.size();
                o.yarnUV.resize(corner+ids.size());
                read(&o.yarnUV[corner],ids.size()*sizeof(o.yarnUV[0]));
                std::vector<uint32_t> starts(count);
                read(starts.data(),count*4);
                check(!starts[0]&&starts[stretch]==faces&&starts.back()<=faces+faces*3/2);
                const auto base=uint32_t(o.rows.size());
                o.batches[part*2]=uint32_t(o.batches.size());
                o.batches[part*2+1]=uint32_t(o.batches.size())+stretch;
                for(auto k:starts)o.batches.push_back(k+base);
                o.rows.resize(base+starts.back());
                read(&o.rows[base],starts.back()*sizeof(MaterialRow));
                std::vector<unsigned> written(n);
                for(unsigned c=1;c<count;c++){
                    check(starts[c]>starts[c-1]&&starts[c]<=starts.back());
                    for(unsigned i=starts[c-1];i<starts[c];i++){
                        auto& row=o.rows[base+i];
                        for(float x:row.u)check(std::isfinite(x));
                        for(float x:row.v)check(std::isfinite(x));
                        if(i<faces)check((row.id[3]&3u)!=0&&!(row.id[3]&0x40000000u)&&row.u[3]>=0);
                        else check(row.u[1]>=0);
                        for(unsigned j=0;j<(i<faces?3u:4u);j++){
                            auto k=row.id[j];
                            check(k<n&&written[k]!=c);
                            written[k]=c;
                        }
                    }
                }
            }
            if(topOnly){
                o.split=unsigned(o.vertices.size());
                o.batches[2]=unsigned(o.batches.size()); // one past the top sentinel
            }
            o.boundaries();
            o.batches.push_back(uint32_t(o.batches.size()-1)); // last sentinel, second piece
        }
        check(file.peek()==std::char_traits<char>::eof());
    }
    // Optional companion: per-vertex coordinates in the paper pattern
    // followed by an ordinary XPD4 wardrobe, with one grid per simulation.
    void loadDrape(std::istream& file,const std::array<unsigned,3>& sizes,unsigned start,unsigned count){
        auto check=[](bool ok){if(!ok)throw std::runtime_error("Invalid textile drape binding");};
        auto read=[&](void* dst,size_t n){check(bool(file.read(static_cast<char*>(dst),std::streamsize(n))));};
        uint32_t magic;
        read(&magic,4);check(magic==0x31505244u);
        for(size_t k=start;k<start+count;k++){
            auto& fine=outfits[k];
            uint32_t counts[2];read(counts,sizeof counts);
            check(counts[0]==fine.split&&counts[1]==fine.vertices.size()-fine.split);
            links[k].resize(fine.vertices.size());
            read(links[k].data(),links[k].size()*sizeof(DrapeLink));
        }
        load(file,sizes,std::span(grids).subspan(start,count));
        for(size_t k=start;k<start+count;k++){
            auto& fine=outfits[k];auto& mesh=grids[k];
            for(size_t j=0;j<links[k].size();j++){
                auto& b=links[k][j];
                size_t limit=j<fine.split?mesh.firstFaces:mesh.indices.size()/3-mesh.firstFaces;
                check(b.face<limit&&b.u>=0&&b.v>=0&&b.u+b.v<=1);
                if(j>=fine.split)b.face+=mesh.firstFaces;
            }
            for(unsigned part=0;part<2;part++){
                check(fine.swatch[part].name==mesh.swatch[part].name);
                mesh.swatch[part]=fine.swatch[part];
            }
        }
    }
    void read(const std::filesystem::path& path,const std::array<unsigned,3>& sizes){
        for(unsigned i=0;i<topCount;){
            unsigned count=i?1:bottomSource[1];
            std::string stem="."+std::string(i?tops[i].id:"brume");
            auto asset=path;
            std::ifstream surface(asset.replace_extension(stem+".xpbd"),std::ios::binary);
            load(surface,sizes,std::span(outfits).subspan(i,count),tops[i].topOnly);
            if(tops[i].topOnly){
                // The jersey's draw surface is its actual contact mesh. Use
                // exact corner bindings so a detailed bottom still uses DRP1.
                const auto& top=outfits[i];
                links[i].resize(top.split);
                for(unsigned j=0;j<top.indices.size();j++)
                    links[i][top.indices[j]]={j/3,float(j%3==1),float(j%3==2)};
                ++i;
                continue;
            }
            asset=path;
            std::ifstream drape(asset.replace_extension(stem+".drape"),std::ios::binary);
            if(drape)loadDrape(drape,sizes,i,count);
            i+=count;
        }
    }
    // The solver consumes two consecutive pieces. Remap only global indices.
    // Constraint rows already carry indices local to their own part.
    static Outfit join(const Outfit& a,const Outfit& b,bool mechanics){
        Outfit o;
        o.split=a.split;o.firstFaces=a.firstFaces;
        o.vertices.assign(a.vertices.begin(),a.vertices.begin()+a.split);
        o.vertices.insert(o.vertices.end(),b.vertices.begin()+b.split,b.vertices.end());
        o.indices.assign(a.indices.begin(),a.indices.begin()+3*a.firstFaces);
        for(size_t j=3*b.firstFaces;j<b.indices.size();j++)
            o.indices.push_back(b.indices[j]-b.split+a.split);
        if(!mechanics){
            o.rim.assign(a.rim.begin(),a.rim.begin()+a.firstFaces);
            o.rim.insert(o.rim.end(),b.rim.begin()+b.firstFaces,b.rim.end());
            return o;
        }
        o.batches.resize(4);
        for(unsigned part=0;part<2;part++){
            const auto& src=part?b:a;
            unsigned begin=src.batches[2*part],end=part?src.batches.back():src.batches[2]-1;
            unsigned base=unsigned(o.rows.size()),offset=src.batches[begin];
            o.batches[2*part]=unsigned(o.batches.size());
            o.batches[2*part+1]=unsigned(o.batches.size())+src.batches[2*part+1]-begin;
            for(unsigned i=begin;i<=end;i++)o.batches.push_back(base+src.batches[i]-offset);
            o.rows.insert(o.rows.end(),src.rows.begin()+offset,src.rows.begin()+src.batches[end]);
        }
        o.batches.push_back(unsigned(o.batches.size()-1));
        return o;
    }
    struct Pair {
        Outfit visual,cut;
        std::vector<DrapeLink> binding;
        unsigned bottomOffset;
        // TextileSurface addresses the draw stream relative to the top.
        // The two selected ranges need not be adjacent in the vertex buffer.
        void address(std::vector<unsigned>& topology)const{
            const unsigned contiguous=topology[4*visual.firstFaces+3]>>3;
            if(bottomOffset<contiguous)throw std::runtime_error("Overlapping garment draw ranges");
            for(size_t i=visual.firstFaces;i<visual.rim.size();i++)
                topology[4*i+3]+=(bottomOffset-contiguous)<<3;
        }
    };
    Pair assemble(unsigned index)const{
        const unsigned t=index%topCount,b=index/topCount,k=bottomSource[b];
        const auto& a=outfits[t];const auto& z=outfits[k];
        const bool mapped=!links[t].empty()&&!links[k].empty()&&
                          !a.swatch[0].breakWork&&!z.swatch[1].breakWork;
        Pair pair;
        pair.visual=join(a,z,false);
        const auto& grid=tops[t].topOnly?a:grids[t];
        pair.cut=mapped?join(grid,grids[k],true):join(a,z,true);
        pair.bottomOffset=firstVertex[topCount+b]-firstVertex[t];
        pair.cut.swatch[0]=a.swatch[0];pair.cut.swatch[1]=z.swatch[1];
        if(a.tapeModulus!=z.tapeModulus)throw std::runtime_error("Mixed elastic stock");
        pair.cut.tapeModulus=a.tapeModulus;
        if(mapped){
            pair.binding.assign(links[t].begin(),links[t].begin()+a.split);
            for(size_t i=z.split;i<links[k].size();i++){
                auto link=links[k][i];
                link.face=link.face-grids[k].firstFaces+grid.firstFaces;
                pair.binding.push_back(link);
            }
        }
        return pair;
    }
};
}
