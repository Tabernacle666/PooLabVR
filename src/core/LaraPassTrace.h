#pragma once
#include "LaraTraceLayout.h"
#include <array>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <ostream>
#include <vector>

namespace OASIS::Hair02::YTrace {
inline constexpr const char* stages[]={
    "Dress","Textile.gravite","Textile.preprojection","Textile.tuiles","Textile.coutures","TextileContact","TextileLift",
    "HairFaces.tissu","TextileResolve.impulsion","HairFinish.impulsion","TextileBalance.entree",
    "TextileBalance.coutures","TextileBalance.tuiles","TextileEquilibrium.base",
    "TextileEquilibrium.correction","TextileCommit.candidat","TextileCommit.degagement",
    "TextileCommit.fils","TextileCommit.final"
};
static_assert(std::size(stages)==stageCount);
struct Piece {
    double kinetic{},potential{},membrane{},bend{},tape{},skin{},hand{};
    unsigned broken{};
    Totals motion{};
    double elastic()const{return membrane+bend+tape;}
    double total()const{return kinetic+potential+elastic();}
    double work()const{return skin+hand;}
    void add(const Totals& t,bool vertices){
        if(vertices)motion=t;
        kinetic+=t.energy.x;potential+=t.energy.y;membrane+=t.energy.z;bend+=t.energy.w;
        tape+=t.extra.x;skin+=t.extra.y;hand+=t.extra.z;broken+=unsigned(t.extra.w);
    }
};
struct PassTrace {
    struct Pass {const char* name;unsigned layer,part,guide=guideStart;};
    std::vector<Pass> passes;
    unsigned groups{};
    bool seams{},resize{},jump{};
    std::array<GuideSample,guideCount> guide{};
    std::vector<std::array<Piece,2>> pieces;
    static constexpr size_t guideSize=guideCount*guideBytes;
    size_t summarySize()const{return size_t(groups)*stageCount*totalBytes;}
    size_t scratchBytes(unsigned vertices,unsigned faces)const{
        return guideSize+size_t(vertices)*stageCount*sampleBytes+sizeof(uint)*faces+summarySize();
    }
    static bool active(uint stage,bool step,bool dressing,bool seams){
        if(!step)return stage==initial||(stage==liftStep&&dressing);
        if(stage==seamsStep||stage==reverseSeams)return seams;
        return stage!=foldImpulse||!dressing;
    }
    void collect(const unsigned char* data,bool step,bool dressing){
        std::memcpy(guide.data(),data,guideSize);
        if(!groups)return;
        pieces.resize(stageCount);
        for(unsigned s=0;s<stageCount;s++)if(active(s,step,dressing,seams)){
            for(unsigned k=0;k<groups;k++){
                Totals t;
                std::memcpy(&t,data+guideSize+(s*groups+k)*totalBytes,sizeof t);
                unsigned part=k<2?k:unsigned(t.ids.x);
                if(part<2)pieces[s][part].add(t,k<2);
            }
        }
    }
    static void legend(std::ostream& out,unsigned points){
        out<<"Y | noeud="<<trackedNode<<" guide="<<trackedNode/points<<" rang="<<trackedNode%points<<" (base 0). "
           <<"Ordre reel des dispatchs, [layer,pass] et @etat du noeud apres chaque passe. Meme @ = meme etat.\n"
           <<"p, dp en m. v en m/s. pred = position libre. v_pas = (p - depart physique)/pas, provisoire. "
           <<"v_brute = registre du solveur (porteur si projection tardive). plan = bits du plan, distincts de la charge.\n"
           <<"Modes dans l'ordre peau, gant, sol, tissu. 0 libre, 1 glisse, 2 adhere. lambda_Ns = impulsions normales. "
           <<"Les contacts intermediaires restent provisoires jusqu'a HairFinish.\n"
           <<"Tissu en J par piece. Ec = cinetique, Eg = gravite rapportee a Dress, Em = membrane, Ef = flexion, Er = ruban. "
           <<"Les contraintes rigides n'ont pas d'energie elastique finie. dE = difference depuis la ligne precedente.\n"
           <<"Les etats de travail ne sont pas des pas de temps. Gravite et entree de balance reconstruites. "
           <<"TextileEquilibrium = correction globale recuperee dans TextileCommit avant les appuis, vitesse d essai = trajet/pas.\n"
           <<"Impulsion = Ec si la quantite de mouvement en attente etait appliquee. HairFaces actualise les ruptures.\n"
           <<"W_peau, W_gant = impulsion de contact . vitesse de surface imposee, total au stade indique. "
           <<"Seule la derniere ligne engage ces travaux. Sol immobile. Le bilan n'isole pas la dissipation ni tous les echanges internes.\n"
           <<"corr_mm = maximum de la preprojection (Textile), cible de separation (impulsions), correction geometrique "
           <<"ou ecart deplacement-v*pas (final). Pics avec indice global. Appuis = adhere/glisse.\n"
           <<"Les chronos des passes incluent les sondes actives. copie_GPU comprend la reduction et le transfert final.\n";
    }
    void writeGuide(std::ostream& out,unsigned count,bool reset,double dt)const{
        bool available=trackedNode<count;
        unsigned at=reset?guideCount:guideStart;
        out<<"ordre_"<<trackedNode<<"=";
        for(auto& p:passes){
            if(p.guide!=guideStart)at=p.guide;
            out<<p.name;
            if(p.layer||p.part)out<<'['<<p.layer<<','<<p.part<<']';
            if(available&&at<guideCount)out<<'@'<<at;
            else out<<"@NA";
            out<<' ';
        }
        out<<"\n";
        if(!available){out<<"noeud="<<trackedNode<<" hors_plage\n";return;}
        auto xyz=[&](float3 v){out<<v.x<<','<<v.y<<','<<v.z;};
        auto diff=[](float3 a,float3 b){return float3{a.x-b.x,a.y-b.y,a.z-b.z};};
        float3 prev{};
        bool valid=false;
        auto row=[&](const char* name,unsigned stage){
            auto& h=guide[stage];
            bool pred=stage==guidePredict;
            bool solving=(stage==guideSolve||stage==guideProject)&&(dt>0||reset)&&!h.asleep;
            auto p=pred?h.prediction:h.p;
            out<<"noeud="<<trackedNode<<" @"<<stage<<" apres="<<name<<" p=";xyz(p);
            if(valid){out<<" dp=";xyz(diff(p,prev));}
            else out<<" dp=NA";
            if(stage>=guidePredict&&dt>0&&!reset&&!resize&&!guide[guideSolve].asleep){
                auto v=diff(p,guide[guideSolve].before);
                out<<" v_pas="<<v.x/dt<<','<<v.y/dt<<','<<v.z/dt;
            }
            out<<(solving||pred?" v_brute=":" v=");xyz(h.velocity);
            out<<" plan="<<h.plane<<" jeu="<<h.gap<<" sommeil="<<h.asleep<<" fibres="<<h.strands;
            if(solving||stage==guideFinish){
                out<<" modes=";
                for(unsigned j=0;j<4;j++)out<<((h.modes>>(2*j))&3u);
                if(dt>0&&!reset&&!resize)out<<" lambda_Ns="<<h.normal.x/dt<<','<<h.normal.y/dt<<','<<h.normal.z/dt<<','<<h.normal.w/dt;
            }
            if(stage==guideFinish&&!reset&&dt>0&&!resize&&!jump){
                out<<" dp_image=";xyz(diff(p,guide[guideStart].p));
                out<<" dv_image=";xyz(diff(h.velocity,guide[guideStart].velocity));
            }
            if(stage==guideFinish&&guide[guideImpulse].strands){
                out<<" porteur=";xyz(h.carrier);
                out<<" v_incidente=";xyz(guide[guideImpulse].prediction);
                out<<" v_avant_plans=";xyz(guide[guideImpulse].velocity);
            }
            out<<'\n';prev=p;valid=true;
        };
        if(!reset)row("entree",guideStart);
        for(auto& p:passes)if(p.guide!=guideStart)row(p.name,p.guide);
    }
    void write(std::ostream& out,unsigned count,bool reset,double dt,bool dressing)const{
        out<<std::scientific<<std::setprecision(8)<<"transport="<<jump<<" reechelonnage="<<resize<<'\n';
        writeGuide(out,count,reset,dt);
        if(groups)for(unsigned part=0;part<2;part++){
            const char* name=part?"bas":"haut";
            const Piece* prev=nullptr;
            for(unsigned s=0;s<stageCount;s++)if(active(s,dt>0,dressing,seams)){
                auto& a=pieces[s][part];auto& m=a.motion;
                out<<"energie="<<name<<" passe="<<stages[s]<<" Ec="<<a.kinetic<<" Eg="<<a.potential
                   <<" Em="<<a.membrane<<" Ef="<<a.bend<<" Er="<<a.tape<<" E="<<a.total();
                if(prev)out<<" dEc="<<a.kinetic-prev->kinetic<<" dEg="<<a.potential-prev->potential
                           <<" dEl="<<a.elastic()-prev->elastic()<<" dE="<<a.total()-prev->total();
                if(s==contactStep||(s>=trialStep&&s<=reverseTiles)||s>=coupledStep){
                    out<<" W_peau="<<a.skin<<" W_gant="<<a.hand
                       <<" peau="<<unsigned(m.support.x)<<'/'<<unsigned(m.support.y)
                       <<" gant="<<unsigned(m.support.z)<<'/'<<unsigned(m.support.w)
                       <<" sol="<<unsigned(m.floorModes.x)<<'/'<<unsigned(m.floorModes.y)
                       <<" decroche="<<unsigned(m.floorModes.z)<<" raccroche="<<unsigned(m.floorModes.w);
                }
                if(s==initial||s==damageStep)out<<" ruptures="<<a.broken;
                if(m.peak.x>0)out<<" corr_mm="<<1000.*std::sqrt(m.peak.x)<<" id_corr="<<unsigned(m.ids.x);
                if(m.peak.y>0)out<<" dp_mm="<<1000.*std::sqrt(m.peak.y)<<" id_dp="<<unsigned(m.ids.y);
                if(m.peak.z>0)out<<" dv="<<std::sqrt(m.peak.z)<<" id_dv="<<unsigned(m.ids.z);
                if(m.peak.w>0)out<<" gain_Ec_max="<<m.peak.w<<" id_gain="<<unsigned(m.ids.w);
                out<<'\n';prev=&a;
            }
            if(dt>0&&!dressing){
                auto& a=pieces[initial][part];auto& b=pieces[acceptedStep][part];
                out<<"bilan="<<name<<" dE_pas="<<b.total()-a.total()<<" W_appuis="<<b.work()
                   <<" reste="<<b.total()-a.total()-b.work()<<" nouvelles_ruptures="<<b.broken-a.broken<<'\n';
            }
        }
        out<<std::fixed<<std::setprecision(6);
    }
};
}
