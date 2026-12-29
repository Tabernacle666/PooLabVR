#pragma once
#include "World50Gpu.h"
#include <algorithm>
#include <stdexcept>
namespace OASIS::Strates {
inline constexpr unsigned N=32;
struct Grid {
    unsigned w,h;
    static constexpr unsigned Ceil(unsigned a,unsigned b){return (a+b-1)/b;}
    unsigned Pages()const{return Ceil(w,WorldBlock)*Ceil(h,WorldBlock);}
    unsigned Cells()const{return Ceil(w,N)*Ceil(h,N);}
    unsigned Knots()const{return (Ceil(w-1,WorldBlock)+1)*(Ceil(h-1,WorldBlock)+1);}
    unsigned Shared()const{return 3+Ceil(Knots()+Cells(),2)+Ceil(Cells(),2);}
    unsigned Header()const{return Shared()+Pages()+1;}
    unsigned Capacity()const{return std::max(Header(),Ceil(w*h,256));}
};
static_assert(sizeof(Grid)==8&&WorldBlock==128);
size_t Encode(Grid grid,const uint8_t* z3,size_t bytes,uint8_t* output,size_t capacity,char* gpu,int size);
void Restore(Grid grid,unsigned page,const uint8_t* mesh,unsigned common,const uint8_t* words,unsigned count,
             const uint8_t* cover,unsigned labels,unsigned tag,WorldPixels& pixels,float* precise);
}
