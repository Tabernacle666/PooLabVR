#include "Study.h"
namespace Relief {
std::string Study::report(bool complete)const{
    std::ostringstream f;
    f<<std::fixed<<std::setprecision(3);
    f<<"OASIS   /   Perception du relief   /   protocole 1\n"
     <<(complete?"Séance terminée":"Séance partielle")<<"   ·   "<<log.size()<<" réponses   ·   graine "<<seed<<"\n"
     <<"Carrés de 10 × 10 m, relevés USGS 3DEP au pas de 1 m. Bordure conservée.\n"
     <<"Le test mesure la détection visuelle en VR. Les résultats ne valident ni les contacts ni le drainage.\n"
     <<"Les seuils sont des observations individuelles. Une limite extérieure à la gamme reste inconnue.\n\n";
    struct Count {int same{},falseYes{},doubt{},pos{},noticed{},repeat{},match{},other{},stable{},motion{},unchanged{},yes[2]{},n[2]{};};
    auto summarize=[&](int c){
        Count n;
        for(auto& a:log){
            auto t=a.trial;
            if(c>=0&&c!=t.cell)continue;
            if(t.repeatOf>=0){
                auto& original=log[t.repeatOf];
                bool equal=a.reply==original.reply;
                if(original.trial.patch!=t.patch){++n.other;n.stable+=equal;}
                else if(original.trial.motion!=t.motion){++n.motion;n.unchanged+=equal;}
                else{++n.repeat;n.match+=equal;}
            }
            else if(t.kind==Same){++n.same;n.falseYes+=a.reply==Yes;n.doubt+=a.reply==Unsure;}
            else if(t.kind==Positive){++n.pos;n.noticed+=a.reply==Yes;}
            else{++n.n[t.reverse];n.yes[t.reverse]+=a.reply==Yes;}
        }
        f<<"Faux oui "<<n.falseYes<<"/"<<n.same<<" (hésitations sur identiques "<<n.doubt
         <<")   |   témoin détecté "<<n.noticed<<"/"<<n.pos<<"   |   réponse stable après inversion "<<n.match<<"/"<<n.repeat
         <<"\nStabilité avec ou sans rotation "<<n.unchanged<<"/"<<n.motion
         <<"   |   même réponse sur une autre parcelle "<<n.stable<<"/"<<n.other
         <<"   |   oui avec original en premier "<<n.yes[0]<<"/"<<n.n[0]<<" ou en second "<<n.yes[1]<<"/"<<n.n[1]<<"\n";
    };
    summarize(-1);
    f<<"Une fraction avec dénominateur nul est sans observation. Les deux ordres peuvent avoir des difficultés différentes.\n"
     <<"Niveaux du dictionnaire en nombre de corrections exactes sur 81, du plus fidèle au plus simplifié.\n";
    for(int i:keep)f<<i<<" ";
    f<<"\nDéplacements latéraux nominaux au centre en cm\n";
    for(float m:moves)f<<m*100<<" ";
    f<<"\n\nCONDITIONS   /   niveaux de 1 à 7, du plus discret au plus marqué\n";
    f<<"Les répétitions et essais de transfert sont exclus des seuils. Une réponse isolée reste à confirmer.\n";
    for(int c=0;c<cells;++c){
        Trial q{};q.cell=c;
        f<<"\n"<<coverNames[q.cover()]<<"   "<<int(q.distance())<<" m   "<<int(q.angle())<<"°\n";summarize(c);
        for(auto k:{Dictionary,Displace}){
            std::array<Reply,grades> observed{};
            for(auto& a:log)if(a.trial.cell==c&&a.trial.kind==k&&a.trial.repeatOf<0)observed[a.trial.level]=a.reply;
            f<<kinds[k]<<"  ";
            bool inconsistent=false;int last=0;
            for(int i=0;i<grades;++i)if(observed[i]){
                f<<i+1<<"="<<labels[observed[i]]<<"  ";
                inconsistent|=last>observed[i];last=observed[i];
            }
            if(!last)f<<"aucun essai";
            else{
                int invisible=-1,doubt=-1,visible=-1;
                for(int i=0;i<grades;++i){
                    if(observed[i]==No)invisible=i;
                    if(observed[i]==Unsure&&doubt<0)doubt=i;
                    if(observed[i]==Yes&&visible<0)visible=i;
                }
                auto describe=[&](int i){
                    if(i<0)f<<"non observé";
                    else if(k==Dictionary)f<<keep[i]<<" corrections";
                    else f<<moves[i]*100<<" cm";
                };
                f<<"\n  Dernier non = ";describe(invisible);
                f<<"   premier doute = ";describe(doubt);
                f<<"   premier oui = ";describe(visible);
            }
            if(inconsistent)f<<"   ordre des réponses contradictoire";
            f<<"\n";
        }
    }
    f<<"\nDÉTAILS   /   unité des écarts verticaux = cm, normales = degrés, temps = secondes\n";
    f<<"essai;milieu;distance_m;angle_deg;parcelle;site;UTM_N;est;nord;alt_centre;type;niveau;code;gain_mm;corrections;decalage_cm;rms_cm;max_cm;normale_rms;normale_max;original_second;rotation;reprise_de;réponse;relectures;recentrages_ou_reprises_XR;modifications;temps_actif;distance_min;distance_max;angle_min;angle_max;images;écarts_cadence\n";
    int i=0;
    for(auto& a:log){
        auto t=a.trial;Pair p(t);auto& m=patches[t.patch];
        f<<++i<<';'<<coverNames[t.cover()]<<';'<<t.distance()<<';'<<t.angle()<<';'<<t.patch<<';'<<m.site<<';'
         <<m.zone<<';'<<m.easting<<';'<<m.northing<<';'<<m.elevation<<';'<<kinds[t.kind]<<';'<<(t.kind<Same?t.level+1:0)<<';'
         <<p.code<<';'<<p.gainMm<<';'<<(t.kind==Dictionary?keep[t.level]:-1)<<';'<<p.displacement*100<<';'
         <<p.rms*100<<';'<<p.peak*100<<';'<<p.normalRms<<';'<<p.normalMax<<';'<<t.reverse<<';'<<t.motion<<';'<<t.repeatOf+1
         <<';'<<labels[a.reply]<<';'<<a.replays<<';'<<a.restarts<<';'<<a.edits<<';'<<a.seconds<<';'<<a.nearEye<<';'
         <<a.farEye<<';'<<a.lowAngle<<';'<<a.highAngle<<';'<<a.frames<<';'<<a.gaps<<"\n";
    }
    return f.str();
}
}
