// Standalone gesture tests, independent of the Windows/OpenXR runtime.
#include "../src/app/BookGesture.h"
#include <cassert>

using OASIS::BookGesture;
int main(){
    BookGesture g;
    g.held=g.reading=true;g.opening=1.f;
    using Sound=BookGesture::Sound;
    auto step=[&](float x,float y,float z,bool pinch,bool material,int f,int b,bool firm=false){
        return g.Turn(x,y,z,true,pinch,material,f,b,true,firm,.02f);
    };
    // A missing first leaf: the next attached leaf takes us to spread 2.
    step(0,0,0,false,true,2,-1);
    assert(step(.158f,0,0,true,true,2,-1)==Sound::LiftCorner);
    for(int i=0;i<24;++i)step(-.158f,0,0,true,true,2,-1);
    for(int i=0;i<64;++i)step(-.158f,0,0,false,true,2,-1);
    assert(g.spread==2&&g.direction==0);
    // Backward navigation skips the same removed leaf.
    step(0,0,0,false,true,3,0);
    assert(step(-.158f,0,0,true,true,3,0)==Sound::LiftCorner);
    for(int i=0;i<24;++i)step(.158f,0,0,true,true,3,0);
    for(int i=0;i<64;++i)step(.158f,0,0,false,true,3,0);
    assert(g.spread==0&&g.direction==0);
    // Grasping the missing corner must not initiate a turn.
    step(0,0,0,false,true,1,-1);
    assert(step(.158f,-.08f,0,true,false,1,-1)==Sound::None);
    assert(g.direction==0);
    // Neither a fast swipe nor a strong pull with grip alone can tear.
    step(0,0,0,false,true,1,-1);
    assert(step(.158f,0,0,true,true,1,-1)==Sound::LiftCorner);
    for(int i=0;i<100;++i)
        assert(step(.34f,0,.03f,true,true,1,-1)!=Sound::Tear);
    // Additional finger pressure without tension does not tear either.
    for(int i=0;i<100;++i)
        assert(step(.158f,0,0,true,true,1,-1,true)!=Sound::Tear);
    // Both grip and trigger plus sustained tension are necessary.
    bool torn=false;
    for(int i=0;i<20&&!torn;++i)
        torn=step(.34f,0,.03f,true,true,1,-1,true)==Sound::Tear;
    assert(torn);
    g.ClearTurn();
    assert(g.spread==0&&g.direction==0);
    g.spread=999;
    step(0,0,0,false,true,1000,998);
    assert(step(.158f,0,0,true,true,1000,998)==Sound::LiftCorner);
    for(int i=0;i<24;++i)step(-.158f,0,0,true,true,1000,998);
    for(int i=0;i<64;++i)step(-.158f,0,0,false,true,1000,998);
    assert(g.spread==1000&&g.direction==0);
}
