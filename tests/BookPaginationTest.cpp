#include "../src/app/BookPagination.h"
#include <cassert>
using namespace OASIS::Paper;
int main(){
    const auto catalog=FaceCatalog({"cover","Page 03","Page 01","Page 00","Page 02"});
    assert((catalog==std::vector<unsigned>{3,2,4,1}));
    assert((FaceCatalog({"Page 00","Page 01","Page 00"})==std::vector<unsigned>{0,1}));
    bool rejected=false;
    try{FaceCatalog({"Page 00","Page 02"});}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    Pagination p;p.Reset(2002);
    assert(p.Leaves()==1000&&p.Spreads()==1001);
    assert(p.Visible(true,0)==0&&p.Visible(false,0)==1);
    assert(p.Visible(true,1000)==2000&&p.Visible(false,1000)==2001);
    assert(p.Detach(0)&&p.Detach(1)&&!p.Detach(1));
    assert(p.Target(0,1)==3&&p.Visible(false,0)==5);
    assert(p.Target(3,-1)==2&&p.Visible(true,2)==0);
    assert(p.Detach(999)&&p.Visible(false,999)==2001);
    assert(p.RemovedBefore(2)==2&&p.Removed()==3);
    p.Reset(2000002);
    assert(p.Target(999999,1)==1000000&&p.Removed()==0);
    assert(p.Detach(500000)&&p.Target(500000,1)==500002);
    p.Reset(2);assert(p.Leaves()==0&&p.Target(0,1)==-1);
}
