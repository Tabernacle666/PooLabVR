#include "../src/app/BookPhysicalProfile.h"
#include <cassert>
using namespace OASIS::Paper;
int main(){
    Profile a,b,c;
    a.complete=b.complete=c.complete=true;
    b.format={.120f,.180f,.004f,.003f};
    b.stock=*StockRecipe("newsprint");b.binding=*BindingRecipe("cloth-green");
    c.format={.245f,.320f,.007f,.004f};c.stock=*StockRecipe("coated");
    a.depth=BlockDepth(a.stock,160);b.depth=BlockDepth(b.stock,110);c.depth=BlockDepth(c.stock,700);
    for(const auto& p:{a,b,c}){
        const auto s=ScaleLeaf(a.format,a.stock.caliper,p);
        assert(std::abs(a.format.width*s.x-p.format.width)<1.e-6f);
        assert(std::abs(a.format.height*s.y-p.format.height)<1.e-6f);
        assert(std::abs(a.stock.caliper*s.z-p.stock.caliper)<1.e-8f);
        assert(p.Thickness(0,100)==p.stock.caliper);
        assert(p.ClosedThickness()>p.depth);
    }
    assert(ShelfOverlap(0,.8f+a.format.CoverHeight()/2,a.format.CoverHeight(),a.ClosedThickness(),
                         .005f,.8f+b.format.CoverHeight()/2,b.format.CoverHeight(),b.ClosedThickness()));
    assert(!ShelfOverlap(0,.8f+a.format.CoverHeight()/2,a.format.CoverHeight(),a.ClosedThickness(),
                         .10f,.8f+b.format.CoverHeight()/2,b.format.CoverHeight(),b.ClosedThickness()));
    assert(!ShelfOverlap(0,.8f+a.format.CoverHeight()/2,a.format.CoverHeight(),a.ClosedThickness(),
                         0,1.2f+b.format.CoverHeight()/2,b.format.CoverHeight(),b.ClosedThickness()));
}
