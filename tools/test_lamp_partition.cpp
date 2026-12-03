#include "../src/core/LampFragmentPartition.h"
#include <cassert>
#include <iostream>
using namespace oasis::lamp;
Face cap(double y,double n,bool generated=true){return {{{{0,y,0},{1,y,0},{0,y,1}}},{0,n,0},generated};}
Face span(double low,double high){return {{{{0,low,0},{1,high,0},{0,high,1}}},{1,0,0},false};}
int main(){
    std::vector<Face> cut{span(0,1),cap(1,1),cap(1.02,-1),span(1.02,3)};
    auto p=partition(cut);assert(p.size()==2&&p[0].size()==2&&p[1].size()==2);
    auto notch=cut;notch.push_back(span(.9,1.1));assert(partition(notch).size()==1);
    auto original=cut;original[1].cap=original[2].cap=false;assert(partition(original).size()==1);
    auto wrong=cut;wrong[2].normal={0,1,0};assert(partition(wrong).size()==1);
    auto third=cut;third[3]=span(1.02,2);third.push_back(cap(2,1));third.push_back(cap(2.02,-1));third.push_back(span(2.02,3));assert(partition(third).size()==3);
    auto rotated=cut;for(auto& f:rotated){auto rotate=[](Point p){return Point{(p.x-p.y)*.7071067811865475,(p.x+p.y)*.7071067811865475,p.z};};for(auto& p:f.p)p=rotate(p);f.normal=rotate(f.normal);}assert(partition(rotated).size()==2);
    auto tiny=cut;tiny[2]=cap(1.000001,-1);tiny[3]=span(1.000001,3);assert(partition(tiny).size()==1);
    std::cout<<"7 separation-certificate tests passed\n";
}
