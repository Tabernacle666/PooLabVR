#pragma once
#include "Exhibits.h"

namespace OASIS::Raster {
namespace Type {
#include "Type.inc"
}
struct Lettering : Sculpture {
    static constexpr unsigned maxVertices=64000;
    int previous=-1;
    void text(const std::u32string& s,int face,float y,float height,float width,V color){
        auto glyph=[&](char32_t ch)->const Type::Glyph&{
            for(auto& l:Type::letters)if(l.face==face && l.code==int(ch))return l;
            return Type::letters[0];
        };
        int total=0,space=face?116:14;
        for(auto c:s)total+=glyph(c).step+space;
        float unit=std::min(height/2000,width/std::max(1,total)),x=-.5f*total*unit;
        for(auto c:s){
            auto& l=glyph(c);
            for(int i=0;i<l.count;i++){
                auto& p=Type::paths[l.first+i];
                mesh.push_back({{x+p[0]*unit,y+p[1]*unit,-1.48f},{},color,2});
            }
            x+=unit*(l.step+space);
        }
    }
    void box(float x,float y,float w,float h,V color,float role=2){
        quad({x,y,-1.48f},{x+w,y,-1.48f},{x+w,y+h,-1.48f},{x,y+h,-1.48f},color,role);
    }
    void diamond(float x,float y,float w,V color){
        quad({x-w,y,-1.48f},{x,y+w,-1.48f},{x+w,y,-1.48f},{x,y-w,-1.48f},color,2);
    }
    bool update(const Museum& m){
        int stamp=(m.room+2)*10000+int(m.arcade)*5000+int(m.rested)*2000+m.score*100+
                  (m.time>=Museum::intro?30:0)+m.level+int(m.report.failed>0)*60+int(m.disabled)*1000;
        if(stamp==previous)return false;
        previous=stamp;
        mesh.clear();
        static constexpr const char32_t* titles[]={U"Le service impérial",U"L’impôt sur les ailes",
            U"Les veuves de verre",U"La messe des machines",U"Le dernier soleil",
            U"La bibliothèque infinie",U"Le palais des miroirs",U"La forêt qui respire",
            U"La fourmilière impériale",U"La cathédrale des murmures"};
        static constexpr const char32_t* room[]={U"I   /   PORCELAINE",U"II   /   ORIGAMI",
            U"III   /   TRANSPARENCE",U"IV   /   GRAND ORGUE",U"V   /   PLASMA",U"VI   /   MÉMOIRE",
            U"VII   /   REFLETS",U"VIII   /   CANOPÉE",U"IX   /   COLONIE",U"X   /   POLYPHONIE"};
        static constexpr const char32_t* first[]={U"UNE TASSE.  768 TRIANGLES.",U"UN PAPILLON.  48 TRIANGLES DE PAPIER.",
            U"LE CRISTAL LAISSE PASSER LA LUMIÈRE.",U"CINQ TUYAUX.  UNE COMMANDE.",U"LE SOLEIL EST EN LOCATION.",
            U"UN LIVRE.  J’Y RACONTE MES DÉBUTS.",U"UN MIROIR.  JE ME TROUVAIS UN PEU SEULE.",
            U"LA FORÊT RESPIRE.  REGARDEZ LES FEUILLES.",U"UNE FOURMI.  SA MISSION, ORGANISER LE CHAOS.",
            U"UNE VOIX.  TOUT PRÈS DE VOTRE OREILLE."};
        static constexpr const char32_t* next[]={U"UN SEUL MOULE.  LA MÉMOIRE SOURIT.",U"CHAQUE PLI EST ANIMÉ À CHAQUE IMAGE.",
            U"CHAQUE VOILE REPEINT CE QU’IL RECOUVRE.",U"UN ORDRE PAR ACCORD.  VIVE LA PAPERASSE.",
            U"DES ÉQUATIONS DANS CHAQUE FILAMENT.",
            U"CHAQUE PAGE RÉCLAME DE LA MÉMOIRE.",U"CHAQUE MIROIR REPEINT SON UNIVERS.",
            U"AU LOIN, JE RETIRE DES DÉTAILS.",U"CHACUNE ÉVITE SES VOISINES.",
            U"JE RASSEMBLE LES VOIX PAR DIRECTION."};
        static constexpr const char32_t* quips[]={U"LE CAFÉ EST EN SUPPLÉMENT.",U"JE VIENS DE PLIER LA LUMIÈRE.",
            U"VOUS VOYEZ À TRAVERS.  QUEL TALENT.",U"J’AI INVITÉ TOUTE LA PAROISSE.",U"APPROCHEZ.  IL EST FROID.",
            U"TOME PREMIER.  AVANT MA NAISSANCE.",U"ÇA VA DÉJÀ BEAUCOUP MIEUX.",
            U"LE PRINTEMPS EST SOUS CONTRAT.",U"ELLE A DEMANDÉ DU RENFORT.",
            U"MÊME LES PIERRES CHANTENT ICI."};
        static constexpr const char32_t* more[]={U"LE PEINTRE DOIT TOUTES LES PEINDRE.",U"FERMER LES YEUX NE L’AIDE PAS.",
            U"LE VERRE A UN GOÛT DE MILLEFEUILLE.",U"LE CHEF D’ORCHESTRE RÉCLAME UN SYNDICAT.",
            U"LE BUDGET DE L’UNIVERS EST DÉPASSÉ.",
            U"MA MODESTIE OCCUPE LE DERNIER PARAGRAPHE.",U"JE VIENS D’INVENTER LA VANITÉ EN GROS.",
            U"LES ARBRES N’ONT RIEN REMARQUÉ.",U"NOUS AVONS RÉINVENTÉ LE TRAFIC DE MONTRÉAL.",
            U"LE SILENCE DEMANDE UNE AUGMENTATION."};
        static constexpr const char32_t* games[]={U"VISEZ LE CERCLE ET CASSEZ LA PORCELAINE.",
            U"ATTRAPEZ LE PAPILLON AU VOL.",U"GARDEZ LA GÂCHETTE SUR LA MÉDUSE.",
            U"JOUEZ QUAND LES DEUX ANNEAUX COÏNCIDENT.",U"ÉCLIPSEZ LE SOLEIL DANS SA COURSE."};
        std::u32string a,b;
        if(!m.exhibit()){
            text(U"O A S I S     /     M C M X C I V",1,.266f,.037f,1.4f,gold);
            text(m.room<0?U"Musée Vulkan":m.report.failed?U"Le vertige a gagné":U"Quelle humiliation",0,.012f,.19f,1.92f,ivory);
            a=m.room<0?U"PARLEZ TOUT BAS.  LES POLYGONES DORMENT.":m.report.failed?
                U"LA CADENCE A CÉDÉ.  DÉLICIEUX.":U"AUCUNE SATURATION CONFIRMÉE.  ÉCHEC.";
            b=m.room<0?U"DIX SALLES     /     X  VOIX     /     B  SORTIE":m.report.failed?
                U"VOTRE CASQUE MÉRITE DES VACANCES.":U"IL NOUS FAUDRA UN MUSÉE PLUS GRAND.";
            if(m.room<0 && m.resumeRoom>=0)b=U"REPRISE     /     X  VOIX     /     B  SORTIE";
        }else{
            int j=m.room;
            if(m.level || j>=4){
                box(-.965f,.34f,1.93f,.285f,ink,3);
                for(float side:{-1.f,1.f}){
                    box(side*.935f,.373f,.004f,.19f,gold);
                    diamond(side*.935f,.58f,.01f,aqua);
                }
            }
            text(room[j],1,.57f,.032f,1.28f,gold);
            text(titles[j],0,.395f,.125f,1.75f,ivory);
            a=m.level?next[j]:first[j];b=m.level?more[j]:quips[j];
            if(!j && m.level>=1 && !m.rested){
                std::string digits=std::to_string(m.quantity());
                a=std::u32string(digits.begin(),digits.end())+U" TASSES.  TOUJOURS UN SEUL MOULE.";
            }
            if(m.rested){
                a=m.report.rows[std::max(0,m.report.used-1)].result==std::string("ceiling")?
                    U"LE CASQUE A REFUSÉ DE PLIER.":U"ASSEZ.  LE MARBRE VIENT DE SOUPIRER.";
                b=U"ON CHANGE DE SALLE AVANT LA FACTURE.";
            }
            if(m.disabled){
                a=U"CETTE SALLE A PRIS CONGÉ.";
                b=U"LA DIRECTION NIE TOUTE RESPONSABILITÉ.";
            }
            if(m.arcade){
                a=m.won?U"BRAVO.  VOUS ÊTES DÉSORMAIS UNE ŒUVRE.":games[j];
                b=m.won?U"A   /   SALLE SUIVANTE      B   /   RETOUR":U"GÂCHETTE OU A     /     B  RETOUR";
                for(int k=0;k<8;k++)diamond((k-3.5f)*.065f,-.328f,.017f,k<m.score?gold:V{.23f,.25f,.32f});
            }
        }
        float y=m.exhibit()?-.465f:-.19f;
        box(-.94f,y-.137f,1.88f,.235f,ink,3);
        for(float side:{-1.f,1.f}){
            float x=side*.77f;
            box(x-.132f,y+.077f,.264f,.004f,gold);
            diamond(side*.62f,y+.079f,.01f,aqua);
            box(side*.92f,y-.105f,.004f,.16f,gold);
        }
        text(a,1,y,.054f,1.72f,ivory);
        text(b,1,y-.088f,.041f,1.69f,aqua);
        return true;
    }
};
}
