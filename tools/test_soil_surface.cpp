#include "../src/app/SoilSurface.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace OASIS::Matter;
int main(){
    SoilPatch p(.1,1000,2.); // 100 x 100 m, zero initial allocation
    SoilSurface surface(p,40); // 4 x 4 m publication page
    assert(p.Edits().empty() && p.TakeSurfaceChanges().empty());
    assert(surface.Height({50.,50.})==0.);
    p.Transfer({{{0,39},{-1,40},.4},{{999,999},{1000,1000},.7}});
    const auto changes=p.TakeSurfaceChanges();
    assert(changes.size()==4 && p.TakeSurfaceChanges().empty());
    const auto pages=surface.AffectedPages(changes);
    assert(pages.contains({-1,0}) && pages.contains({0,1}));
    assert(pages.contains({24,24}) && pages.contains({25,25}));
    double volume=0.;
    for(auto key:pages){
        const auto triangles=surface.Triangles(key);
        assert(triangles.size()==3200);
        for(const auto& t:triangles){
            double x=0.,y=0.,h=0.;
            for(const auto v:t){
                x+=v.x/3.;y+=v.y/3.;h+=v.heightM/3.;
                assert(std::abs(surface.Height({v.x,v.y})-v.heightM)<1e-10);
            }
            assert(std::abs(surface.Height({x,y})-h)<1e-10);
            volume+=h*.005;
        }
    }
    assert(std::abs(volume)<1e-12);
    assert(std::abs(p.EditedVolumeDelta())<1e-12);
    assert(surface.Height({.05,3.95})<0.);
    assert(surface.Height({-.05,4.05})>0.);
    assert(surface.Height({100.05,100.05})>0.);
    // A history update without material transport has no mesh publication.
    SoilMaterial mud{4500.,800.,.35,.12,300000.,90000.,1.,120000.,.1};
    SoilContactState c{};
    p.Contact(mud,{500,500},c,800.,.04,{-.02,0.},1./120.);
    assert(p.TakeSurfaceChanges().empty());
    std::cout<<"100m soil patch: "<<p.Edits().size()<<" stored columns, "<<pages.size()
             <<" affected pages; signed surface volume m3="<<volume<<'\n';
}
