#include "../src/core/LampFragmentConnectivity.h"
#include <cassert>
#include <iostream>
using namespace oasis::lamp;
Face f(Point a,Point b,Point c,uint32_t id=1){return {{a,b,c},{},false,id};}
int main(){
    auto a=f({0,0,0},{1,0,0},{0,1,0});
    auto edge=f({.25,0,0},{.75,0,0},{.5,-1,0});
    auto crossF=f({.3,.2,-1},{.3,.2,1},{.5,.2,0});
    auto separate=f({0,0,.01},{1,0,.01},{0,1,.01});
    assert(facesTouch(a,edge,1e-8));assert(facesTouch(a,crossF,1e-8));assert(!facesTouch(a,separate,1e-8));
    auto bridge=f({.1,.1,0},{.1,.1,.01},{.2,.1,.005});
    auto bolt=f({2,0,0},{2.01,0,0},{2,0,.01},2);
    std::vector<Face> initial{a,separate,bridge,bolt},cut{a,separate,bolt};
    const auto roots=contactComponents(initial,.00015).root;assert(roots[0]==roots[1]);
    assert(partitionConnected(initial,initial).size()==1);
    auto g=partitionConnected(cut,initial);assert(g.size()==2);assert(g[0].size()+g[1].size()==cut.size());
    assert(partitionConnected(cut,cut).size()==1);
    auto third=f({0,0,.02},{1,0,.02},{0,1,.02});
    auto bridge2=f({.1,.1,.01},{.1,.1,.02},{.2,.1,.015});
    auto initial3=initial;initial3.push_back(third);initial3.push_back(bridge2);auto cut3=cut;cut3.push_back(third);
    assert(partitionConnected(cut3,initial3).size()==3);
    std::cout<<"9 contact and partition assertions passed\n";
}
