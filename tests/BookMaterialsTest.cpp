#include "../src/app/BookMaterials.h"
#include <cassert>
using namespace OASIS::Paper;
int main(){
    for(auto name:StockNames){
        auto s=StockRecipe(name);
        assert(s&&ValidStock(*s));
        assert(BlockDepth(*s,0)>0.f);
        assert(std::abs(BlockDepth(*s,1000)-1002.f*s->caliper)<1.e-6f);
        assert(s->transmission>=0.f&&s->transmission<=1.f);
        assert(s->soundPitch>0.f&&s->soundGain>0.f);
        assert(s->fibreScale>0.f);
    }
    for(auto name:BindingNames){
        auto b=BindingRecipe(name);
        assert(b&&b->boardThickness>0.f&&b->roughness>=0.f&&b->roughness<=1.f);
    }
    const auto bible=*StockRecipe("bible"),card=*StockRecipe("card"),rag=*StockRecipe("laid-rag");
    assert(bible.caliper<rag.caliper&&bible.transmission>rag.transmission);
    assert(bible.flexibility>rag.flexibility&&card.flexibility<rag.flexibility);
    assert(card.tearWork>rag.tearWork&&bible.tearWork<rag.tearWork);
    assert(!StockRecipe("unknown")&&!BindingRecipe("unknown"));
    auto custom=bible;
    assert(OverrideStock(custom,"0.00005 - - - 0.8"));
    assert(custom.caliper==.00005f&&custom.grammage==bible.grammage&&custom.roughness==.8f);
    assert(!OverrideStock(custom,"- - - - 4")&&custom.roughness==.8f);
    assert(!OverrideStock(custom,"- - -")&&!OverrideStock(custom,"- - - - - extra"));
    assert(!OverrideStock(custom,"nan - - - -")&&!OverrideStock(custom,"0 - - - -"));
}
