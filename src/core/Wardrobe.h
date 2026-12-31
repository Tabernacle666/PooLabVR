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
    bool rounded=false;
    bool woven=false;
};
inline constexpr Look looks[]={
    {"BRUME","brume",{0xd1b7a9,0xd1b7a9}},
    {"GALBE","galbe",{0x653349,0x422236}},
    {"BRUME HD","brume_hd",{0xd1b7a9,0xd1b7a9},true},
    {"GALBE HD","galbe_hd",{0x653349,0x422236},true},
    {"BRUME REALHD","brume_realhd",{0xd1b7a9,0xd1b7a9},true,true}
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
    bool rounded{};
    // A semicircle bisected in each quadrant joins the two faces in HD.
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
struct Wardrobe {
    std::array<Outfit,std::size(looks)> outfits;
    void load(std::istream& original,std::istream& brume,const std::array<unsigned,3>& sizes){
        // Keep the published four-cut archive intact. The fifth look owns
        // its data, while both archives share the same XPD4 reader.
        readCuts(original,sizes,0,outfits.size()-1);
        readCuts(brume,sizes,outfits.size()-1,outfits.size());
    }
private:
    void readCuts(std::istream& file,const std::array<unsigned,3>& sizes,size_t begin,size_t end){
        auto check=[](bool ok){if(!ok)throw std::runtime_error("Invalid Lara17.xpbd");};
        auto read=[&](void* p,size_t n){check(bool(file.read(static_cast<char*>(p),std::streamsize(n))));};
        auto word=[&](){uint32_t x;read(&x,4);return x;};
        check(word()==0x34445058u&&word()==end-begin);
        float tape;
        read(&tape,sizeof tape);
        check(tape>0&&std::isfinite(tape));
        for(size_t look=begin;look<end;look++){
            auto& o=outfits[look];
            o.rounded=looks[look].rounded;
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
                    check(v.inverseMass>0&&v.radius>0&&std::isfinite(v.radius)&&v.bind[3]<sizes.size());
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
                        if(i<starts[stretch])check((row.id[3]&3u)!=0);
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
};
}
