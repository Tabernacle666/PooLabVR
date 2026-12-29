#include "Study.h"
namespace Relief {
std::string Study::report(bool complete)const{
    std::ostringstream f;
    f<<std::fixed<<std::setprecision(2)
     <<"OASIS / World50 Clever / protocole 3 / première passe seule\n"
     <<(complete?"Séance terminée":"Bilan provisoire")<<" · "<<log.size()<<"/24 · graine "<<seed<<"\n"
     <<"B invisible · X visible sans importance · A marquant. X ne valide jamais B.\n"
     <<"24 lieux distincts, blocs de 500 m, fenêtre centrale de 200 m à taille réelle.\n"
     <<"Bords exacts, sources Copernicus GLO-30 et ESA WorldCover. Matériau et couvert expérimentaux.\n\n";
    auto summary=[&](int track,int band){
        int n[4]{},weights[4]{};
        for(auto& a:log){
            auto& t=a.trial;
            if((track>=0&&track!=t.track())||!t.band()||(band>=0&&band!=t.band()))continue;
            ++n[a.reply];weights[a.reply]+=sites[t.patch].before-sites[t.patch].after;
        }
        f<<"B "<<n[No]<<" · X "<<n[Unsure]<<" · A "<<n[Yes]
         <<"  |  octets intérieurs associés B "<<weights[No]<<" / X "<<weights[Unsure]<<" / A "<<weights[Yes]<<"\n";
    };
    int controls=0,miss=0;
    for(auto& a:log)if(!a.trial.band()){++controls;if(a.reply!=No)++miss;}
    f<<"Témoins identiques reconnus "<<controls-miss<<"/"<<controls<<"\n";
    if(miss)f<<"Attention, fausses alertes sur témoins. Revérifier les comparaisons avant toute décision.\n";
    f<<"Modifications hors témoins   ";summary(-1,-1);
    for(int k=0;k<tracks;++k){
        f<<materials[k%3]<<" · "<<coverNames[k/3]<<"   ";summary(k,-1);
    }
    f<<"\nPIVOT 4–5 m   /   même distance, angle, présentation et matériau dans chaque paire\n";
    f<<"4 m   ";summary(-1,4);
    f<<"5 m   ";summary(-1,5);
    for(int k=0;k<tracks;++k){
        f<<materials[k%3]<<" · "<<coverNames[k/3];
        const Answer* hit[2]{};
        for(auto& a:log)if(a.trial.track()==k&&a.trial.slot()<2)hit[a.trial.band()-4]=&a;
        for(int j=0;j<2;++j)f<<"   "<<4+j<<" m = "<<(hit[j]?labels[hit[j]->reply]:"à venir");
        if(hit[0]&&hit[1]){
            auto low=hit[0]->reply,high=hit[1]->reply;
            if(low>high)f<<"  · inversion à revérifier";
            else if(low==No&&high==No)f<<"  · invisible aux deux niveaux";
            else if(low==No)f<<"  · sortie de l'invisible entre les deux exemples";
            else if(low==Unsure||high==Unsure)f<<"  · marge perceptible";
            else f<<"  · marquant dès 4 m";
        }
        f<<"\n";
    }
    f<<"\nCOURBE DU CORPUS   /   "<<blocksMeasured<<" blocs de test, coût intérieur cumulé\n"
     <<"Pic, RMS vertical et RMS des normales. Les autres contraintes restent fixes jusqu’à 5 m.\n";
    constexpr const char* gates[]={"Exact","1 m","2 m","3 m","4 m","5 m","5 m et normales 4,5°","5 m et RMS 2 m","6 m","7 m"};
    for(int i=0;i<10;++i){
        f<<gates[i]<<"   "<<interiorBytes[i]<<" octets";
        if(i)f<<"   gain marginal "<<interiorBytes[i-1]-interiorBytes[i];
        f<<"\n";
    }
    f<<"La courbe exclut le dictionnaire, les bordures, les matériaux et l’index. Aucun taux mondial déduit.\n"
     <<"Les essais 4 et 5 m gardent RMS ≤ 1,5 m et normales ≤ 3,2°. Les autres parcelles servent à sonder les limites.\n"
     <<"Le relief est comparé à l’original sur 121 hauteurs. Projection RMS sur les 25 points cadrés, sans suivi du regard.\n"
     <<"Sol apparent et RMS apparent estimés sur le premier instant seulement. -1 = indisponible.\n"
     <<"Aucune validation du drainage, des collisions ou des contacts.\n\n"
     <<"essai;milieu;sol;présentation;distance_m;angle_deg;site;latitude;longitude;strate;mode;octets_exacts;octets_test;"
     <<"rms_m;pic_m;normales_rms_deg;normales_max_deg;rms_cadré_m;projection_arcmin;sol_apparent_pct;rms_apparent_cm;original;"
     <<"réponse;relectures;reprises;modifications;premier_choix_s;temps_actif_s;alternances;distance_min;distance_max;angle_min;angle_max;images;écarts_cadence\n";
    int n=0;
    for(auto& a:log){
        auto t=a.trial;auto& site=sites[t.patch];Pair p(t);
        f<<++n<<';'<<coverNames[t.cover()]<<';'<<materials[t.material()]<<';'<<modes[t.side()]<<';'<<t.distance()<<';'<<t.angle()
         <<';'<<site.name<<';'<<std::setprecision(7)<<site.lat<<';'<<site.lon<<std::setprecision(3)<<';'<<bands[t.band()]<<';'
         <<(!t.band()?"identique":site.mode==1?"bords":"9 motifs")<<';'<<site.before<<';'<<site.after<<';'
         <<p.rms<<';'<<p.peak<<';'<<p.normalRms<<';'<<p.normalMax<<';'<<p.visibleRms<<';'<<p.arc(t)<<';'
         <<a.exposed<<';'<<a.exposedError<<';'<<(!t.band()?"identiques":t.side()?(t.reverse?"droite":"gauche"):(t.reverse?"second":"premier"))<<';'
         <<labels[a.reply]<<';'<<a.replays<<';'<<a.restarts<<';'<<a.edits<<';'<<a.decisionSeconds<<';'<<a.seconds
         <<';'<<a.switches<<';'<<a.nearEye<<';'<<a.farEye<<';'<<a.lowAngle<<';'<<a.highAngle<<';'<<a.frames<<';'<<a.gaps<<"\n";
    }
    return f.str();
}
}
