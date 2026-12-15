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
    PlantHandles handles;
    auto home=CreationPage(-21,-1,-5),other=CreationPage(-21,-1,6);
    assert(home.x==-2&&home.z==-1&&LocalCell(-21,-1)==399);
    const PlantAddress tree{home,172},stand{home,GrassStart+399};
    auto base=handles.Admit(home);
    assert(handles.Address(base+172)==tree);
    auto grip=handles.GripToken(base+172);
    handles.Release(home);
    assert(!handles.Address(base)&&!handles.Handle(tree));
    assert(handles.Admit(other)==base&&handles.Address(base+172)!=tree);
    assert(grip&&handles.GripToken(base+172)!=grip);
    assert(handles.Admit(home)!=base&&handles.Address(handles.Handle(stand))==stand);
    assert(!CampusAddress(0)&&!CampusAddress(17000001));
    for(unsigned block=0;block<250000;++block){
        unsigned mask=0;
        for(unsigned i=0;i<4;++i){
            auto a=CampusAddress(i==3?16750001+block:16000001+3*block+i).value();
            const auto cell=a.ordinal-GrassStart;
            const auto x=a.page.x*PageWidth+cell%PageWidth,z=a.page.z*PageWidth+cell/PageWidth;
            assert((z/2)*500+x/2==block);
            mask|=1u<<((x&1)+2*(z&1));
        }
        assert(mask==15);
    }
    ForestDeltas a,b;
    a.orientations[tree]={.25f,-1.f,.3f};
    a.crushedGrass[stand]={{0,1},{9599,8}};
    Writer out;
    assert(a.Save(out));
    b.orientations[stand]={};
    for(size_t n=0;n<out.bytes.size();++n){
        Reader bad{{out.bytes.data(),n}};
        assert(!b.Restore(bad)&&b.orientations.contains(stand)&&b.crushedGrass.empty());
    }
    Reader in{out.bytes};
    assert(b.Restore(in)&&b.orientations.size()==1&&b.orientations.at(tree).pitch==-1.f);
    assert(a.crushedGrass==b.crushedGrass);
    Writer old;
    old.Pod(1u);old.Pod(uint64_t(1));old.Pod(10000000u);old.Pod(Orientation{.4f,0,0});
    old.Pod(uint64_t(1));old.Pod(17000000u);old.Pod(1u);old.Pod(uint16_t(16));old.Pod(uint8_t(4));
    Reader legacy{old.bytes};
    assert(b.Restore(legacy));
    assert(b.orientations.at({{49,49},FernStart-1}).yaw==.4f);
    assert(b.crushedGrass.at(*CampusAddress(17000000)).at(16)==4);
}
