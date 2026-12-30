// Replay the actual Lara17 skin and cut without a renderer.
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#include "../../src/app/Cotton.h"
#include "../../src/app/LaraWalk.h"
#include <chrono>
#include <fstream>
#include <cstdio>
#include <stdexcept>
#include <string>


using namespace OASIS::Social::Review;
using namespace Cotton;
static void check(bool ok){if(!ok)throw std::runtime_error("invalid Cotton replay");}
static void read(std::istream& s,void* dst,size_t bytes){check(bool(s.read((char*)dst,bytes)));}
static uint32_t word(std::istream& s){uint32_t x;read(s,&x,4);return x;}
static void load(Outfit& outfit,const std::string& dir){
    std::ifstream r(dir+"/Lara17.rig",std::ios::binary);
    check(word(r)==0x41373152);
    for(auto& pose:anchors)for(auto& a:pose){
        float xyz[3];read(r,xyz,12);a=metric*Vec(xyz[0],xyz[1],xyz[2]);
    }
    Walk::beginSkin();
    unsigned legacy=0;
    for(auto ext:{".bin",".face"}){
        std::ifstream f(dir+"/Lara17"+ext,std::ios::binary);
        auto tag=word(f);check(tag==0x4137314c||tag==0x41373146);
        for(;;){
            int g=f.get();check(g>=0);
            if(g>=254)break;
            unsigned rgb=word(f)&0xffffffu,n=word(f),ni=word(f);
            check(g<=9&&word(r)==n);
            int group=g%4;unsigned samples[]={1,9,21,1};
            bool body=g<2&&rgb==0x5679b8;
            if(g==4||g==5)legacy+=n;
            if(!body&&g<8){
                f.ignore(ni*2+9*n*samples[group]);r.ignore(8*n);continue;
            }
            Mesh& mesh=body?static_cast<Mesh&>(outfit.skin[group]):static_cast<Mesh&>(outfit.pieces[group]);
            std::vector<Index> idx(ni);read(f,idx.data(),ni*2);mesh.indices(idx);
            std::vector<uint8_t> bones(n*8);read(r,bones.data(),bones.size());
            for(unsigned pose=0;pose<samples[group];pose++){
                auto& points=mesh.samples.emplace_back(n);
                for(unsigned i=0;i<n;i++){
                    auto& p=points[i];
                    int16_t xyz[3];int8_t norm[3];read(f,xyz,6);read(f,norm,3);
                    p.p=metric*Vec(xyz[0],xyz[1],xyz[2])/16000;
                    p.n=Vec(norm[0],norm[1],norm[2])/127;
                    auto w=&bones[i*8];float sum=w[4]+w[5]+w[6]+w[7],thigh=0;
                    for(int k=0;k<4;k++){
                        p.joint[k]=w[k];p.weight[k]=w[k+4]/sum;
                        if(w[k]==4)thigh=p.weight[k];
                    }
                    if(!pose&&body&&w[4]>=std::max({w[5],w[6],w[7]}))Walk::sampleSkin(p.p,w[0],thigh);
                }
            }
        }
    }
    check(legacy==6431&&word(r)==0x41373143);
    for(int g=0;g<2;g++){
        outfit.skin[g].prepare();
        std::vector<Index> band(word(r));read(r,band.data(),band.size()*2);
        outfit.pieces[g].prepare(band,metric*(g?.0018f:.0016f));
    }
    check(r.peek()==EOF);outfit.bind();
}
int main(int argc,char** argv){
    Outfit outfit;load(outfit,argc>1?argv[1]:"art/social");
    const float dt=1.f/72;
    Field firstRest;
    for(auto mode:{Method::XPBD,Method::Implicit}){
        Tr d[channels];for(auto& t:d)t.setIdentity();
        Walk walk;
        int frames=argc>2?std::stoi(argv[2]):360;
        double ms=0;Field initial;
        for(int frame=0;frame<frames;frame++){
            XINPUT_GAMEPAD pad{};
            if(frame>=36&&frame<108)pad.sThumbLY=32767;
            if(frame==108)walk.requestJump();
            if(frame>=36)walk.animate(pad,dt,d);
            for(int k=0;k<4;k++){
                int child=k<2?8+6*k:5+6*(k-2);
                float bend=d[child].getRotation().angleShortestPath(d[parent[child]].getRotation());
                d[34+k]=d[child]*at({0,0,(k<2?.002f:-.0025f)*std::min(1.f,bend)});
            }
            d[23]=at({0,walk.jump.chest.offset,0})*d[1];
            auto start=std::chrono::steady_clock::now();
            outfit.advance(mode,0,base(0),d,dt);
            ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            float peak=0,speed=0;double mean=0;size_t count=0;
            for(auto& p:outfit.pieces)for(size_t i=0;i<p.x.size();i++){
                float dist=(p.x[i]-p.target[i]).length();
                check(std::isfinite(dist)&&std::isfinite(p.velocity[i].length2()));
                peak=std::max(peak,dist);speed=std::max(speed,p.velocity[i].length());mean+=dist;count++;
            }
            const auto& upper=outfit.pieces[0];
            if(!frame)initial=upper.x;
            if(frame==35){
                auto changed=[&](const Field& reference){
                    for(size_t i=0;i<reference.size();i++)
                        if(upper.inv[i]&&(upper.x[i]-reference[i]).length()>quantum)return true;
                    return false;
                };
                check(changed(initial));
                if(mode==Method::XPBD)firstRest=upper.x;
                else check(changed(firstRest));
            }
            if(frame%18==0||frame==frames-1)
                std::printf("method %u frame %d delta mm mean %.2f max %.2f peak speed %.3f m/s cpu %.3f ms\n",
                    unsigned(mode),frame,1000*mean/count,1000*peak,speed,ms/(frame+1));
        }
        for(unsigned pose=0;pose<std::size(anchors);pose++){
            for(auto& t:d)t.setIdentity();
            outfit.advance(mode,pose,base(pose),d,dt);
            const auto paused=outfit.pieces[1].x;
            outfit.advance(mode,pose,base(pose),d,0);
            check(paused==outfit.pieces[1].x);
        }
        outfit.advance(Method::Legacy,0,base(0),d,dt);
        check(outfit.last==Method::Legacy);
    }
}
