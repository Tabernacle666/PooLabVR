#include "../../src/core/HairClips.h"
#include "hair_coverage.h"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <cstring>
#include <numbers>
#include <limits>
#include "bake_guides.h"
using namespace OASIS::Hair02;
int main(int argc,char** argv){
    std::string dir=argc>1?argv[1]:"art/social";
    Scalp hair;
    constexpr float metric=1.6002f/(1.806f-.0159375f);
    std::vector<V> skin;
    std::ifstream rig(dir+"/Lara17.rig",std::ios::binary);
    rig.exceptions(std::ios::failbit|std::ios::badbit);
    rig.ignore(sizeof(uint32_t)+9*21*3*sizeof(float)); // magic and joint anchors
    unsigned eyes=0;
    for(const auto* ext:{".bin",".face"}){
        std::ifstream f(dir+"/Lara17"+ext,std::ios::binary);
        f.exceptions(std::ios::failbit|std::ios::badbit);
        auto word=[&](){uint32_t i;f.read(reinterpret_cast<char*>(&i),4);return i;};
        auto magic=word();
        if(magic!=0x4137314cu&&magic!=0x41373146u)return 1;
        for(;;){
            auto group=f.get();if(group>=254)break;
            auto rgb=word()&0xffffffu,v=word(),n=word();
            std::vector<uint16_t> indices(n);
            f.read(reinterpret_cast<char*>(indices.data()),n*2);
            std::vector<V> points;
            for(unsigned k=0;k<v;k++){
                int16_t a[3];f.read(reinterpret_cast<char*>(a),6);f.ignore(3);
                points.push_back({a[0]*metric/16000.f,a[1]*metric/16000.f,a[2]*metric/16000.f});
            }
            if(group==0&&rgb==0x111930u&&v==28226)hair.crown(points);
            if(group==0&&rgb==0x111930u&&v==54388){
                hair.tip=std::min_element(points.begin(),points.end(),[](V a,V b){return a.y<b.y;})->y;
            }
            if(group==0&&rgb==0x5679b8u){skin=points;hair.measure(skin,indices,0);}
            uint32_t count=0;
            rig.read(reinterpret_cast<char*>(&count),4);
            if(count!=v)return 7;
            bool eye=group==0&&rgb==0xd0dae0u;
            if(eye)eyes++;
            std::vector<unsigned char> primary;
            for(auto p:points){
                unsigned char channels[8];
                rig.read(reinterpret_cast<char*>(channels),8);
                primary.push_back(channels[0]);
                if(eye||((group==0||group==2)&&rgb==0x5679b8u&&channels[0]==3))
                    (eye?hair.eyePoints:hair.headPoints).push_back(p);
            }
            if((group==0||group==2)&&rgb==0x5679b8u)
                hair.addHeadPatch(points,indices,[&](unsigned i){return primary[i];});
            int poses[]={1,9,21,1};f.ignore((poses[group&3]-1)*v*9);
        }
    }
    if(eyes!=2)return 8;
    hair.splitHead();
    if(argc>2&&std::string(argv[2])=="--bake-guides"){
        std::vector<Root> seeds;
        hair.buildHead();
        hair.populate(skin,0,dir+"/Lara17.roots",&seeds);
        bakeGuides(hair,skin,seeds,dir+"/Lara17.bin");
        return 0;
    }
    auto cloud=hair.headPoints;
    hair.buildHead();
    if(hair.headMap.size()!=1+6*Scalp::headGrid*Scalp::headGrid)return 9;
    // Any bilinear lookup is a nonnegative combination of these planes.
    // Check all source points, including both eyeballs, against each one.
    double outside=0;
    for(size_t i=1;i<hair.headMap.size();i++){
        auto q=hair.headMap[i];
        if(!(q[3]>0))return 10;
        V n=hair.headX*q[0]+hair.headY*q[1]+hair.headZ*q[2];
        for(auto point:cloud){
            V d=point-hair.headCenter;
            outside=std::max(outside,d.x*n.x+d.y*n.y+d.z*n.z-q[3]);
        }
    }
    std::cout<<cloud.size()<<" head samples, "<<hair.headMap.size()-1<<" planes, max outside "<<outside<<" m\n";
    if(outside>std::numeric_limits<float>::epsilon()*hair.headMap[0][1])return 11;
    hair.populate(skin,0,dir+"/Lara17.roots");
    if(argc>2&&std::string(argv[2])=="--coverage"){
        measureCoverage(hair,skin,Scalp::gauges[Scalp::normalGauge]*1e-6/2);
        return 0;
    }
    if(argc>2&&std::string(argv[2])=="--clips"){
        HairClips clips;clips.build(hair);
        for(unsigned i=HairStyle::Classic;i<HairStyle::FitCount;i++){
            const auto& range=clips.ranges[i];
            std::cout<<HairStyle::choices[i].label<<" held "<<range.held<<" of "<<hair.guides.size()
                     <<" max fitted edge error mm "<<range.worst*1000<<"\n";
            if(!range.held||!range.count)return 12;
        }
        return 0;
    }
    std::cout<<std::fixed<<std::setprecision(6);
    double area=0;
    for(unsigned z=0;z<4;z++){
        area+=hair.area[z];
        std::cout<<z<<" "<<hair.area[z]<<" cm2";
        for(int k=0;k<3;k++)std::cout<<" "<<hair.counts[k][z];
        std::cout<<"\n";
    }
    double low=1,high=0;
    if(argc>2){
        std::ofstream csv(argv[2]);
        csv.exceptions(std::ios::badbit|std::ios::failbit);
        csv<<"group,level,guide,x,y,z,diameter_m,length_m,a,b,c,u,w\n"<<std::setprecision(10);
        unsigned level=0,id=0;
        for(auto* set:{&hair.guides,&hair.roots})for(auto& r:*set){
            V a=skin.at(r.v[0]),b=skin.at(r.v[1]),c=skin.at(r.v[2]);
            V q=a+(b-a)*r.u+(c-a)*r.w;
            bool guide=set==&hair.guides;
            if(!guide&&id++==hair.rootStart(level+1))++level;
            csv<<(guide?"guide":"root")<<','<<(guide?0:level+1)<<','<<r.guide
               <<','<<q.x<<','<<q.y<<','<<q.z<<','<<r.diameter<<','<<r.drop<<','<<r.v[0]<<','<<r.v[1]<<','<<r.v[2]<<','<<r.u<<','<<r.w<<'\n';
        }
    }
    for(auto& r:hair.roots){
        if(r.u<0||r.w<0||r.u+r.w>1||r.drop<=0||r.guide>=hair.guides.size())return 2;
        low=std::min(low,double(r.drop));high=std::max(high,double(r.drop));
    }
    // Mirror HairVS. The largest deviation over ALL uniform projected widths
    // occurs immediately before or after a rank in the sorted list.
    constexpr auto golden=uint32_t((std::numbers::phi-1.)*4294967296.);
    static_assert(golden==0x9e3779b9u);
    if(hair.roots.size()!=Scalp::rootStart(Scalp::levels))return 3;
    for(unsigned k=0;k<Scalp::levels;k++){
        std::vector<float> ranks;
        for(uint32_t i=0;i<hair.drawCount(k);++i)
            ranks.push_back((float((i*golden)>>8)+.5f)/16777216.f);
        std::sort(ranks.begin(),ranks.end());
        double error=0;
        for(size_t i=0;i<ranks.size();++i){
            const double ideal=double(ranks[i])*ranks.size();
            error=std::max({error,ideal-i,i+1-ideal});
        }
        std::cout<<"worst coverage deviation "<<100*error/ranks.size()<<" percentage points\n";
        std::cout<<area<<" cm2 "<<hair.drawCount(k)<<" hairs "<<hair.drawCount(k)/area<<" per cm2\n";
    }
    std::cout<<"disconnected vertices "<<hair.discarded<<"\n";
    unsigned physical[3]{};
    for(auto& mass:hair.massCounts)
        for(unsigned k=0;k<3;k++)physical[k]+=mass[k];
    if(physical[0]!=66598||physical[1]!=73384||physical[2]!=80170||hair.guides.size()!=878||
       Scalp::pointsPerGuide!=38||hair.guides.size()!=hair.reach.size()||hair.discarded!=17)return 5;
    for(size_t i=0;i<hair.guides.size();i++)
        if(hair.reach[i]>.5f*hair.guides[i].drop/(Scalp::pointsPerGuide-1))return 6;
    std::cout<<hair.guides.size()<<" guides, "<<hair.roots.size()<<" slots, "<<low<<" to "<<high<<" m\n";
}
