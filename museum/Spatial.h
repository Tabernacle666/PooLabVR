#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <vector>
#include <cstdint>
#include <cstring>

namespace OASIS::Maree {
// Approximate interaural delay, head shadow and rear attenuation at 48 kHz.
// Source direction is relative to the tracked head, not the camera rig.
struct Ears {
    float history[64]{},low[2]{},pan{},back{};
    unsigned pos{};
    void mix(float signal,float azimuth,float rear,float& left,float& right){
        pan+=.006f*(azimuth-pan);
        back+=.006f*(rear-back);
        history[pos++ & 63]=signal;
        for(int k=0;k<2;k++){
            float away=std::max(0.f,k?-pan:pan);
            float delay=30.f*away;
            int offset=int(delay);
            float a=history[(pos-1-offset)&63], b=history[(pos-2-offset)&63];
            float input=a+(b-a)*(delay-offset);
            float cut=.87f-.62f*away-.19f*back;
            low[k]+=cut*(input-low[k]);
            (k?right:left)+=low[k]*(1-.54f*away)*(1-.26f*back);
        }
    }
};

struct Guide {
    std::array<std::vector<float>,31> clips;
    double pos{};
    int clip=-1;
    bool load(const unsigned char* src,size_t bytes){
        // IMA ADPCM, mono 22050 Hz, four-byte little-endian length per clip.
        static constexpr int steps[]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,
            55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,
            494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,
            2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,
            12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
        static constexpr int move[]={-1,-1,-1,-1,2,4,6,8};
        if(!src) return false;
        for(auto& out:clips){
            if(bytes<4) return false;
            uint32_t n;std::memcpy(&n,src,4);src+=4;bytes-=4;
            if(n>bytes || n>140000) return false;
            out.resize(2*n+1);
            int s=0,ix=0;
            for(unsigned i=0;i<2*n;++i){
                int code=(src[i/2]>>(i%2?0:4))&15,step=steps[ix];
                int inc=(step>>3)+((code&4)?step:0)+((code&2)?step>>1:0)+((code&1)?step>>2:0);
                s=std::clamp(s+((code&8)?-inc:inc),-32768,32767);
                ix=std::clamp(ix+move[code&7],0,88);
                out[i]=s/32768.f;
            }
            src+=n;bytes-=n;
        }
        return bytes==0;
    }
    float next(){
        if(clip<0 || clip>=int(clips.size()))return 0;
        auto& data=clips[clip];
        size_t i=size_t(pos);
        if(i+1>=data.size())return 0;
        float t=float(pos-i);
        pos+=22050./48000.;
        return data[i]+t*(data[i+1]-data[i]);
    }
};
}
