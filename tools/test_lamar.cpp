#include "../src/app/LamarGround.h"
#include <cassert>
#include <iostream>
#include "../src/app/BisonSound.h"
#include <set>
#include <numeric>
using namespace OASIS;
int main(int argc,char** argv){
    using namespace Lamar;
    for(unsigned n:{1u,7u,8u,511u,512u,513u,218000u,1000000u,2000000u}){
        std::vector<unsigned char> seen(n);unsigned count=0,groups=0;
        Blocks(n,6.,[&](unsigned id,double,double,unsigned pattern,double,unsigned size){
            assert(size&&size<=64);++groups;
            for(unsigned i=0;i<size;++i){
                const auto key=id+i/block*lanes+i%block;
                assert(key<n&&!seen[key]++);++count;
                const auto m=Member(pattern,i);assert(std::abs(m.x+double(i/block)*spacing-PrairieStagger(float(i%block)))<=4.5);
                for(unsigned leg=0;leg<4;++leg)
                    assert(std::abs(FootX(leg,m.scale,0.)-FootX(leg,m.scale,stance)-stride*stance)<1.e-8);
            }
        });
        assert(count==n);std::cout<<n<<" animals, "<<groups<<" groups\n";
    }
    // A regular rank repeats at 6.4 m. Measure its first harmonic in each
    // formation and verify body clearance across every possible seam.
    for(unsigned p=0;p<patterns;++p){
        double real=0.,imaginary=0.;
        for(unsigned i=0;i<block*block;++i){
            const auto a=Member(p,i);
            real+=std::cos(tau*a.x/spacing);imaginary+=std::sin(tau*a.x/spacing);
            assert(a.z>=1.1&&a.z<=block*breadth-1.1);
            for(unsigned q=0;q<patterns;++q)for(unsigned j=0;j<block*block;++j){
                const auto b=Member(q,j);
                const double dx=std::abs(a.x-b.x),dz=(a.z-b.z)/2.2;
                if(p==q&&i!=j)assert(std::hypot(dx/4.55,dz)>=1.);
                const double margin=std::max(0.,std::abs(dx-block*spacing)-.8);
                assert(std::hypot(margin/4.55,dz)>=1.);
            }
        }
        const auto alignment=std::hypot(real,imaginary)/(block*block);
        std::cout<<"Rank harmonic "<<p<<" = "<<alignment<<std::endl;
        assert(alignment<.3);
    }
    for(double time:{0.,10.,230.,2088.}){
        std::set<unsigned> reference,local;
        const auto close=[&](unsigned id,double x,double z,unsigned,double,unsigned){
            if(std::abs(x)<94.&&std::abs(z-300.)<68.)reference.insert(id);
        };
        Blocks(2000000,time,close);
        LocalBlocks(2000000,time,0.,300.,[&](unsigned id,double x,double z,unsigned,double,unsigned){
            if(std::abs(x)<94.&&std::abs(z-300.)<68.)local.insert(id);
        });
        assert(local==reference);
    }
    assert(Rate(0.,1000.)>72.&&Rate(4000.,1000.)==24.);
    assert(Detail(1.,1000.)==0&&Detail(4000.,1000.)==5);
    auto check=[](const Model& m){
        assert(!m.indices.empty()&&m.indices.size()%3==0);
        for(const auto& v:m.vertices){
            assert(std::isfinite(v.p.x+v.p.y+v.p.z));
            assert(std::isfinite(v.n.x+v.n.y+v.n.z)&&v.color<16);
        }
        for(auto i:m.indices)assert(i<m.vertices.size());
    };
    for(unsigned tier=0;tier<4;++tier){
        Model m;m.Body(tier);
        if(tier<3)m.Coat(tier==0?12400:tier==1?1300:160);
        check(m);
        for(int j=0;j<72;++j){
            Model gait;gait.Legs(tier,j/72.);
            check(gait);
            if(j==0)std::cout<<"Individual tier "<<tier<<" triangles "<<(m.indices.size()+gait.indices.size())/3<<"\n";
        }
    }
    for(int j=0;j<16;++j)for(bool tiny:{false,true}){
        Model m;m.Distant(j/16.,tiny);check(m);
    }
    Clock clock;clock.Advance(0,true,false);clock.Advance(.01,true,false);clock.Advance(.02,true,true);
    clock.Advance(200,true,false);clock.Advance(201,true,true);assert(clock.seconds==.01);
    clock.Advance(201.01,true,false);assert(std::abs(clock.seconds-.02)<1.e-7);
    assert(argc==2);
    ActiveEarthAtlas=std::make_unique<EarthAtlas>(argv[1]);
    const auto& atlas=*ActiveEarthAtlas;
    PlanetSurface planet{};LamarValley v;
    const auto outside=v.Relative(0,-1200);
    const auto h=atlas.At(outside).height;
    population=218000;
    assert(h==atlas.At(outside).height);
    auto floor=[&](double x,double z){
        auto p=v.Relative(x,z);
        assert(!atlas.At(p).Water());
        return planet.RadialContact(planet.body.center+p).value();
    };
    auto a=floor(0,hillZ),b=floor(0,0);
    std::cout<<"Eye hill "<<planet.body.Altitude(a)<<" m, leading lane "<<planet.body.Altitude(b)<<" m\n";
    assert(planet.body.Altitude(a)>planet.body.Altitude(b)+5.);
    // Check line of sight on the actual triangulated ground. Sampling the
    // analytic height alone would allow the starting eye behind the crest.
    const auto camera=a+planet.body.Up(a)*1.42;
    double clearance=1000.;
    for(double x:{-115.,-30.,0.})for(double z:{1.5,35.,150.,350.}){
        const auto target=floor(x,z)+v.up*1.88;
        const double len=(target-camera).Length();
        for(double d=1.;d<len-2.;d+=1.){
            const auto p=camera+(target-camera)*(d/len);
            const auto q=v.Local(p-planet.body.center);
            const auto bed=floor(q.x,q.z);
            const auto grass=atlas.At(p-planet.body.center).Grass()?PrairieHeight(q.x,q.z,1.):0.;
            clearance=std::min(clearance,q.y-planet.body.Altitude(bed)-grass);
        }
    }
    std::cout<<"Valley clearance "<<clearance<<" m"<<std::endl;
    assert(clearance>0.);
    auto paths=Paths(a,20.,population,planet.body);
    auto huge=Paths(a,20.,2000000,planet.body);
    for(unsigned j=0;j<4;++j){
        assert(paths[j].emitted>paths[j+4].emitted);
        assert(paths[j].gain>paths[j+4].gain&&paths[j+4].gain>0.);
        assert(huge[j].gain<paths[j].gain*1.3);
    }
    Pressure pressure;double power=0.;
    for(int blockIndex=0;blockIndex<50;++blockIndex){
        const double dt=pressure.Step(paths[0].emitted+blockIndex*1024./48000.,1024,48000.);
        for(int j=0;j<1024;++j){
            const double y=pressure.Sample(dt,0,paths[0].presence);
            assert(std::isfinite(y)&&std::abs(y)<=1.);power+=y*y;
        }
    }
    assert(power>10.);
    std::cout<<"Direct to echo delay "<<paths[0].emitted-paths[4].emitted<<" s, RMS "<<std::sqrt(power/51200.)<<"\n";
    const auto closeEar=b+v.up*1.72;
    int impacts=0;double closePower=0.;
    std::array<Pressure,4> mix;
    for(int sample=0;sample<48000;sample+=1024){
        const double t=19.+sample/48000.;
        auto field=Paths(closeEar,t,population,planet.body);
        for(int j=0;j<4;++j){
            for(auto hit:field[j].feet)if(hit.gain>0.)++impacts;
            mix[j].SetFeet(field[j].feet,t);
            for(int i=0;i<1024;++i){
                const double y=mix[j].Close(1./48000.,j);
                assert(std::isfinite(y)&&std::abs(y)<.11);closePower+=y*y;
            }
        }
    }
    assert(impacts>0&&closePower>0.);
    // Full passage folds the canopy early but breaks roots progressively.
    // Sample the same ground with different traffic, not different frames.
    float prior=0.f;
    for(unsigned rows:{1u,100u,425u,1000u}){
        float bare=0.f;
        for(int j=0;j<128;++j)for(int i=0;i<128;++i){
            const float x=i*.31f,z=20.f+j*.3f,heads=float(rows*lanes);
            auto p=PrairieAt(x,z,800.f,heads);
            assert(p.passes==float(rows)&&p.folded>0.f);
            assert(PrairieAt(x,z,0.f,heads).work==0.f);
            assert(PrairieAt(x,z,805.f,heads).work==p.work);
            assert(PrairieAt(x+12000.f,z,800.f,heads).work==0.f);
            bare+=p.bare;
        }
        bare/=128.f*128.f;
        std::cout<<rows<<" passages, exposed fraction "<<bare<<std::endl;
        assert(rows==1?bare==0.f:bare>prior&&bare<1.f);
        prior=bare;
    }
    ActiveEarthMatter=std::make_unique<EarthMatter>(atlas);
    EarthSoilAdmission soil(atlas,planet);
    unsigned torn=0,intact=0;
    soil.Migration(400.,population);
    for(int j=0;j<80;++j){
        const auto site=v.Relative(5.+j*.47,25.+j*.37);
        const auto column=ActiveEarthMatter->Column(site);
        assert(column.cover==Matter::SoilCover::Grass);
        if(column.rooted)++intact;
        else{
            ++torn;
            assert(ActiveEarthMatter->SurfaceKind(site)==4u);
            assert(column.coverWorkJm2==ActiveEarthMatter->Column(site).coverWorkJm2);
        }
    }
    assert(intact&&torn);
    // A late chart must observe the very same wear law when first resolved.
    const auto late=floor(10.,38.);
    auto fresh=soil.Acquire(late);assert(fresh);
    const auto cell=fresh->patch.Key(fresh->Local(late));
    const auto radial=fresh->Radial({(cell.x+.5)*.1,(cell.y+.5)*.1});
    const auto expected=ActiveEarthMatter->passage->Work(radial);
    const auto read=fresh->patch.Read(cell);
    assert(read.rooted==(expected<1.)&&read.coverWorkJm2>0.);
    soil.Migration(400.,population);
    assert(fresh->patch.Read(cell).coverWorkJm2==read.coverWorkJm2);
    auto* r=soil.Admit(b);assert(r);
    const double volume=r->patch.EditedVolumeDelta();
    assert(soil.Hoof(b,v.along,v.across,16800.,.097));
    const double delta=r->patch.EditedVolumeDelta()-volume;
    assert(std::abs(delta)<1.e-7);
    soil.Tick(.014);
    const auto changes=soil.SnapshotChanges();
    std::cout<<"Soil updates "<<changes.size()<<" volume delta "<<delta<<"\n";
    assert(!changes.empty());
    Ground g{planet};
    Tracks tracks;tracks.Begin();
    auto animal=Member(0,0);
    auto eye=v.Local(b-planet.body.center);
    const auto visit=[&]{tracks.Visit(g,soil,eye,1.,1,0,0,animal,.45,[](WorldPoint,double){});};
    visit();assert(tracks.applied>0);
    tracks.Begin();visit();assert(!tracks.applied);
    Tracks history;history.Begin();history.Wake(g,soil,eye,400.,population);
    assert(history.applied>0);
    for(int i=0;i<20&&history.applied;++i){
        history.Begin();history.Wake(g,soil,eye,400.,population);
    }
    assert(!history.applied);
    std::cout<<"Historical hoof contacts "<<history.struck.size()<<" then stable\n";
    std::cout<<"Soil "<<r->patch.CellSize()<<" m\n";
}
