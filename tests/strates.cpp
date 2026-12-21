#include "../strates/Journal.h"
#include <cassert>
#include <iostream>

using namespace OASIS::Strates;
int main(){
    namespace fs=std::filesystem;
    auto path=fs::temp_directory_path()/("strates-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(path);
    Portal p;
    Journal j;
    j.open(p,path);
    assert(p.mode==Portal::Home);
    Input in{};in.focus=true;
    assert(p.choose(in,{})==-1);
    in.a=true;assert(p.choose(in,{})==Portal::Mine);in.a=false;
    p.enter(Portal::Mine);
    auto& m=p.world();
    // A fresh scene already has one-grain voids on both sides of
    // the old limit. Compare every cell before and after expanding a brick.
    assert(m.history.empty()&&p.tool==0);
    for(Point base:{Point{192,192,-5152},Point{27968,256,-39200}}){
        std::vector<unsigned> before;
        int air=0,distinct=0;
        for(int z=0;z<32;z++)for(int y=0;y<32;y++)for(int x=0;x<32;x++){
            Point at={base[0]+x,base[1]+y,base[2]+z};
            before.push_back(m.cell(at));air+=!before.back();distinct|=1<<before.back();
        }
        int pores=0;
        Grain::holes(base,[&](Point at){assert(!m.cell(at));++pores;});
        assert(air==pores&&pores>100&&std::popcount(unsigned(distinct))>=5);
        auto center=base;for(auto& k:center)k+=12;
        assert(m.set({center,1,0}));
        assert(m.undo());
        int n=0;
        for(int z=0;z<32;z++)for(int y=0;y<32;y++)for(int x=0;x<32;x++)
            assert(m.cell({base[0]+x,base[1]+y,base[2]+z})==before[n++]);
    }
    // A ray through an intrinsic pore travels exactly one extra millimetre.
    Point bare{192,192,-5152};
    Grain::holes(bare,[&](Point at){
        if(at[2]!=-5121)return;
        auto origin=meters(at)+V{.0005f,.0005f,.1f};
        auto hit=m.cast(origin,{0,0,-1});
        assert(hit.valid&&hit.adjacent==at&&hit.at[2]==-5122);
        assert(m.clear(meters(at)+V{.0005f,.0005f,.0005f},0));
    });
    auto shell=m.cast({0,.352f,-4.9f},{0,0,-1});
    assert(shell.valid&&shell.at[2]>-5121&&m.cell(shell.at));
    assert(m.set({shell.at,1,0})&&!m.cell(shell.at));
    assert(m.undo()&&m.cell(shell.at));m.rebuild();
    Point grain{200,199,-5121};
    auto old=m.cell(grain),adjacent=m.cell({201,199,-5121});
    assert(old&&m.clear(p.eye,.12f));
    V eye{.2005f,.1995f,0},forward{0,0,-1};
    assert(m.cast(eye,forward).at==grain);
    assert(m.set({grain,1,0}));
    m.rebuild();
    assert(!m.cell(grain)&&m.cell({201,199,-5121})==adjacent);
    auto h=m.cast(eye,forward);
    assert(h.at[2]==-5122&&h.adjacent==grain);
    int exposed=0;
    for(auto& [id,packet]:m.detail)for(int d=0;d<6;d++)
        for(auto f:packet[d])if((f.code>>7)==1){
            auto q=mm(f.origin+V{.0005f,.0005f,.0005f});q[d/2]+=(d&1)?1:-1;
            exposed+=q==grain;
        }
    assert(exposed==5);
    assert(m.set({{0,0,-6144},1024,4})&&m.cell(grain)==4);
    assert(m.undo()&&!m.cell(grain));
    assert(m.undo()&&m.cell(grain)==old&&!m.undo());
    assert(!m.set({grain,2,0})&&!m.set({{0,0,0},3,5}));
    p.eye=eye;p.tool=0;
    p.play(in,{},.02f,{});assert(p.hit.at==grain);
    in.grip=1;in.dir={1,0,0};in.trigger=true;
    p.play(in,{},.02f,{});assert(p.pinned&&!m.cell(grain));
    in.trigger=false;p.play(in,{},.02f,{});
    in.lx=1;p.play(in,{},.02f,{});assert(p.hit.at[0]==201);
    in={};in.focus=true;in.lift=1;
    p.play(in,{},.4f,{});assert(m.cell(grain)==4);
    assert(m.undo()&&!m.cell(grain));
    for(int z=-6;z>=-7;--z)assert(m.set({{0,0,1024*z},1024,0}));
    assert(m.clear({.4f,.4f,-6.f},.12f));
    m.rebuild();
    p.home();j.sync(p,3);
    p.enter(Portal::Benchmark);
    auto& b=p.bench;
    b.width=1680;b.height=1760;
    for(int i=0;i<200&&!b.done;i++){
        b.collect(i/36.,2.,24.,{9000,3000,2,false});
        b.work(p.world());
    }
    assert(b.done&&b.serial==3&&b.csv.find("saturated")!=std::string::npos);
    assert(!m.cell(grain)&&m.history.size()==3);
    ++p.reportRevision;p.report=b.csv;
    j.sync(p,5,true);assert(!p.saveError);
    // Import the old edit stream. The next write leaves v1 in place.
    fs::rename(path/"strates-2.mine",path/"strates-1.mine");
    Portal copy;Journal other;other.open(copy,path);
    assert(!copy.saveError&&copy.mine->history.size()==3);
    assert(!copy.mine->cell(grain)&&copy.mine->undo());
    copy.changed=true;other.sync(copy,10,true);
    assert(fs::file_size(path/"strates-1.mine")==3*sizeof(Edit));
    assert(fs::file_size(path/"strates-2.mine")==2*sizeof(Edit));
    assert(fs::file_size(path/"strates.csv")==b.csv.size());
    // The bulk counter must match a direct scan of the excavated volume.
    Point at{19968,0,-32};
    int count=0;
    for(int z=0;z<32;z++)for(int y=0;y<32;y++)for(int x=0;x<32;x++)
        count+=m.cell({at[0]+x,y,at[2]+z})!=0;
    Bench drill;drill.room=2;drill.work(m);
    assert(drill.removed==unsigned(count)&&!m.cell(at)&&drill.recent==1);
    std::cout<<b.csv;
    b.begin();b.collect(0,0,0,{0,0,0,true});assert(b.room==1);
    b.collect(1,0,0,{});b.collect(2,0,0,{});assert(b.room==2);
    b.cancel();assert(b.done);
    b.begin();
    for(int i=0;i<4000&&!b.done;i++)b.collect(i/72.,1.,-1.,{});
    assert(b.done&&b.serial==30);
    fs::remove_all(path);
}
