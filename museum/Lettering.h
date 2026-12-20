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
        // Only interactive arcade challenges have on-screen instructions.
        if(!m.arcade || !m.exhibit() || m.room>=5){
            previous=-1;
            mesh.clear();
            return false;
        }
        int stamp=m.room*100+m.score*2+int(m.won);
        if(stamp==previous)return false;
        previous=stamp;
        mesh.clear();
        static constexpr const char32_t* titles[]={U"Le service impérial",U"L’impôt sur les ailes",
            U"Les veuves de verre",U"La messe des machines",U"Le dernier soleil"};
        static constexpr const char32_t* room[]={U"I   /   PORCELAINE",U"II   /   ORIGAMI",
            U"III   /   TRANSPARENCE",U"IV   /   GRAND ORGUE",U"V   /   PLASMA"};
        static constexpr const char32_t* games[]={U"VISEZ LE CERCLE ET CASSEZ LA PORCELAINE.",
            U"ATTRAPEZ LE PAPILLON AU VOL.",U"GARDEZ LA GÂCHETTE SUR LA MÉDUSE.",
            U"JOUEZ QUAND LES DEUX ANNEAUX COÏNCIDENT.",U"ÉCLIPSEZ LE SOLEIL DANS SA COURSE."};
        int j=m.room;
        box(-.965f,.34f,1.93f,.285f,ink,3);
        for(float side:{-1.f,1.f}){
            box(side*.935f,.373f,.004f,.19f,gold);
            diamond(side*.935f,.58f,.01f,aqua);
        }
        text(room[j],1,.57f,.032f,1.28f,gold);
        text(titles[j],0,.395f,.125f,1.75f,ivory);
        auto a=m.won?U"BRAVO.  VOUS ÊTES DÉSORMAIS UNE ŒUVRE.":games[j];
        auto b=m.won?U"A   /   SALLE SUIVANTE      B   /   RETOUR":U"GÂCHETTE OU A     /     B  RETOUR";
        for(int k=0;k<8;k++)diamond((k-3.5f)*.065f,-.328f,.017f,k<m.score?gold:V{.23f,.25f,.32f});
        float y=-.465f;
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
