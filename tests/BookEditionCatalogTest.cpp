#include "../src/app/BookEditionCatalog.h"
#include "../src/app/BookPagination.h"
#include <cassert>
using namespace OASIS::Paper;
int main(){
    EditionCatalog c;
    auto a=c.Add(400),b=c.Add(202),d=c.Add(2002);
    assert(c.Face(a,1)==1&&c.Face(b,1)==401&&c.Face(d,1)==603);
    assert(c.Total()==2604&&c.At(d).count==2002);
    Pagination first,copy,other;
    first.Reset(c.At(a).count);copy.Reset(c.At(a).count);other.Reset(c.At(b).count);
    first.Detach(0);
    assert(first.Visible(false,0)==3&&copy.Visible(false,0)==1);
    assert(c.Face(b,other.Visible(false,0))==401);
    bool rejected=false;try{c.Face(b,202);}catch(const std::out_of_range&){rejected=true;}
    assert(rejected);
    for(int i=0;i<50;++i)c.Add(2002);
    assert(c.Size()==53&&c.Total()==102704);
}
