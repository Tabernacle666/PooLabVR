#include "../src/forest/ForestDeltas.h"
#include <cassert>
#include <cstring>
using namespace OASIS::Forest;
struct Writer{
    std::vector<char> bytes;
    template<class T> bool Pod(const T& v){
        const auto* p=reinterpret_cast<const char*>(&v);
        bytes.insert(bytes.end(),p,p+sizeof(T));return true;
    }
    bool Finish(){return true;}
};
struct Reader{
    std::span<const char> bytes;
    template<class T> bool Pod(T& v){
        if(bytes.size()<sizeof(T))return false;
        std::memcpy(&v,bytes.data(),sizeof(T));bytes=bytes.subspan(sizeof(T));return true;
    }
    bool Finish(){return bytes.empty();}
};
int main(){
    ForestDeltas a,b;
    a.orientations[172]={.25f,-1.f,.3f};
    a.crushedGrass[16999999]={{0,1},{9599,8}};
    Writer out;
    assert(a.Save(out));
    b.orientations[17]={};
    for(size_t n=0;n<out.bytes.size();++n){
        Reader bad{{out.bytes.data(),n}};
        assert(!b.Restore(bad)&&b.orientations.contains(17)&&b.crushedGrass.empty());
    }
    Reader in{out.bytes};
    assert(b.Restore(in)&&b.orientations.size()==1&&b.orientations.at(172).pitch==-1.f);
    assert(a.crushedGrass==b.crushedGrass);
}
