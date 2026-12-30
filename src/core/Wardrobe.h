#pragma once
#include <algorithm>
#include <iterator>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace OASIS::Hair02 {
struct Look { const char* label; const char* id; };
inline constexpr Look looks[]={{"COTTON LEGACY","cotton_legacy"},{"CONTOUR XPBD","contour"},
                                {"BANDEAU XPBD","bandeau"},{"CAMISOLE XPBD","camisole"}};
struct PatternVertex {
    uint32_t bind[4];
    float offset[3],inverseMass;
    float start[3],radius;
};
struct MaterialRow {uint32_t id[4];float u[4],v[4];};
static_assert(sizeof(PatternVertex)==48&&sizeof(MaterialRow)==48);
struct Outfit {
    uint32_t mesh{},split{};
    float frequency{};
    std::vector<PatternVertex> vertices;
    std::vector<uint32_t> indices,batches;
    std::vector<MaterialRow> rows;
};
struct Wardrobe {
    float tensor[4]{};
    std::array<Outfit,std::size(looks)-1> outfits;
    void load(std::istream& file,const std::array<unsigned,3>& sizes){
        auto check=[](bool ok){if(!ok)throw std::runtime_error("Invalid Lara17.xpbd");};
        auto read=[&](void* p,size_t n){check(bool(file.read(static_cast<char*>(p),std::streamsize(n))));};
        auto word=[&](){uint32_t x;read(&x,4);return x;};
        check(word()==0x31445058u);
        read(tensor,sizeof tensor);
        check(tensor[0]>0&&tensor[0]*tensor[2]>tensor[1]*tensor[1]&&tensor[3]>0);
        for(auto& o:outfits){
            o.batches.resize(4); // two (first colour, first bend) pairs
            for(unsigned part=0;part<2;part++){
                unsigned n=word(),faces=word(),count=word(),stretch=word();
                float hz;read(&hz,4);
                // One float4 per particle in D3D12's 32 KiB group store.
                check(n&&n<=32768/16&&faces&&faces<=2*n&&count>stretch+1&&stretch>0&&
                      count<=1+4*faces&&std::isfinite(hz)&&hz>0);
                o.frequency=std::max(hz,o.frequency);
                auto first=unsigned(o.vertices.size());
                if(part)o.split=first;
                o.vertices.resize(first+n);
                read(&o.vertices[first],n*sizeof(PatternVertex));
                for(unsigned j=first;j<first+n;j++){
                    auto& v=o.vertices[j];
                    check(v.inverseMass>0&&v.radius>0&&v.bind[3]<sizes.size());
                    for(unsigned k=0;k<3;k++)check(v.bind[k]<sizes[v.bind[3]]&&
                        std::isfinite(v.offset[k])&&std::isfinite(v.start[k]));
                }
                std::vector<uint32_t> ids(faces*3);
                read(ids.data(),ids.size()*4);
                for(auto i:ids){check(i<n);o.indices.push_back(first+i);}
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
                        for(unsigned j=0;j<(i<faces?3u:4u);j++){
                            auto k=row.id[j];
                            check(k<n&&written[k]!=c);
                            written[k]=c;
                        }
                    }
                }
            }
            o.batches.push_back(uint32_t(o.batches.size()-1)); // last sentinel, second piece
        }
        check(file.peek()==std::char_traits<char>::eof());
    }
};
}
