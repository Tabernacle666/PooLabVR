#include "LeanWorld.h"
#include "world50_variants/snake/bake.cpp"
#include <cassert>
#include <iostream>

// A one-sample ridge and valley inside ONE old reduction cell. Continuous
// across two 1-degree charts. Exercise the same Z3 integer math as World50.
static void Fixture(const std::filesystem::path& path){
    std::ofstream out(path,std::ios::binary);
    const int width=int(std::ceil(OASIS::Planet::Radius*std::numbers::pi/180/50.));
    for(int y=0;y<width;y+=128)for(int x=0;x<width;x+=128){
        const int w=std::min(128,width-x),h=std::min(128,width-y),n=w*h;
        std::vector<int16_t> z(n),r(n);
        for(int i=0;i<n;++i)z[i]=y+i/w==62?300:y+i/w==63?-30:100;
        for(int i=0;i<n;++i){
            int k=z3::level(i%w,i/w,w,h);
            r[z3::rankAt(i%w,i/w,w,h,k)]=z3::residual(z.data(),i,w,h,k);
        }
        const int mode=(x/128+y/128)%4;
        if(mode<2){
            out.put(16);
            for(int i=0;i<2*n;++i)out.put(char(z3::bitByte(r.data(),i*8,n,16)));
        }else if(mode==2)out.write(reinterpret_cast<const char*>(r.data()),2*n);
        else for(unsigned shift:{0,8})for(auto v:r)out.put(char(z3::zig(v)>>shift));
    }
}
int main(int argc,char** argv){
    using namespace OASIS;
    namespace fs=std::filesystem;
    if(argc==3&&std::string(argv[1])=="--fixture"){Fixture(argv[2]);return 0;}
    if(argc!=2)return 1;
    auto& state=Lean::state;
    const auto root=fs::path(argv[1]);
    LeanWorld maps(root);
    auto wait=[&](size_t n){
        auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(state.catalog.load()->size()<n&&std::chrono::steady_clock::now()<until)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        assert(!state.errors&&state.catalog.load()->size()==n);
    };
    wait(3);
    fs::rename(root/"spatial.part",root/"world50"/"world50-spatial.gpu");
    wait(4);
    auto cycle=[&](int step,Lean::Surface expected){
        state.Cycle(step);assert(state.Activate(state.wanted));
        assert(state.catalog.load()->at(state.active)->type==expected);
    };
    cycle(1,Lean::Surface::World50);
    const auto reference=state.current.load();
    cycle(1,Lean::Surface::Spatial);
    assert(state.current!=reference);
    cycle(1,Lean::Surface::Snake);
    assert(state.current==reference&&state.cables);
    auto* archive=state.cables.load()->snake;
    assert(archive&&archive->Degrees().size()==2);
    int seam=0;uint64_t links=0;
    for(const auto& t:archive->Degrees())for(unsigned i=0;i<t.count;++i){
        t.Each(i,[&](Snake::Address a,const Snake::Link& line){
            const auto b=Snake::Moved(a,line.dir);
            assert(a.y==(line.ridge?62:63)&&line.dir==0);
            assert(line.z[2]==(line.ridge?300:-30)&&line.z[2]==line.end);
            assert(line.z[line.ridge?3:1]==(line.ridge?-30:300));
            auto section=Snake::Section(a,line);
            assert(section.pitch>49.&&section.pitch<51.);
            assert(section.TransverseHeight(0)==line.z[2]);
            if(a.lon!=b.lon){assert(a.lon==179&&b.lon==-180&&b.x==0);++seam;}
            ++links;
        });
    }
    assert(seam==2&&links==archive->total&&links==uint64_t(2*(2*archive->Degrees()[0].origin.w-1)));
    // The selector has loaded the index only. Move from global to local
    // projection, then inspect every streamed segment without a graphics device.
    Snake::View view{};view.count=1;
    auto& e=view.eyes[0];auto u=EarthGeo::Direction(.97,180.);
    e.forward=u*(-1.);e.position=u*(Planet::Radius+20000.);e.pixelsPerRadian=2000.;e.error=1.1;
    std::shared_ptr<const ReliefCables> detail;
    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while(!detail&&std::chrono::steady_clock::now()<end){
        detail=archive->Request(view);std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(detail&&detail->segments.size()==links&&!state.errors);
    for(const auto& s:detail->segments){
        const WorldPoint a{s.start.x,s.start.y,s.start.z},b{s.end.x,s.end.y,s.end.z};
        assert((a-b).Length()>49.&&(a-b).Length()<51.);
    }
    cycle(1,Lean::Surface::Legacy);assert(!state.cables&&!state.current);
    cycle(-1,Lean::Surface::Snake);
    const auto snake=state.catalog.load()->at(state.active);
    cycle(-1,Lean::Surface::Spatial);
    cycle(-1,Lean::Surface::World50);
    state.Reject(*snake);
    assert(state.wanted==state.active.load()&&state.current==reference&&state.errors==1);
    cycle(1,Lean::Surface::Spatial);
    cycle(1,Lean::Surface::Legacy);
    cycle(1,Lean::Surface::World50);
    std::cout<<links<<" native links, cross sections, seam, streaming, late Spatial and reverse cycling OK\n";
}
