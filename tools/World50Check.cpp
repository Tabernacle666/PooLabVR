#include "World50Gpu.h"
#include <fstream>
#include <vector>
#include <cstring>
#include <iostream>
// Exercise mixed literal/DEFLATE streams, block offsets, a partial bottom
// row and a one-column edge together before allowing the world download.
bool CheckBatch(){
    using namespace OASIS;
    constexpr unsigned w=WorldBlock+1,h=WorldBlock+WorldBlock/2,n=w*h;
    std::vector<uint8_t> raw(3*n),output(4*(2*65535+5));
    for(unsigned i=0;i<n;++i){
        int16_t z=int16_t((i%w)*(i%w)-int(i/w)*31);
        raw[i]=i%w<WorldBlock?uint8_t(i%12):uint8_t(8);
        std::memcpy(raw.data()+n+2*i,&z,2);
    }
    auto bytes=EncodeWorldGPU(raw.data(),raw.size(),false,w,h,output.data(),output.size());
    size_t pos=4*5;
    std::vector<WorldPixels> result(4);
    // Group equal widths to exercise restoration of a column ending in a
    // partial row. Destination order deliberately differs from file order.
    std::vector<WorldGpuBlock> blocks(4);
    for(unsigned j=0;j<4;++j){
        unsigned x=j%2*WorldBlock,y=j/2*WorldBlock;
        unsigned width=w-x<WorldBlock?w-x:WorldBlock,rows=h-y<WorldBlock?h-y:WorldBlock;
        uint16_t sizes[2];std::memcpy(sizes,output.data()+5*j,4);
        if(pos+sizes[0]+sizes[1]>bytes)return false;
        blocks[(j%2)*2+j/2]={output.data()+pos,sizes[0],sizes[1],output[5*j+4],width,rows,&result[j]};
        pos+=sizes[0]+sizes[1];
    }
    DecodeWorldBatchGPU(blocks.data(),blocks.size());
    for(unsigned j=0;j<4;++j){
        unsigned x=j%2*WorldBlock,y=j/2*WorldBlock;
        const auto& block=blocks[(j%2)*2+j/2];
        for(unsigned row=0;row<block.h;++row){
            size_t off=(y+row)*w+x;
            if(std::memcmp(result[j].height+row*block.w,raw.data()+n+off*2,block.w*2)||
               std::memcmp(result[j].cover+row*block.w,raw.data()+off,block.w))return false;
        }
    }
    return pos==bytes;
}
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
        std::vector<uint8_t> input(3*n),packed(2*65535+5);
        std::memcpy(input.data(),source+2*n,n);
        std::memcpy(input.data()+n,source,2*n);
        for(int mode=-2;mode<4;++mode){
            const bool migrate=mode==-2;
            std::vector<uint8_t> old(12+p[0]+p[1]);
            uint16_t lens[]={uint16_t(p[0]),uint16_t(p[1])};
            std::memcpy(old.data()+4,lens,4);
            std::memcpy(old.data()+12,bytes.data(),p[0]+p[1]);
            auto& src=migrate?old:input;
            size_t len=EncodeWorldGPU(src.data(),src.size(),migrate,p[2],p[3],packed.data(),packed.size(),mode);
            std::memcpy(lens,packed.data(),4);
            if(len!=size_t(5+lens[0]+lens[1])||(mode>=0&&(packed[4]&3)!=mode))return 7;
            DecodeWorldGPU(packed.data()+5,lens[0],lens[1],p[2],p[3],result,packed[4]);
            if(std::memcmp(source,result.height,2*n)||std::memcmp(source+2*n,result.cover,n))return 8;
        }
    }
    if(!CheckBatch())return 9;
    return f.eof()?0:5;
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 6;}
