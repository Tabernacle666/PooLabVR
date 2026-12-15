#include "../src/app/BookLibraryLayout.h"
#include <cassert>
using namespace OASIS::Paper;
int main(){
    std::map<int,ShelfBounds> planes;
    const auto shelf=[&](float y){
        auto& s=planes[int(std::lround(y*1000))];s.y=y;
        s.Add(.15f,-.48f,-.16f,.48f,-.16f,.48f,.16f);
        s.Add(.15f,-.48f,-.16f,.48f,.16f,-.48f,.16f);
    };
    shelf(.78f);shelf(.80f);shelf(1.10f);shelf(1.12f);shelf(1.44f);shelf(1.46f);
    const auto slots=LibrarySlots(planes,.177f,.243f,.055f);
    assert(slots.size()>4);
    for(size_t i=0;i<slots.size();++i){
        const auto& s=slots[i];
        assert(std::abs(s.y-(.80f+.243f*.5f))<1.e-5f||
               std::abs(s.y-(1.12f+.243f*.5f))<1.e-5f);
        assert(s.x>-.48f&&s.x<.48f&&s.z>=-.16f);
        for(size_t j=0;j<i;++j)
            assert(std::abs(s.y-slots[j].y)>.1f||std::abs(s.x-slots[j].x)>=.0799f);
    }
    auto initial=InitialCopies(slots,2);
    assert(initial.size()==2&&initial[0]!=initial[1]);
    assert(std::abs(slots[initial[0]].y-slots[initial[1]].y)>.01f||
           std::abs(slots[initial[0]].x-slots[initial[1]].x)>=.13f);
    assert(LibrarySlots(planes,.40f,.243f,.055f).empty());
    assert(LibrarySlots(planes,.177f,.35f,.055f).empty());
}
