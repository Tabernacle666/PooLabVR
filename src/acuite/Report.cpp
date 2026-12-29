#include "Study.h"
namespace Relief {
std::string Study::report(bool complete)const{
    std::ostringstream f;
    f<<std::fixed<<std::setprecision(2)
     <<"OASIS / World50 Clever / protocole 4 / première passe seule\n"
     <<(complete?"Séance terminée":"Bilan provisoire")<<" · "<<log.size()<<"/24 · graine "<<seed<<"\n"
     <<"B invisible · X visible sans importance · A marquant. X ne valide jamais B.\n"
     <<"24 lieux distincts, 500 × 500 m à taille réelle, pas 50 m. Écart maximal de 4 m sur chaque modification.\n"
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
    f<<"\nFORMES ET MODIFICATIONS   /   les témoins sont séparés\n";
    for(int b=1;b<int(std::size(bands));++b){f<<bands[b]<<"   ";summary(-1,b);}
    f<<"\nCOURBE DU CORPUS   /   "<<blocksMeasured<<" blocs de test, coût intérieur cumulé\n";
    for(size_t i=0;i<std::size(interiorBytes);++i){
        f<<i<<" m   "<<interiorBytes[i]<<" octets";
        if(i)f<<"   gain marginal "<<interiorBytes[i-1]-interiorBytes[i];
        f<<"\n";
    }
    f<<"Le dictionnaire, les bordures, les matériaux et l’index sont exclus. Aucun taux mondial déduit.\n"
     <<"Tous les reliefs reçoivent les mêmes essais. La pente absolue ne décide jamais de l’admission.\n"
     <<"Contrôle par pente maximale du terrain initial, groupes cumulatifs\n"
     <<"pente_min_deg;blocs;modifiés_sans_symétrie;modifiés_toutes_options;nouveaux_à_4m;octets_gagnés_par_symétrie;octets_gagnés_par_pentes_locales\n";
    for(auto& row:slopeAudit)f<<row[0]<<';'<<row[1]<<';'<<row[2]<<';'<<row[3]<<';'<<row[4]<<';'<<row[5]<<';'<<row[6]<<"\n";
    f<<"Les limites concernent la reconstruction. RMS vertical ≤ 1,5 m sur 121 points, RMS des normales ≤ 3,2° sur 200 triangles.\n"
     <<"Projection angulaire approximative au centre. Sol apparent mesuré au premier rendu de la référence, œil 0, après végétation (-1 si indisponible).\n"
     <<"Arbres et triangles instanciés par parcelle, jeunes inclus. Matériaux et herbe de l’atelier simplifiés.\n"
     <<"Aucune validation du drainage, des collisions ou des contacts.\n\n"
     <<"essai;milieu;sol;présentation;distance_m;angle_deg;site;latitude;longitude;strate;mode;octets_exacts;octets_test;"
     <<"rms_m;pic_m;normales_rms_deg;normales_max_deg;dénivelé_m;pente_max_deg;pente_max_modifiée_deg;rotation_deg;projection_arcmin;sol_apparent_pct;arbres;triangles_arbres;original;"
     <<"réponse;relectures;reprises;modifications;premier_choix_s;temps_actif_s;alternances;distance_min;distance_max;angle_min;angle_max;images;écarts_cadence\n";
    constexpr const char* encoding[]={"identique","bords","9 motifs","9 motifs orientés",
                                     "9 motifs et pentes","9 motifs orientés et pentes"};
    int n=0;
    for(auto& a:log){
        auto t=a.trial;auto& site=sites[t.patch];Pair p(t);
        f<<++n<<';'<<coverNames[t.cover()]<<';'<<materials[t.material()]<<';'<<modes[t.side()]<<';'<<t.distance()<<';'<<t.angle()
         <<';'<<site.name<<';'<<std::setprecision(7)<<site.lat<<';'<<site.lon<<std::setprecision(3)<<';'<<bands[t.band()]<<';'
         <<encoding[site.mode]<<';'<<site.before<<';'<<site.after<<';'
         <<p.rms<<';'<<p.peak<<';'<<p.normalRms<<';'<<p.normalMax<<';'<<p.span<<';'<<p.slopeMax<<';'<<p.changedSlope<<';'<<site.turn*180<<';'<<p.arc(t)<<';'
         <<a.exposed<<';'<<a.treeCount<<';'<<a.triangleCount<<';'<<(!t.band()?"identiques":t.side()?(t.reverse?"droite":"gauche"):(t.reverse?"second":"premier"))<<';'
         <<labels[a.reply]<<';'<<a.replays<<';'<<a.restarts<<';'<<a.edits<<';'<<a.decisionSeconds<<';'<<a.seconds
         <<';'<<a.switches<<';'<<a.nearEye<<';'<<a.farEye<<';'<<a.lowAngle<<';'<<a.highAngle<<';'<<a.frames<<';'<<a.gaps<<"\n";
    }
    return f.str();
}
}
