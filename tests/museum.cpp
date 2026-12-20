#include "../maree/Game.h"
#include "../museum/Report.h"
#include "../museum/Lettering.h"
#include "../museum/Trials.h"
#include <cassert>
#include <iostream>

using namespace OASIS::Maree;
using namespace OASIS::Raster;
static Input focused(){Input in{};in.focus=true;return in;}
static Museum tour(int hz, bool slow, bool spike){
    Museum m;
    m.begin();
    double t=0;
    auto in=focused();
    Lettering labels;
    while(m.active){
        m.advance(t,in,in,-1,.1);
        assert(!labels.update(m) && labels.size()==0);
        if(m.exhibit()){
            assert(m.room==tourOrder[m.visitIndex]);
            m.surface=m.calibration();
            m.projectedPixels=m.surface.pixels(1680,1760,0,0);
            m.triangles=m.surface.triangles();
            assert(m.clip==1+2*m.room || m.clip==2+2*m.room);
        }
        assert(m.total<210);
        t+=spike && m.level==2 && !m.rested?.12:slow && m.level>=3?1./36:1./hz;
    }
    assert(m.publish && m.report.complete);
    assert(m.room==exhibits);
    return m;
}
int main(){
    assert(Hud::pick(MainMenu,Strategy,510,30)==140);
    assert(Hud::pick(MainMenu,Strategy,800,30)==141);
    Sculpture props;
    props.build();
    assert(props.objects[0].count==768*3 && props.objects[1].count==48*3);
    static_assert(rooms==8 && exhibits==14);
    static_assert(Choir::maxGroups*16>=Museum::loads[9][levels-1]);
    for(int id:{0,1,2,3,5,7}){
        assert(std::find(tourOrder.begin(),tourOrder.end(),id)==tourOrder.end());
        assert((props.objects[id].count>0)==(id<facets));
    }
    for(int id:tourOrder){
        Museum m;
        m.begin();m.enter(id);
        assert((props.objects[id].count>0)==(id<facets));
        for(int k=0;k<levels;++k){
            m.level=k;
            if(k)assert(m.quantity()>Museum::loads[id][k-1]);
            auto v=m.calibration();
            if(id<facets){assert(v.grid==0);continue;}
            assert(v.triangles()==2*v.grid*v.grid*v.layers);
            assert(v.grid==unsigned(id==facets?m.quantity():1));
            assert(v.layers==unsigned(id==overlap?m.quantity():1));
            assert(v.materialPasses==unsigned(id==material?m.quantity():id==coverage?96:id==overlap?4:1));
            double area=id==coverage?.01*m.quantity():id==overlap?.2025:.36;
            assert(std::abs(v.area(0,0)-area)<1.e-6);
            assert(v.area(.99f,0)<area && v.area(2.f,0)==0);
        }
    }
    auto normal=tour(72,false,false), faster=tour(144,false,false);
    auto slow=tour(72,true,false), spike=tour(72,false,true);
    assert(!normal.report.failed && normal.report.used==rooms*levels && normal.total<160);
    assert(std::abs(normal.total-faster.total)<.3);
    assert(slow.report.failed==rooms && slow.report.used==4*rooms && slow.total<normal.total);
    assert(!spike.report.failed && spike.report.used==3*rooms);
    for(int j=0;j<rooms;j++){
        const auto& step=normal.report.rows[levels*j+7];
        assert(step.room==j+1 && step.load==Museum::loads[tourOrder[j]][7]);
        assert(std::string(normal.report.rows[11*j+10].result)=="ceiling");
        assert(std::string(slow.report.rows[4*j+3].result)=="saturated");
        assert(std::string(spike.report.rows[3*j+2].result)=="guard");
    }
    auto in=focused();
    Museum m;
    m.begin();
    m.advance(0,in,in,-1,0);
    m.advance(2,{},in,-1,0);
    m.advance(120,in,{},-1,0);
    assert(m.total==0);
    auto leave=in;leave.b=true;
    m.advance(121,leave,in,-1,0);
    assert(!m.active && m.publish && !m.report.complete);
    for(int j=0;j<5;j++){
        auto key=Hud::tileKey(j);
        assert(Hud::pick(ArcadeMenu,Strategy,key.cx(),key.cy())==150+j);
        Museum g;
        g.begin(j);
        Lettering overlay;
        assert(overlay.update(g) && overlay.size()>0);
        Museum cold;
        cold.begin();
        assert(!overlay.update(cold) && overlay.size()==0);
        auto old=in;
        for(int tick=0;tick<72*16 && !g.won;tick++){
            auto aim=in;
            aim.aim={g.targetX,g.targetY,0};
            aim.trigger=j==2 || tick%72==0;
            g.advance(tick/72.,aim,old,-1,0);
            old=aim;
        }
        assert(g.won && g.score==8);
        g.advance(20,leave,in,-1,0);
        assert(!g.active && !g.publish);
    }
    std::ifstream asset("museum/guide.adpcm",std::ios::binary);
    std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(asset),{});
    Guide guide;
    assert(guide.load(bytes.data(),bytes.size()));
    for(auto& clip:guide.clips){
        assert(clip.size()>22050 && clip.size()<22050*7.35);
        assert(*std::max_element(clip.begin(),clip.end())>.15f);
    }
    for(int sign:{-1,1}){
        Ears ears;
        int left=-1,right=-1;
        for(int i=0;i<2400;i++){
            float l=0,r=0;
            ears.mix(i==2300?1.f:0.f,float(sign),0,l,r);
            if(left<0 && l>.01f)left=i;
            if(right<0 && r>.01f)right=i;
        }
        assert(left>=2300 && right>=2300 && (left-right)*sign>=29);
    }
    auto dest=std::filesystem::temp_directory_path()/("oasis-tour-"+std::to_string(Museum::clock()));
    std::filesystem::create_directory(dest);
    {MuseumWriter writer;writer.collect(slow,dest);}
    std::ifstream f(dest/"museum.csv");
    std::string line;
    std::getline(f,line);std::getline(f,line);
    assert(line.find(",SATURATION,8,8,")!=std::string::npos);
    std::getline(f,line);
    for(int i=0;i<slow.report.used;++i){
        std::getline(f,line);
        assert(std::count(line.begin(),line.end(),',')==18);
        int j=i/4;
        assert((line.find(",,,,,,")!=std::string::npos)==(j<4));
        assert(line.starts_with(std::to_string(j+1)+","+std::to_string(i%4)+","+units[tourOrder[j]]+","));
    }
    f.close();
    Museum broken;
    broken.begin();
    assert(broken.fixed());
    bool sawLast=false;
    for(int i=0;i<20000 && broken.active;++i){
        broken.advance(double(i)/72,in,in,-1,1);
        if(broken.visitIndex==5 && broken.level==1)broken.recover();
        if(broken.visitIndex==rooms-1)sawLast=true;
    }
    assert(sawLast && broken.report.complete && !broken.fixed());
    assert(std::string(broken.report.rows[56].result)=="error");
    Museum stall;
    stall.begin();
    stall.advance(0,in,in,-1,0);
    stall.advance(6,in,in,-1,0);
    stall.advance(90,in,in,-1,0);
    assert(stall.room==tourOrder[1] && std::string(stall.report.rows[0].result)=="timeout");
    // Simulate loss of the entire process, then restart the next room.
    {MuseumWriter writer;writer.collect(stall,dest);}
    Museum restart;
    MuseumWriter::restore(restart,dest);
    assert(restart.resumeRoom==2 && restart.report.used==2);
    assert(std::string(restart.report.rows[1].result)=="restart");
    restart.begin();
    restart.advance(0,in,in,-1,0);
    restart.advance(6,in,in,-1,0);
    assert(restart.room==tourOrder[2] && restart.report.used==2);
    restart.advance(7,leave,in,-1,0);
    {MuseumWriter writer;writer.collect(restart,dest);}
    assert(!std::filesystem::exists(dest/"museum.resume"));
    std::filesystem::remove_all(dest);

    Colony ants;
    Choir choir;
    Museum exhibit;
    exhibit.begin();exhibit.enter(8);exhibit.level=1;exhibit.time=10.;
    assert(ants.update(exhibit) && ants.visible==6144);
    auto first=ants.ants[0];
    exhibit.time+=1./72;
    assert(ants.update(exhibit) && ants.ants[0].x!=first.x);
    exhibit.enter(9);exhibit.level=1;exhibit.time=9.;
    assert(choir.mix(exhibit) && exhibit.workers==64);
    double stereo=0;
    for(int j=0;j<667;j++){auto p=choir.next();stereo+=std::abs(p.l-p.r);}
    assert(stereo>0.1);
    choir.reset();
    assert(choir.next().l==0);
    Museum arcade;
    arcade.begin(4);assert(!arcade.fixed());
    std::cout<<"Tour seconds (72, 144, overload, spike): "<<normal.total<<" "<<faster.total<<" "<<slow.total<<" "<<spike.total<<"\n";
}
