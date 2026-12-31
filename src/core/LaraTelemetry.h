#pragma once
#include "HairScene.h"
#include "LaraPassTrace.h"
#include <chrono>
#include <cstring>
#include <deque>
#include <iomanip>
#include <ostream>

namespace OASIS::Hair02 {
// Keep only the previous XYZ and per-frame summaries after GPU retirement.
// Particle.old is the final world-space skin position after ApplyLoads.
// For guide nodes and cloth particles it is the first float3 instead.
struct LaraTelemetry {
    struct XYZ {float x,y,z;};
    static constexpr size_t stride=48,skinOffset=32;
    static_assert(sizeof(XYZ)==12);
    enum RegionId { Torso,Legs,Face,Roots,Lengths,Tips,Top,Bottom,RegionCount };
    // Keep only the circumferential material gradients of actual elastic
    // tapes. Ids are in capture order, independent of draw and GPU tile order.
    struct Gauge {unsigned a,b,c;float u,v;};
    using Bands=std::array<std::vector<Gauge>,2>;
    static Bands bands(const Outfit& outfit){
        Bands result;
        for(unsigned part=0;part<2;part++){
            unsigned base=part?outfit.split:0;
            unsigned end=outfit.batches[outfit.batches[2*part+1]];
            for(unsigned j=outfit.batches[outfit.batches[2*part]];j<end;j++){
                auto& row=outfit.rows[j];
                if(row.id[3]&0x80000000u)
                    result[part].push_back({base+row.id[0],base+row.id[1],base+row.id[2],row.u[1],row.u[2]});
            }
        }
        return result;
    }
    struct SupportSample {
        float low{},high{},below{};
        unsigned loaded{},sliding{};
        double normalN{},tapePercent{};
        bool tape=false;
    };
    struct RegionSample {
        unsigned count{},moving{},peakId{};
        double sum2{};
        float peak2{};
        float residual2{};
        unsigned residualId{};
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
        unsigned skin{},hair{},cloth{},split{},nodes=Scalp::pointsPerGuide;
        double surfaceMs{},clothMs{},balanceMs{},hairMs{},finishMs{},drawMs{},copyMs{};
        unsigned hairCloth{},clothHand{},pairs{},repaired{};
        bool timed=false,dressing=false,hairReset=false;
        std::array<float,4> pad{},floor{};
        SupportSample support[2]{};
        RegionSample groups[RegionCount]{};
        YTrace::PassTrace trace;
        size_t xyzBytes()const{return stride*(skin+hair+cloth);}
        size_t bytes()const{return xyzBytes()+trace.guideSize+trace.summarySize();}
    };
    std::deque<Frame> frames;
    std::vector<XYZ> previous;

    void collect(Frame& frame,const std::array<unsigned,3>& sizes,const void* mapped,const Bands* gauges=nullptr){
        auto start=std::chrono::steady_clock::now();
        auto* p=static_cast<const unsigned char*>(mapped);
        const Frame* last=frames.empty()?nullptr:&frames.back();
        previous.resize(frame.skin+frame.hair+frame.cloth);
        const float dt=float(frame.stepMs*.001);
        const double invStep2=dt>0?1./(double(dt)*dt):0.;
        size_t index=0;
        auto add=[&](RegionId group,unsigned id,size_t offset,bool compare){
            XYZ point;
            const auto* record=p+index*stride;
            std::memcpy(&point,record+offset,sizeof(point));
            auto& g=frame.groups[group];
            if(compare&&dt>0&&group>=Lengths){
                // Offset 16 is physical velocity for cloth and free guide
                // nodes. Root velocity stores the comb direction instead.
                XYZ v;
                std::memcpy(&v,record+16,sizeof(v));
                float x=point.x-previous[index].x-dt*v.x;
                float y=point.y-previous[index].y-dt*v.y;
                float z=point.z-previous[index].z-dt*v.z;
                float r=x*x+y*y+z*z;
                if(r>g.residual2){g.residual2=r;g.residualId=id;}
            }
            if(group>=Top){
                auto& s=frame.support[group-Top];
                if(!g.count)s.low=s.high=point.y;
                s.low=std::min(s.low,point.y);s.high=std::max(s.high,point.y);
                if(std::abs(point.x-frame.pad[0])<=frame.pad[2]&&std::abs(point.z-frame.pad[1])<=frame.pad[3])
                    s.below=std::max(s.below,frame.floor[0]-point.y);
                else if(std::abs(point.x)<=frame.floor[2]&&std::abs(point.z)<=frame.floor[3])
                    s.below=std::max(s.below,frame.floor[1]-point.y);
                float load;
                std::memcpy(&load,record+44,sizeof(load));
                s.loaded+=load!=0;s.sliding+=load<0;
                s.normalN+=std::abs(load)*invStep2;
            }
            g.add(id,point,previous[index],compare);
            index++;
        };
        for(unsigned part=0;part<3;part++)
            for(unsigned i=0;i<sizes[part];i++)
                add(RegionId(part),i,skinOffset,last&&(part!=Legs||last->pose==frame.pose));
        unsigned nodes=frame.nodes;
        for(unsigned i=0;i<frame.hair;i++){
            unsigned j=i%nodes;
            add(j==0?Roots:j==nodes-1?Tips:Lengths,i,0,last&&!frame.hairReset&&last->style==frame.style&&last->nodes==nodes);
        }
        const size_t first=index;
        for(unsigned i=0;i<frame.cloth;i++)
            add(i<frame.split?Top:Bottom,i,0,last&&!frame.dressing&&last->look==frame.look);
        if(gauges)for(unsigned part=0;part<2;part++){
            const auto& band=(*gauges)[part];
            if(band.empty())continue;
            double extension=0;
            for(auto& r:band){
                XYZ a=previous[first+r.a],b=previous[first+r.b],c=previous[first+r.c];
                float x=r.u*(b.x-a.x)+r.v*(c.x-a.x);
                float y=r.u*(b.y-a.y)+r.v*(c.y-a.y);
                float z=r.u*(b.z-a.z)+r.v*(c.z-a.z);
                extension+=std::max(0.f,std::sqrt(x*x+y*y+z*z)-1.f);
            }
            frame.support[part].tape=true;
            frame.support[part].tapePercent=100.*extension/band.size();
        }
        frame.trace.collect(p+frame.xyzBytes(),frame.steps!=0,frame.dressing);
        frame.readMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        frames.push_back(std::move(frame));
    }
    void writePassSummary(std::ostream& out)const{
        using namespace YTrace;
        struct Gain {
            double sum{},positive{},peak{};
            uint64_t image{};
            size_t increases{},carried{};
            void add(double delta,uint64_t id,bool retained){
                sum+=delta;
                if(delta<=0)return;
                positive+=delta;++increases;
                if(retained)++carried;
                if(delta>peak){peak=delta;image=id;}
            }
        };
        out<<"Synthese par tenue hors pause et enfilage. hausses = dE > 0, dont_pas_en_hausse = dE_pas egalement positif. "
           <<"Une hausse provisoire peut etre annulee. Le pic indique l'image a relire.\n"
           <<std::scientific<<std::setprecision(8);
        for(unsigned look=1;look<=std::size(looks);look++)for(unsigned part=0;part<2;part++){
            std::array<Gain,stageCount> gains{};
            Gain total;
            double work=0;
            size_t steps=0;
            for(const auto& f:frames)if(f.look==look&&f.steps&&!f.dressing){
                auto& t=f.trace;
                auto& first=t.pieces[initial][part];auto& last=t.pieces[acceptedStep][part];
                double delta=last.total()-first.total();
                ++steps;total.add(delta,f.id,false);work+=last.work();
                double prev=first.total();
                for(unsigned s=1;s<stageCount;s++)if(PassTrace::active(s,true,false,t.seams)){
                    double value=t.pieces[s][part].total();
                    gains[s].add(value-prev,f.id,delta>0);
                    prev=value;
                }
            }
            if(!steps)continue;
            out<<"synthese="<<looks[look-1].id<<'/'<<(part?"bas":"haut")<<" pas="<<steps
               <<" pas_en_hausse="<<total.increases<<" dE_net="<<total.sum<<" W_appuis="<<work
               <<" reste="<<total.sum-work<<'\n';
            for(unsigned s=1;s<stageCount;s++){
                auto& a=gains[s];
                if(a.increases)out<<"passe="<<stages[s]<<" hausses="<<a.increases<<" dont_pas_en_hausse="<<a.carried
                                  <<" somme_dE="<<a.sum<<" somme_positive="<<a.positive<<" pic="<<a.peak<<" image="<<a.image<<'\n';
            }
        }
        out<<std::fixed<<std::setprecision(6);
    }
    void write(std::ostream& out)const{
        static constexpr const char* names[]={"torse","jambes","visage","racines","longueurs","pointes","haut","bas"};
        out<<"OASIS Lara17 | "<<frames.size()<<" images | XYZ monde en metres | temps en ms\n"
           <<"intervalle = ecart des predictions XR. casque_Hz = cadence de session. pas_ms = duree envoyee a la physique GPU.\n"
           <<"GPU = surface + tissu + cheveux (contacts, resolution, projection) + finition + dessin cheveux.\n"
           <<"equilibre_ms inclus dans tissu. simulation_ms = duree cumulee des pas depuis le premier echantillon.\n"
           <<"Impulsions de contact par image. peau = sommets en charge, glisse = parmi eux, normale_N = somme des forces normales estimees.\n"
           <<"ruban_pct = extension positive moyenne du ruban elastique. y_min/y_max en m, sous_sol_mm = profondeur maximale des centres.\n"
           <<"ecart_mm = maximum de |deplacement - vitesse finale x pas|, mesure distincte de la vitesse et des penetrations.\n"
           <<"Hors reste du jeu. copie_GPU et lecture_CPU = couts de capture separes.\n"
           <<"Par groupe : point fixe suivi (premier indice), mouvement de tous les points depuis l'image precedente, "
             "puis point au plus grand deplacement. mobiles = XYZ changes, sans seuil.\n"
           <<"Indices locaux au bloc de peau, globaux dans la tenue ou dans les guides (guide * "
           <<"nodes + noeud). NA = pas de comparaison ou mesure indisponible.\n"
           <<std::fixed<<std::setprecision(6);
        YTrace::PassTrace::legend(out,Scalp::pointsPerGuide);
        if(frames.empty())return;
        writePassSummary(out);
        auto xyz=[&](XYZ v){out<<v.x<<','<<v.y<<','<<v.z;};
        double previousTime=frames.front().time;
        double simulationMs=0;
        for(const auto& f:frames){
            if(&f!=&frames.front())simulationMs+=f.stepMs;
            out<<"\nimage="<<f.id<<" t="<<(f.time-frames.front().time)*1000
               <<" intervalle="<<(f.time-previousTime)*1000<<" focus="<<f.focused
               <<" tenue="<<(f.look?looks[f.look-1].id:"aucune")<<" pose="<<f.pose
               <<" nodes="<<f.nodes<<" longueur="<<f.style<<" vent="<<(f.weather&1)<<" pluie="<<(f.weather>>1)
               <<" sous_pas="<<f.steps<<" casque_Hz="<<f.headsetHz<<" pas_ms="<<f.stepMs
               <<" simulation_ms="<<simulationMs<<" enfilage="<<f.dressing<<" reset_cheveux="<<f.hairReset
               <<" lecture_CPU="<<f.readMs;
            previousTime=f.time;
            if(f.timed)out<<" GPU="<<f.surfaceMs+f.clothMs+f.hairMs+f.finishMs+f.drawMs
                   <<" surface="<<f.surfaceMs<<" tissu="<<f.clothMs<<" cheveux="<<f.hairMs
                   <<" finition="<<f.finishMs<<" dessin="<<f.drawMs<<" copie_GPU="<<f.copyMs
                   <<" equilibre_ms="<<f.balanceMs<<" cheveux_tissu="<<f.hairCloth<<" main_tissu="<<f.clothHand
                   <<" plis="<<f.pairs<<" projections_peau_cheveux="<<f.repaired;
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
                if(i>=Lengths&&g.compared&&f.stepMs>0){
                    out<<" ecart_mm="<<1000.*std::sqrt(g.residual2);
                    if(g.residual2>0)out<<" id_ecart="<<g.residualId;
                }
                if(i>=Top){
                    auto& s=f.support[i-Top];
                    out<<" y_min="<<s.low<<" y_max="<<s.high<<" sous_sol_mm="<<1000.*s.below
                       <<" peau="<<s.loaded<<" glisse="<<s.sliding<<" normale_N="<<s.normalN;
                    if(s.tape)out<<" ruban_pct="<<s.tapePercent;
                }
                out<<'\n';
            }
            f.trace.write(out,f.hair,f.hairReset,f.stepMs*.001,f.dressing);
        }
    }
};
}
