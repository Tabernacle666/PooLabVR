#include "../src/app/BookGesture.h"
#include <cassert>
using OASIS::BookGesture;
int main(){
    BookGesture open;
    assert(open.EvaluateGrip(.90f,true,true));
    open.EvaluateGrip(.10f,true,true);
    assert(open.held&&open.reading&&open.opening>.8f);
    open.spread=37;
    open.EvaluateGrip(.10f,true,false,true);
    assert(!open.held&&!open.reading&&open.opening==1.f&&open.spread==37);
    open.EvaluateGrip(.10f,true,false,true);
    assert(!open.held&&open.opening==1.f);
    assert(open.EvaluateGrip(.90f,true,false,true));
    // With a firm grip, the closed volume survives arm extension.
    BookGesture closed;
    assert(closed.EvaluateGrip(1.f,true,true));
    closed.EvaluateGrip(1.f,true,false,true);
    assert(closed.held&&!closed.reading&&closed.opening==0.f);
    closed.EvaluateGrip(.50f,true,false,true);
    assert(closed.held&&closed.opening==0.f);
    closed.EvaluateGrip(0.f,true,false,true);
    assert(!closed.held&&closed.opening==0.f);
    BookGesture turn;
    assert(turn.EvaluateGrip(.90f,true,true));
    turn.EvaluateGrip(.10f,true,true);
    turn.spread=12;
    turn.Turn(0,0,0,true,false,true,13,11,true,false,.02f);
    turn.Turn(.158f,0,0,true,true,true,13,11,true,false,.02f);
    for(int i=0;i<25;++i)turn.Turn(-.158f,0,0,true,true,true,13,11,true,false,.02f);
    assert(turn.progress>.5f);
    turn.EvaluateGrip(.1f,true,false,true);
    assert(!turn.held&&turn.opening==1.f&&turn.spread==13&&turn.direction==0);
    // A hand 40 cm forward and 40 cm below the eyes is still within reach.
    assert(!BookGesture::ArmExtended(0.f,.40f));
    assert(!BookGesture::ArmExtended(.20f,.40f));
    assert(BookGesture::ArmExtended(.20f,.48f));
    // The reading zone may overlap the extension threshold. Releasing a
    // closed book there must never reopen it or drop it as an open volume.
    BookGesture overlap;
    assert(overlap.EvaluateGrip(1.f,true,true));
    overlap.EvaluateGrip(.1f,true,true);
    assert(overlap.held&&overlap.opening>.8f);
    overlap.EvaluateGrip(1.f,true,true);
    assert(overlap.held&&overlap.opening==0.f);
    overlap.EvaluateGrip(.5f,true,true,true);
    assert(overlap.held&&!overlap.reading&&overlap.opening==0.f);
    overlap.EvaluateGrip(0.f,true,true,true);
    assert(!overlap.held&&overlap.opening==0.f);
    // Moving out of the reading zone without extending the arm is not a drop.
    BookGesture nearby;
    nearby.EvaluateGrip(.90f,true,true);
    nearby.EvaluateGrip(.10f,true,true);
    nearby.EvaluateGrip(.10f,true,false,false);
    assert(nearby.held&&nearby.opening>.8f);
}
