#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace OASIS::Tour {
// Add a standard PNG tEXt chunk immediately before IEND in a private file.
// No pixel decoding or second compression. The original IDAT bytes stay intact.
inline bool TagPng(const std::filesystem::path& path,const std::string& notes){
    std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);
    constexpr std::array<unsigned char,12> end{0,0,0,0,'I','E','N','D',174,66,96,130};
    std::array<unsigned char,end.size()> tail{};
    file.seekg(-std::streamoff(end.size()),std::ios::end);
    if(!file.read(reinterpret_cast<char*>(tail.data()),tail.size())||tail!=end)return false;
    file.seekp(-std::streamoff(end.size()),std::ios::end);
    auto big=[&](uint32_t v){for(int shift=24;shift>=0;shift-=8)file.put(char((v>>shift)&255));};
    std::string chunk="tEXtOASIS";
    chunk.push_back('\0');
    chunk+=notes;
    if(chunk.size()-4>INT32_MAX)return false;
    uint32_t crc=0xffffffffu;
    for(unsigned char byte:chunk){
        crc^=byte;
        for(int bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
    }
    big(uint32_t(chunk.size()-4));
    file.write(chunk.data(),chunk.size());
    big(~crc);
    file.write(reinterpret_cast<const char*>(end.data()),end.size());
    file.close();
    return bool(file);
}
}
