#include "World50Gpu.h"
#include <fstream>
#include <vector>
#include <cstring>
#include <iostream>
int main(int argc,char** argv)try{
    using namespace OASIS;
    if(argc!=2)return 1;
    std::ifstream f(argv[1],std::ios::binary);
    while(f.peek()!=EOF){
        uint32_t p[4];f.read(reinterpret_cast<char*>(p),sizeof(p));
        if(!f||p[0]>65535||p[1]>65535||!p[2]||!p[3]||p[2]>WorldBlock||p[3]>WorldBlock)return 2;
        const size_t n=p[2]*p[3];
        std::vector<uint8_t> bytes(p[0]+p[1]+3*n);
        f.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
        if(!f)return 3;
        WorldPixels result;
        DecodeWorldGPU(bytes.data(),p[0],p[1],p[2],p[3],result);
        auto source=bytes.data()+p[0]+p[1];
        if(std::memcmp(source,result.height,2*n)||std::memcmp(source+2*n,result.cover,n))return 4;
    }
    return f.eof()?0:5;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 6;}
