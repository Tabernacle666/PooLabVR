#include "../maree/Game.h"
#include "../museum/Report.h"
#include "../museum/Lettering.h"
#include "../museum/Spatial.h"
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
        labels.update(m);
        assert(labels.size() && labels.size()<Lettering::maxVertices);
        assert(m.total<110);
        t+=spike && m.level==2 && !m.rested?.12:slow && m.level>=3?1./36:1./hz;
    }
    assert(m.publish && m.report.complete);
    return m;
}
int main(){
    assert(Hud::pick(MainMenu,Strategy,510,30)==140);
    assert(Hud::pick(MainMenu,Strategy,800,30)==141);
    Sculpture props;
    props.build();
    assert(props.objects[0].count==768*3 && props.objects[1].count==48*3);
    auto normal=tour(72,false,false), faster=tour(144,false,false);
    auto slow=tour(72,true,false), spike=tour(72,false,true);
    assert(!normal.report.failed && normal.report.used==55 && normal.total<104);
    assert(std::abs(normal.total-faster.total)<.3);
    assert(slow.report.failed==5 && slow.report.used==20 && slow.total<normal.total);
    assert(!spike.report.failed && spike.report.used==15);
    for(int j=0;j<5;j++){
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
    assert(line.find(",SATURATION,5,")!=std::string::npos);
    f.close();
    std::filesystem::remove_all(dest);
    std::cout<<"Tour seconds (72, 144, overload, spike): "<<normal.total<<" "<<faster.total<<" "<<slow.total<<" "<<spike.total<<"\n";
}
