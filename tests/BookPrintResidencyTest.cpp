#include "../src/app/BookPrintResidency.h"
#include <cassert>
using OASIS::Paper::PrintResidency;
int main(){
    PrintResidency r;r.Reset(3);
    for(int i=0;i<3;++i)r.Assign(r.Victim({}),i);
    assert(r.Victim({0,1,2})==-1);
    r.Touch(0);
    assert(r.Victim({2})==1);
    r.Assign(1,2000000);
    assert(r.Find(1)<0&&r.Find(2000000)==1);
    for(int i=2000001;i<2100000;++i){
        r.Assign(r.Victim({0,2}),i);
        assert(r.Find(0)==0&&r.Find(2)==2&&r.Find(i)==1);
    }
    assert(r.Capacity()==3);
    // Incompatible raster shapes may never evict each other's slots.
    PrintResidency mixed;mixed.Reset(4);
    mixed.Assign(0,10);mixed.Assign(1,11);mixed.Assign(2,100);mixed.Assign(3,101);
    assert(mixed.Victim({10,11},0,2)==-1);
    assert(mixed.Victim({100},2,2)==3);
    assert(mixed.Victim({},0,2)==0);
    assert(mixed.Victim({},4,0)==-1);
}
