#include "Study.h"
namespace Relief {
std::string Study::report(bool complete)const{
    std::ostringstream f;
    f<<std::fixed<<std::setprecision(3);
    f<<"OASIS   /   Perception du relief   /   protocole 2\n"
     <<(complete?"Séance terminée":"Séance partielle")<<"   ·   "<<log.size()<<"/"<<questions
     <<" réponses   ·   graine "<<seed<<"\n"
     <<"Chaque essai utilise une parcelle distincte de 10 × 10 m. Pas de 1 m, USGS 3DEP.\n"
     <<"La question porte sur une différence de forme. Non = différence non perçue.\n"
     <<"Mutualisation intégrale de l’intérieur = 40 points de bord gardés, aucune correction locale sur les 81 autres.\n"
     <<"Le motif commun peut être tourné, réfléchi et mis à l’échelle. Bords seuls = interpolation sans motif.\n"
     <<"Les nombres décrivent cet échantillon adaptatif. Ils ne prédisent ni des octets ni un taux mondial.\n";
    auto summary=[&](int cover,int mode,int distance=0){
        int replies[4]{},shared[4]{},nulls[4]{},order[2]{},hits[2]{};
        for(auto& a:log){
            auto& t=a.trial;
            if(distance&&int(t.distance())!=distance)continue;
            if((cover>=0&&t.cover()!=cover)||(mode>=0&&t.side()!=bool(mode)))continue;
            if(t.kind==Same){++nulls[a.reply];continue;}
            ++replies[a.reply];++order[t.reverse];hits[t.reverse]+=a.reply==Yes;
            if(t.shared())++shared[a.reply];
        }
        auto counts=[&](int* n){
            int total=n[Yes]+n[Unsure]+n[No];
            if(total)f<<n[No]<<" non, "<<n[Unsure]<<" hésitation(s), "<<n[Yes]<<" oui";
            else f<<"aucun essai";
        };
        f<<"\n"<<(cover<0?"Ensemble":coverNames[cover])<<"   ·   "<<(mode<0?"deux présentations":modes[mode])<<(distance?"   ·   "+std::to_string(distance)+" m":"")
         <<"\n  Modifications réelles     ";counts(replies);
        f<<"\n  Dont intérieur mutualisé  ";counts(shared);
        f<<"\n  Paires identiques         ";counts(nulls);
        if(mode>=0&&order[0]&&order[1])f<<"\n  Détections selon la place de l’original   "
            <<(mode?"gauche ":"premier ")<<hits[0]<<"/"<<order[0]<<"   "
            <<(mode?"droite ":"second ")<<hits[1]<<"/"<<order[1];
        f<<"\n";
    };
    summary(-1,-1);summary(-1,1,30);summary(-1,0,30);summary(-1,0,12);
    for(int c=0;c<covers;++c)summary(c,-1);
    f<<"\nCANDIDATS À REVÉRIFIER   /   différence non perçue, sans correction intérieure\n";
    int candidates=0;
    for(size_t i=0;i<log.size();++i){
        auto& a=log[i];auto& t=a.trial;
        if(a.reply!=No||!t.shared())continue;
        ++candidates;Pair p(t);
        f<<"#"<<i+1<<"  "<<coverNames[t.cover()]<<"  "<<modes[t.side()]<<"  "<<kinds[t.kind]
         <<"  "<<int(t.distance())<<" m  "<<int(t.angle())<<"°  max "<<100*p.peak
         <<" cm  normales RMS "<<p.normalRms<<"°";
        if(a.exposed>=0)f<<"  sol apparent "<<std::lround(a.exposed)<<" %";
        if(a.gaps||a.restarts)f<<"  (cadence ou reprise à vérifier)";
        f<<"\n";
    }
    if(!candidates)f<<"Aucun candidat observé.\n";
    f<<"Ne pas extrapoler aux contacts, au drainage, aux routes ni aux déformations du sol.\n"
     <<"Les angles de déplacement projeté sont des approximations au centre, en minutes d’arc.\n"
     <<"Sol apparent = part du sol de référence visible après végétation, depuis le centre, au début du vent.\n"
     <<"RMS apparent = erreur verticale sur ces pixels du sol. Estimation géométrique, sans suivi du regard. -1 = indisponible.\n"
     <<"Les témoins identiques sont exclus des modifications. Les présentations utilisent des parcelles distinctes.\n"
     <<"Les répartitions gauche/droite et premier/second ne suffisent pas pour isoler un biais.\n\n"
     <<"essai;milieu;présentation;distance_m;angle_deg;parcelle;site;UTM_N;est;nord;alt_centre;type;code;gain_mm;corrections;sonde_sans_correction;"
     <<"rms_cm;max_cm;normale_rms_deg;normale_max_deg;projection_arcmin;sol_apparent_pct;rms_apparent_cm;original;réponse;relectures;reprises;modifications;"
     <<"premier_choix_s;temps_actif_s;alternances;distance_min;distance_max;angle_min;angle_max;images;écarts_cadence\n";
    int i=0;
    for(auto& a:log){
        auto t=a.trial;Pair p(t);auto& m=patches[t.patch];
        f<<++i<<';'<<coverNames[t.cover()]<<';'<<modes[t.side()]<<';'<<t.distance()<<';'<<t.angle()<<';'
         <<t.patch<<';'<<m.site<<';'<<m.zone<<';'<<m.easting<<';'<<m.northing<<';'<<m.elevation<<';'
         <<kinds[t.kind]<<';'<<p.code<<';'<<p.gainMm<<';'<<(t.kind==Same?-1:t.preserve)<<';'<<t.probe<<';'
         <<p.rms*100<<';'<<p.peak*100<<';'<<p.normalRms<<';'<<p.normalMax<<';'<<Cues::of(t,p).arcmin<<';'<<a.exposed<<';'<<a.exposedError<<';'
         <<(t.kind==Same?"identiques":t.side()?(t.reverse?"droite":"gauche"):(t.reverse?"second":"premier"))<<';'
         <<labels[a.reply]<<';'<<a.replays<<';'<<a.restarts<<';'<<a.edits<<';'<<a.decisionSeconds<<';'<<a.seconds
         <<';'<<a.switches<<';'<<a.nearEye<<';'<<a.farEye<<';'<<a.lowAngle<<';'<<a.highAngle<<';'<<a.frames<<';'<<a.gaps<<"\n";
    }
    return f.str();
}
}
