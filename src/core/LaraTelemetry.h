#pragma once
#include "HairScene.h"
#include <chrono>
#include <cstring>
#include <deque>
#include <iomanip>
#include <ostream>

namespace OASIS::Hair02 {
// One recording owns only the previous XYZ array and a compact history.
// Particle.old is the final world-space skin position after ApplyLoads.
// For guide nodes and cloth particles it is the first float3 instead.
struct LaraTelemetry {
    struct XYZ {float x,y,z;};
    static constexpr size_t stride=48,skinOffset=32;
    static_assert(sizeof(XYZ)==12);
    enum RegionId { Torso,Legs,Face,Roots,Lengths,Tips,Top,Bottom,RegionCount };
    struct RegionSample {
        unsigned count{},moving{},peakId{};
        double sum2{};
        float peak2{};
        XYZ first{},peak{},before{};
        bool compared=false;
        void add(unsigned id,XYZ p,XYZ& prev,bool compare){
            if(!count++){
                first=peak=p;peakId=id;
                before=compare?prev:p;
                compared=compare;
            }
            if(compare){
                float x=p.x-prev.x,y=p.y-prev.y,z=p.z-prev.z;
                float d2=x*x+y*y+z*z;
                sum2+=d2;
                moving+=d2>0;
                if(d2>peak2){peak2=d2;peakId=id;peak=p;before=prev;}
            }
            prev=p;
        }
    };
    struct Frame {
        uint64_t id{};
        double time{},readMs{},stepMs{};
        float headsetHz{};
        XYZ head{},hands[2]{},origin{};
        bool tracked[2]{},focused{};
        unsigned look{},pose{},style{},weather{},steps{};
        unsigned skin{},hair{},cloth{},split{};
        double surfaceMs{},clothMs{},hairMs{},finishMs{},drawMs{},copyMs{};
        bool timed=false;
        RegionSample groups[RegionCount]{};
        size_t bytes()const{return stride*(skin+hair+cloth);}
    };
    std::deque<Frame> frames;
    std::vector<XYZ> previous;

    void collect(Frame& frame,const std::array<unsigned,3>& sizes,const void* mapped){
        auto start=std::chrono::steady_clock::now();
        auto* p=static_cast<const unsigned char*>(mapped);
        const Frame* last=frames.empty()?nullptr:&frames.back();
        previous.resize(frame.skin+frame.hair+frame.cloth);
        size_t index=0;
        auto add=[&](RegionId group,unsigned id,size_t offset,bool compare){
            XYZ point;
            std::memcpy(&point,p+index*stride+offset,sizeof(point));
            frame.groups[group].add(id,point,previous[index],compare);
            index++;
        };
        for(unsigned part=0;part<3;part++)
            for(unsigned i=0;i<sizes[part];i++)
                add(RegionId(part),i,skinOffset,last&&(part!=Legs||last->pose==frame.pose));
        constexpr unsigned nodes=Scalp::pointsPerGuide;
        for(unsigned i=0;i<frame.hair;i++){
            unsigned j=i%nodes;
            add(j==0?Roots:j==nodes-1?Tips:Lengths,i,0,last&&last->style==frame.style);
        }
        for(unsigned i=0;i<frame.cloth;i++)
            add(i<frame.split?Top:Bottom,i,0,last&&last->look==frame.look);
        frame.readMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        frames.push_back(frame);
    }
    void write(std::ostream& out)const{
        static constexpr const char* names[]={"torse","jambes","visage","racines","longueurs","pointes","haut","bas"};
        out<<"OASIS Lara17 | "<<frames.size()<<" images | XYZ monde en metres | temps en ms\n"
           <<"intervalle = ecart des predictions XR. casque_Hz = cadence de session. pas_ms = duree envoyee a la physique GPU.\n"
           <<"GPU = surface + tissu + cheveux (contacts, resolution, projection) + finition + dessin cheveux.\n"
           <<"Hors reste du jeu. copie_GPU et lecture_CPU = couts de capture separes.\n"
           <<"Par groupe : point fixe suivi (premier indice), mouvement de tous les points depuis l'image precedente, "
             "puis point au plus grand deplacement. mobiles = XYZ changes, sans seuil.\n"
           <<"Indices locaux au bloc de peau, globaux dans la tenue ou dans les guides (guide * "
           <<Scalp::pointsPerGuide<<" + noeud). NA = pas de comparaison ou mesure indisponible.\n"
           <<std::fixed<<std::setprecision(6);
        if(frames.empty())return;
        auto xyz=[&](XYZ v){out<<v.x<<','<<v.y<<','<<v.z;};
        double previousTime=frames.front().time;
        for(const auto& f:frames){
            out<<"\nimage="<<f.id<<" t="<<(f.time-frames.front().time)*1000
               <<" intervalle="<<(f.time-previousTime)*1000<<" focus="<<f.focused
               <<" tenue="<<(f.look?looks[f.look-1].id:"aucune")<<" pose="<<f.pose
               <<" longueur="<<f.style<<" vent="<<(f.weather&1)<<" pluie="<<(f.weather>>1)
               <<" sous_pas="<<f.steps<<" casque_Hz="<<f.headsetHz<<" pas_ms="<<f.stepMs<<" lecture_CPU="<<f.readMs;
            previousTime=f.time;
            if(f.timed)out<<" GPU="<<f.surfaceMs+f.clothMs+f.hairMs+f.finishMs+f.drawMs
                   <<" surface="<<f.surfaceMs<<" tissu="<<f.clothMs<<" cheveux="<<f.hairMs
                   <<" finition="<<f.finishMs<<" dessin="<<f.drawMs<<" copie_GPU="<<f.copyMs;
            else out<<" GPU=NA";
            out<<"\ncasque=";xyz(f.head);
            for(unsigned i=0;i<2;i++){
                out<<(i?" droite=":" gauche=");
                if(f.tracked[i])xyz(f.hands[i]);else out<<"NA";
            }
            out<<" lara=";xyz(f.origin);out<<'\n';
            for(unsigned i=0;i<RegionCount;i++){
                auto& g=f.groups[i];if(!g.count)continue;
                out<<names[i]<<" xyz=";xyz(g.first);
                out<<" n="<<g.count;
                if(g.compared){
                    out<<" mobiles="<<g.moving<<" rms_mm="<<1000*std::sqrt(g.sum2/g.count)
                       <<" max_mm="<<1000*std::sqrt(g.peak2)<<" id="<<g.peakId<<" avant=";
                    xyz(g.before);out<<" apres=";xyz(g.peak);
                }else out<<" mouvement=NA";
                out<<'\n';
            }
        }
    }
};
}
