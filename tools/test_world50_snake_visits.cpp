// Run with the staged earth folder. Check the in-game Legacy lookup and
// exercise the Snake codec directly on every visit chart, without resampling.
#include "EarthAtlas.h"
#include "world50_variants/snake/bake.cpp"
#include <cassert>
#include <iostream>
using namespace OASIS;

int main(int argc,char** argv){
    if(argc!=2)return 1;
    const std::filesystem::path dir=argv[1];
    EarthAtlas atlas(dir,true);
    assert(atlas.Legacy());
    std::ifstream input(dir/"visits.bin",std::ios::binary);
    input.seekg(8);
    auto read=[&](auto& a){input.read(reinterpret_cast<char*>(&a),sizeof(a));};
    int count=0;read(count);
    uint64_t samples=0,links=0,breaks=0,ridges=0,bytes=0;
    for(int i=0;i<count;++i){
        int w,h;double west,south,east,north;
        read(w);read(h);read(west);read(south);read(east);read(north);
        std::vector<uint8_t> cover(w*h);
        std::vector<int16_t> z(w*h);
        input.read(reinterpret_cast<char*>(cover.data()),cover.size());
        input.read(reinterpret_cast<char*>(z.data()),2*z.size());
        assert(input&&w%2&&h%2);
        auto middle=atlas.At(EarthGeo::Coord{(south+north)*.5,(west+east)*.5});
        assert(std::abs(middle.height-z[h/2*w+w/2])<.01f);
        samples+=cover.size();
        const int nx=(w+127)/128,ny=(h+127)/128;
        std::vector<Sample> grid(nx*ny*128*128);
        std::vector<const Sample*> blocks(nx*ny);
        for(int k=0;k<nx*ny;++k)blocks[k]=grid.data()+k*128*128;
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            const auto k=y*w+x;
            auto& cell=grid[(y/128*nx+x/128)*128*128+y%128*128+x%128];
            cell={(!z[k]&&(cover[k]==8||!cover[k]))?Snake::Missing:z[k],cover[k],0};
        }
        // Isolated chart, no cross-degree neighbours. Inspect grid indices only.
        Tile tile{0,0,w,h,blocks.data()};
        Built packed{Chart(&tile,1),1};
        bytes+=packed.data.size()+36;
        auto hdr=Snake::Read<Snake::Header>(packed.data.data());
        Snake::Degree d{{0,0,0,0,w,h},packed.data.data(),uint32_t(packed.data.size()),nx,hdr.pages};
        bool positive=false,negative=false;
        for(unsigned k=0;k<hdr.pages;++k)d.Each(k,[&](Snake::Address a,const Snake::Link& l){
            ++links;breaks+=l.shape!=0&&l.shape!=127;
            const int j=a.y*w+a.x;
            const auto delta=Snake::D[l.dir];
            assert(z[j]==l.z[2]&&z[j+delta.x+delta.y*w]==l.end);
            auto side=Snake::D[(l.dir+2)&7];
            for(int s=-2;s<=2;++s)if(l.z[s+2]!=Snake::Missing)
                assert(l.z[s+2]==z[j+s*(side.x+side.y*w)]);
            if(l.ridge){positive=true;++ridges;}else negative=true;
        });
        assert(positive&&negative);
    }
    assert(count==112);
    std::cout<<count<<" visit centres, "<<samples<<" samples, "<<ridges<<" ridges, "
             <<links-ridges<<" valley links, "<<breaks<<" breaks, "<<bytes+20<<" bytes\n";
}
