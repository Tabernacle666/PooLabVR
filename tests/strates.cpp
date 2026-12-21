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
    Point grain{200,200,-5121};
    auto old=m.cell(grain);
    assert(old&&m.clear(p.eye,.12f));
    V eye{.2005f,.2005f,0},forward{0,0,-1};
    assert(m.cast(eye,forward).at==grain);
    assert(m.set({grain,1,0}));
    m.rebuild();
    assert(!m.cell(grain)&&m.cell({201,200,-5121})==old);
    auto h=m.cast(eye,forward);
    assert(h.at[2]==-5122&&h.adjacent==grain);
    int exposed=0;
    for(auto& [id,faces]:m.surface)for(auto f:faces)if(f.size==1){
        auto q=f.at;q[f.dir/2]+=(f.dir&1)?1:-1;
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
    Portal copy;Journal other;other.open(copy,path);
    assert(!copy.saveError&&copy.mine->history.size()==3);
    assert(!copy.mine->cell(grain)&&copy.mine->undo());
    assert(fs::file_size(path/"strates.csv")==b.csv.size());
    std::cout<<b.csv;
    b.begin();b.collect(0,0,0,{0,0,0,true});assert(b.room==1);
    b.collect(1,0,0,{});b.collect(2,0,0,{});assert(b.room==2);
    b.cancel();assert(b.done);
    b.begin();
    for(int i=0;i<4000&&!b.done;i++)b.collect(i/72.,1.,-1.,{});
    assert(b.done&&b.serial==30);
    fs::remove_all(path);
}
