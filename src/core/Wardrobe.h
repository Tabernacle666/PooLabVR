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

namespace OASIS::Hair02 {
struct Look {
    const char* label;
    const char* id;
    uint32_t color[2];
};
inline constexpr Look looks[]={
    {"BRUME REALHD","brume_realhd",{0xd1b7a9,0xd1b7a9}},
    {"BRUME BUSTIER","brume_bustier",{0xd1b7a9,0xd1b7a9}},
    {"BRUME V","brume_v",{0xd1b7a9,0xd1b7a9}}
};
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
    uint32_t mesh{},split{},firstFaces{},tiles{},joins{},rimEdges{};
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
    std::array<Outfit,std::size(looks)> controls;
    std::array<std::vector<DrapeLink>,std::size(looks)> links;
    const Outfit& mechanics(size_t i)const{
        return links[i].empty()?outfits[i]:controls[i];
    }
    std::array<Outfit,std::size(looks)> outfits;
    void load(std::istream& file,const std::array<unsigned,3>& sizes){
        auto check=[](bool ok){if(!ok)throw std::runtime_error("Invalid Lara17.brume.xpbd");};
        auto read=[&](void* p,size_t n){check(bool(file.read(static_cast<char*>(p),std::streamsize(n))));};
        auto word=[&](){uint32_t x;read(&x,4);return x;};
        check(word()==0x34445058u&&word()==outfits.size());
        float tape;
        read(&tape,sizeof tape);
        check(tape>0&&std::isfinite(tape));
        for(auto& o:outfits){
            o.tapeModulus=tape;
            o.batches.resize(4); // two (first colour, first bend) pairs
            for(unsigned part=0;part<2;part++){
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
            o.boundaries();
            o.batches.push_back(uint32_t(o.batches.size()-1)); // last sentinel, second piece
        }
        check(file.peek()==std::char_traits<char>::eof());
    }
    // Optional companion: per-vertex coordinates in the paper pattern
    // followed by an ordinary XPD4 wardrobe, with one grid per simulation.
    void loadDrape(std::istream& file,const std::array<unsigned,3>& sizes){
        auto check=[](bool ok){if(!ok)throw std::runtime_error("Invalid textile drape binding");};
        auto read=[&](void* dst,size_t n){check(bool(file.read(static_cast<char*>(dst),std::streamsize(n))));};
        uint32_t magic;
        read(&magic,4);check(magic==0x31505244u);
        for(size_t k=0;k<outfits.size();k++){
            auto& fine=outfits[k];
            uint32_t counts[2];read(counts,sizeof counts);
            check(counts[0]==fine.split&&counts[1]==fine.vertices.size()-fine.split);
            links[k].resize(fine.vertices.size());
            read(links[k].data(),links[k].size()*sizeof(DrapeLink));
        }
        Wardrobe grid;
        grid.load(file,sizes);
        for(size_t k=0;k<outfits.size();k++){
            auto& fine=outfits[k];auto& mesh=grid.outfits[k];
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
            // A destructible surface needs one failure flag per drawn face.
            if(fine.swatch[0].breakWork>0||fine.swatch[1].breakWork>0){links[k].clear();continue;}
            mesh.mesh=fine.mesh;
            mesh.tapeModulus=fine.tapeModulus;
            controls[k]=std::move(mesh);
        }
    }
};
}
