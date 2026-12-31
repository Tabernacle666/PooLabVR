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
    "HairFaces.tissu","TextileResolve.impulsion","TextileBalance.entree",
    "TextileBalance.coutures","TextileBalance.tuiles","TextileGather.fils",
    "TextileEquilibrium.base","TextileEquilibrium.correction","TextileCandidate","TextileCandidate.final"
};
static_assert(std::size(stages)==stageCount);
struct Piece {
    double kinetic{},potential{},membrane{},bend{},tape{},skin{},hand{};
    unsigned broken{},loops{};
    float maxTapeTension{};
    Totals motion{};
    double elastic()const{return membrane+bend+tape;}
    double total()const{return kinetic+potential+elastic();}
    double work()const{return skin+hand;}
    void add(const Totals& t,bool vertices){
        if(vertices)motion=t;
        else if(t.ids.y>0){
            ++loops;
            if(t.ids.z>maxTapeTension)maxTapeTension=t.ids.z;
        }
        kinetic+=t.energy.x;potential+=t.energy.y;membrane+=t.energy.z;bend+=t.energy.w;
        tape+=t.extra.x;skin+=t.extra.y;hand+=t.extra.z;broken+=unsigned(t.extra.w);
    }
};
struct PassTrace {
    struct Pass {const char* name;unsigned layer,part;};
    std::vector<Pass> passes;
    unsigned groups{};
    bool seams{},jump{};
    std::vector<std::array<Piece,2>> pieces;
    size_t summarySize()const{return size_t(groups)*stageCount*totalBytes;}
    size_t scratchBytes(unsigned vertices,unsigned faces)const{
        return size_t(vertices)*stageCount*sampleBytes+sizeof(uint)*faces+summarySize();
    }
    static bool active(uint stage,bool step,bool dressing,bool seams){
        if(!step)return stage==initial||(stage==liftStep&&dressing);
        if(stage==seamsStep||stage==reverseSeams)return seams;
        return stage!=foldImpulse||!dressing;
    }
    void collect(const unsigned char* data,bool step,bool dressing){
        if(!groups)return;
        pieces.resize(stageCount);
        for(unsigned s=0;s<stageCount;s++)if(active(s,step,dressing,seams)){
            for(unsigned k=0;k<groups;k++){
                Totals t;
                std::memcpy(&t,data+(s*groups+k)*totalBytes,sizeof t);
                unsigned part=k<2?k:unsigned(t.ids.x);
                if(part<2)pieces[s][part].add(t,k<2);
            }
        }
    }
    static void legend(std::ostream& out){
        out<<"Y | Ordre reel des dispatchs et parametres [layer,pass].\n"
           <<"Tissu en J par piece. Ec = cinetique, Eg = gravite rapportee a Dress, Em = membrane, Ef = flexion, Er = ruban. "
           <<"Er compte chaque boucle une fois et chaque bord ouvert localement. Les contraintes rigides n'ont pas d'energie elastique finie. dE = difference depuis la ligne precedente.\n"
           <<"boucles = anneaux intacts, meme detendus. tension_max_N_m = tension maximale par unite de largeur des anneaux.\n"
           <<"Les etats de travail ne sont pas des pas de temps. Gravite et entree de balance reconstruites. "
           <<"TextileEquilibrium = correction globale recuperee dans TextileCandidate avant les appuis, vitesse d essai = trajet/pas.\n"
           <<"Impulsion = Ec si la quantite de mouvement en attente etait appliquee. HairFaces actualise les ruptures.\n"
           <<"W_peau, W_gant = impulsion de contact . vitesse de surface imposee, total au stade indique. "
           <<"Seule la derniere ligne engage ces travaux. Sol immobile. Le bilan n'isole pas la dissipation ni tous les echanges internes.\n"
           <<"corr_mm = maximum de la preprojection (Textile), chevauchement detecte (TextileLift, impulsions, balance) "
           <<"ou ecart deplacement-v*pas (final). Pics avec indice global. Appuis = adhere/glisse.\n"
           <<"Les chronos des passes incluent les sondes actives. copie_GPU comprend la reduction et le transfert final.\n";
    }
    void write(std::ostream& out,double dt,bool dressing)const{
        out<<std::scientific<<std::setprecision(8)<<"transport="<<jump<<"\nordre=";
        for(auto& p:passes){
            out<<p.name;
            if(p.layer||p.part)out<<'['<<p.layer<<','<<p.part<<']';
            out<<' ';
        }
        out<<'\n';
        if(groups)for(unsigned part=0;part<2;part++){
            const char* name=part?"bas":"haut";
            const Piece* prev=nullptr;
            for(unsigned s=0;s<stageCount;s++)if(active(s,dt>0,dressing,seams)){
                auto& a=pieces[s][part];auto& m=a.motion;
                out<<"energie="<<name<<" passe="<<stages[s]<<" Ec="<<a.kinetic<<" Eg="<<a.potential
                   <<" Em="<<a.membrane<<" Ef="<<a.bend<<" Er="<<a.tape<<" E="<<a.total();
                if(prev)out<<" dEc="<<a.kinetic-prev->kinetic<<" dEg="<<a.potential-prev->potential
                           <<" dEl="<<a.elastic()-prev->elastic()<<" dE="<<a.total()-prev->total();
                if(s==contactStep||(s>=trialStep&&s<=drawStep)||s>=coupledStep){
                    out<<" W_peau="<<a.skin<<" W_gant="<<a.hand
                       <<" peau="<<unsigned(m.support.x)<<'/'<<unsigned(m.support.y)
                       <<" gant="<<unsigned(m.support.z)<<'/'<<unsigned(m.support.w)
                       <<" sol="<<unsigned(m.floorModes.x)<<'/'<<unsigned(m.floorModes.y)
                       <<" decroche="<<unsigned(m.floorModes.z)<<" raccroche="<<unsigned(m.floorModes.w);
                }
                if(s==initial||s==damageStep)out<<" ruptures="<<a.broken;
                if(s==initial||s==drawStep||s==acceptedStep)
                    out<<" boucles="<<a.loops<<" tension_max_N_m="<<a.maxTapeTension;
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
