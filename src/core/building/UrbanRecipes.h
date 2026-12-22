#pragma once
#include "BuildingPlan.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace OASIS::Buildings::Urban {
// Stable catalogue order: persisted recipe numbers are append-only.
// Dimensions in metres, inclusive of the roof parapet; no imported model per recipe.
enum class Style {House, Apartment, Shop, Civic, Hall, Industrial, Garage, Station};
struct Recipe { const char* name; const char* category; float width,depth,floorHeight; int floors; Style style; Material facade; };
inline constexpr Recipe Catalogue[]{
    {"MAISON BUNGALOW","RESIDENTIEL",10,9,3.1f,1,Style::House,Material::Wood},
    {"MAISON COTTAGE","RESIDENTIEL",9,11,3.0f,2,Style::House,Material::Wall},
    {"MAISON RANCH","RESIDENTIEL",17,10,3.1f,1,Style::House,Material::Sand},
    {"MAISON DE VILLE","RESIDENTIEL",6,12,3.1f,2,Style::House,Material::Concrete},
    {"MAISON JUMELEE","RESIDENTIEL",14,11,3.1f,2,Style::Apartment,Material::Sand},
    {"DUPLEX","RESIDENTIEL",11,13,3.0f,2,Style::Apartment,Material::Concrete},
    {"TRIPLEX","RESIDENTIEL",11,14,3.0f,3,Style::Apartment,Material::Cherry},
    {"QUADRUPLEX","RESIDENTIEL",15,14,3.0f,2,Style::Apartment,Material::Sand},
    {"CHALET","RESIDENTIEL",8,8,3.0f,1,Style::House,Material::Wood},
    {"MAISON MOBILE","RESIDENTIEL",5,14,2.8f,1,Style::House,Material::Metal},
    {"VILLA","RESIDENTIEL",19,15,3.2f,2,Style::House,Material::Wall},
    {"PENSION","RESIDENTIEL",14,18,3.1f,3,Style::Apartment,Material::Sage},
    {"COOP HABITATION","RESIDENTIEL",27,16,3.0f,3,Style::Apartment,Material::Concrete},
    {"IMMEUBLE 4 ET","RESIDENTIEL",24,17,3.0f,4,Style::Apartment,Material::Cherry},
    {"IMMEUBLE 8 ET","RESIDENTIEL",29,19,3.0f,8,Style::Apartment,Material::Concrete},
    {"RESIDENCE AINES","RESIDENTIEL",36,22,3.3f,3,Style::Apartment,Material::Sand},

    {"EPICERIE","COMMERCE",24,19,4.6f,1,Style::Shop,Material::Sand},
    {"DEPANNEUR","COMMERCE",10,9,3.2f,1,Style::Shop,Material::Cherry},
    {"BOULANGERIE","COMMERCE",12,11,3.4f,1,Style::Shop,Material::Wood},
    {"BOUCHERIE","COMMERCE",11,12,3.4f,1,Style::Shop,Material::Concrete},
    {"PHARMACIE","COMMERCE",20,14,3.8f,1,Style::Shop,Material::Wall},
    {"LIBRAIRIE","COMMERCE",14,15,3.5f,1,Style::Shop,Material::Wood},
    {"QUINCAILLERIE","COMMERCE",24,26,5.0f,1,Style::Shop,Material::Metal},
    {"MAGASIN DISQUES","COMMERCE",10,14,3.6f,1,Style::Shop,Material::Lilac},
    {"VIDEOTHEQUE","COMMERCE",16,13,3.5f,1,Style::Shop,Material::Mist},
    {"MARCHAND MEUBLES","COMMERCE",34,22,4.4f,1,Style::Shop,Material::Sand},
    {"ELECTRONIQUE","COMMERCE",19,19,3.8f,1,Style::Shop,Material::Metal},
    {"MERCERIE","COMMERCE",9,12,3.1f,1,Style::Shop,Material::Sage},
    {"FLEURISTE","COMMERCE",8,11,3.1f,1,Style::Shop,Material::Wall},
    {"MAGASIN SPORT","COMMERCE",22,18,4.2f,1,Style::Shop,Material::Concrete},
    {"CENTRE ACHATS","COMMERCE",68,41,5.5f,1,Style::Shop,Material::Concrete},
    {"GRAND MAGASIN","COMMERCE",40,32,4.1f,2,Style::Shop,Material::Sand},

    {"CLINIQUE MED","SANTE EDUCATION",21,16,3.5f,1,Style::Civic,Material::Wall},
    {"POLYCLINIQUE","SANTE EDUCATION",34,22,3.8f,2,Style::Civic,Material::Mist},
    {"CABINET DENTAIRE","SANTE EDUCATION",12,10,3.2f,1,Style::Civic,Material::Wall},
    {"OPTOMETRISTE","SANTE EDUCATION",11,9,3.2f,1,Style::Shop,Material::Mist},
    {"PHYSIOTHERAPIE","SANTE EDUCATION",17,14,3.4f,1,Style::Civic,Material::Sage},
    {"CLINIQUE VETO","SANTE EDUCATION",20,15,3.5f,1,Style::Civic,Material::Sand},
    {"HOPITAL LOCAL","SANTE EDUCATION",66,36,3.9f,4,Style::Civic,Material::Concrete},
    {"CLSC","SANTE EDUCATION",29,23,3.5f,2,Style::Civic,Material::Wall},
    {"GARDERIE","SANTE EDUCATION",18,14,3.1f,1,Style::House,Material::Sage},
    {"MATERNELLE","SANTE EDUCATION",26,19,3.3f,1,Style::Civic,Material::Sand},
    {"ECOLE PRIMAIRE","SANTE EDUCATION",56,28,3.7f,2,Style::Civic,Material::Cherry},
    {"ECOLE SECONDAIRE","SANTE EDUCATION",78,42,3.9f,3,Style::Civic,Material::Concrete},
    {"CEGEP","SANTE EDUCATION",85,47,4.0f,4,Style::Civic,Material::Concrete},
    {"ECOLE DE MUSIQUE","SANTE EDUCATION",18,14,3.6f,2,Style::Civic,Material::Wood},
    {"ECOLE METIERS","SANTE EDUCATION",43,30,5.5f,1,Style::Hall,Material::Concrete},
    {"BIBLIOTHEQUE","SANTE EDUCATION",28,20,4.1f,2,Style::Civic,Material::Sand},

    {"HOTEL DE VILLE","SERVICE PUBLIC",30,22,3.9f,3,Style::Civic,Material::Concrete},
    {"MAIRIE VILLAGE","SERVICE PUBLIC",14,12,3.4f,1,Style::Civic,Material::Wall},
    {"BUREAU DE POSTE","SERVICE PUBLIC",16,12,3.6f,1,Style::Civic,Material::Cherry},
    {"CASERNE POMPIERS","SERVICE PUBLIC",26,18,6.0f,1,Style::Garage,Material::Cherry},
    {"POSTE POLICE","SERVICE PUBLIC",27,19,3.7f,2,Style::Civic,Material::Concrete},
    {"PALAIS JUSTICE","SERVICE PUBLIC",38,28,4.0f,3,Style::Civic,Material::Sand},
    {"CENTRE COMMUNAUT","SERVICE PUBLIC",35,24,4.5f,1,Style::Hall,Material::Wood},
    {"SALLE MUNICIPALE","SERVICE PUBLIC",25,18,4.5f,1,Style::Hall,Material::Sage},
    {"MAISON JEUNES","SERVICE PUBLIC",13,12,3.3f,1,Style::House,Material::Sand},
    {"BUREAU EMPLOI","SERVICE PUBLIC",21,15,3.5f,2,Style::Civic,Material::Mist},
    {"BUREAU IMPOTS","SERVICE PUBLIC",30,21,3.6f,3,Style::Civic,Material::Concrete},
    {"GARE AUTOBUS","SERVICE PUBLIC",29,19,4.5f,1,Style::Hall,Material::Metal},
    {"GARE TRAIN","SERVICE PUBLIC",42,17,5.2f,1,Style::Hall,Material::Cherry},
    {"CENTRE AQUATIQUE","SERVICE PUBLIC",49,31,7.0f,1,Style::Hall,Material::Mist},
    {"ARENA","SERVICE PUBLIC",70,36,11.0f,1,Style::Hall,Material::Metal},
    {"GYMNASE","SERVICE PUBLIC",35,24,8.0f,1,Style::Hall,Material::Concrete},

    {"POSTE ESSENCE","SERVICES",22,16,4.8f,1,Style::Station,Material::Wall},
    {"GARAGE AUTO","SERVICES",19,14,4.8f,1,Style::Garage,Material::Metal},
    {"GARAGE CARROSSIE","SERVICES",25,18,5.0f,1,Style::Garage,Material::Concrete},
    {"LAVE AUTO","SERVICES",9,18,4.0f,1,Style::Garage,Material::Mist},
    {"CONCESSION AUTO","SERVICES",35,25,5.0f,1,Style::Shop,Material::Metal},
    {"BANQUE","SERVICES",18,14,3.5f,2,Style::Civic,Material::Concrete},
    {"CAISSE POPULAIRE","SERVICES",19,15,3.5f,1,Style::Civic,Material::Sand},
    {"RESTAURANT","SERVICES",19,15,3.5f,1,Style::Shop,Material::Wood},
    {"CASSE CROUTE","SERVICES",9,7,3.0f,1,Style::Shop,Material::Cherry},
    {"CAFE","SERVICES",9,11,3.2f,1,Style::Shop,Material::Sand},
    {"MOTEL","SERVICES",43,12,3.0f,1,Style::Apartment,Material::Wood},
    {"HOTEL","SERVICES",33,24,3.2f,5,Style::Apartment,Material::Sand},
    {"SALON COIFFURE","SERVICES",8,10,3.0f,1,Style::Shop,Material::Lilac},
    {"BUANDERIE","SERVICES",12,15,3.4f,1,Style::Shop,Material::Wall},
    {"CINEMA","SERVICES",37,28,7.0f,1,Style::Hall,Material::Cherry},
    {"SALLE QUILLES","SERVICES",30,36,5.5f,1,Style::Hall,Material::Wood},

    {"ENTREPOT","INDUSTRIEL",42,34,7.0f,1,Style::Industrial,Material::Metal},
    {"HANGAR","INDUSTRIEL",33,26,6.5f,1,Style::Industrial,Material::Metal},
    {"ATELIER SOUDURE","INDUSTRIEL",16,18,4.8f,1,Style::Garage,Material::Metal},
    {"ATELIER BOIS","INDUSTRIEL",25,20,5.5f,1,Style::Industrial,Material::Wood},
    {"SCIERIE","INDUSTRIEL",58,34,7.0f,1,Style::Industrial,Material::Metal},
    {"MINOTERIE","INDUSTRIEL",28,23,4.4f,3,Style::Industrial,Material::Concrete},
    {"USINE TEXTILE","INDUSTRIEL",61,35,4.5f,2,Style::Industrial,Material::Cherry},
    {"USINE METAL","INDUSTRIEL",72,42,9.0f,1,Style::Industrial,Material::Metal},
    {"USINE MEUBLES","INDUSTRIEL",54,28,6.0f,1,Style::Industrial,Material::Wood},
    {"IMPRIMERIE","INDUSTRIEL",37,25,4.6f,1,Style::Industrial,Material::Concrete},
    {"LAITERIE","INDUSTRIEL",36,28,5.5f,1,Style::Industrial,Material::Wall},
    {"BOULANGERIE IND","INDUSTRIEL",43,29,6.0f,1,Style::Industrial,Material::Sand},
    {"CENTRE TRI","INDUSTRIEL",65,38,7.5f,1,Style::Industrial,Material::Metal},
    {"DEPOT MUNICIPAL","INDUSTRIEL",34,22,5.5f,1,Style::Garage,Material::Concrete},
    {"GARAGE AUTOBUS","INDUSTRIEL",48,27,7.0f,1,Style::Garage,Material::Metal},
    {"CENTRE LOGISTIQ","INDUSTRIEL",86,45,9.0f,1,Style::Industrial,Material::Concrete},
};
inline constexpr size_t Count=std::size(Catalogue);
inline const Recipe& Get(uint32_t id){return Catalogue[id-1];}
inline Definition Define(uint32_t recipe,uint32_t instance){
    const auto& r=Get(recipe);
    Definition d{};d.id=instance;d.seed=instance;d.width=r.width;d.depth=r.depth;d.floors=r.floors;
    d.height=r.floorHeight*r.floors;d.slab=.20f;d.plenum=.30f;d.urban=true;d.urbanRecipe=recipe;
    return d;
}
// Shared source for the actual solid building and the wrist thumbnail. All
// openings are geometry; panes, frames, slabs and stairs have stable IDs.
inline Sector BuildRecipeSector(const Definition& d,int level){
    Sector s{};s.level=level;if(level<0)return s;
    const auto& r=Get(d.urbanRecipe);
    const float w=d.width,z=d.depth,y=d.Elevation(level),top=d.Elevation(level+1),t=.22f;
    uint64_t id=(d.id<<32)|(uint64_t(level+2)<<16);
    auto box=[&](float a,float b,float c,float e,float f,float g,Material m,bool solid=true,bool facade=false){
        if(e>a&&f>b&&g>c){Part p{};p.id=++id;p.bounds={{a,b,c},{e,f,g}};p.material=m;p.solid=solid;p.facade=facade;s.parts.push_back(p);}
    };
    const bool garage=r.style==Style::Garage||r.style==Style::Industrial;
    const bool shop=r.style==Style::Shop,house=r.style==Style::House;
    const bool hall=r.style==Style::Hall;
    const bool station=r.style==Style::Station;
    // For a gas station the same full footprint contains a rear shop, a
    // column-supported canopy and pump islands; there is no fake box over it.
    if(station){
        const float split=z*.58f,roof=top-.24f,store=std::min(3.1f,roof);
        box(0,0,0,w,.18f,z,Material::Concrete);
        box(0,.18f,split,w,store,split+t,r.facade,true,true);
        box(0,.18f,z-t,w,store,z,r.facade,true,true);
        for(float x:{0.f,w-t})box(x,.18f,split,x+t,store,z,r.facade,true,true);
        box(0,store,split,w,store+.20f,z,Material::Concrete);
        // Door in rear-shop front: split wall rather than overlap a solid.
        s.parts.erase(s.parts.begin()+1);
        float mid=w*.5f;
        box(0,.18f,split,mid-.75f,store,split+t,r.facade,true,true);
        box(mid+.75f,.18f,split,w,store,split+t,r.facade,true,true);
        box(mid-.75f,2.25f,split,mid+.75f,store,split+t,r.facade,true,true);
        for(float x:{w*.20f,w*.80f}){
            box(x-.18f,.18f,z*.14f,x+.18f,roof,z*.14f+.36f,Material::Metal);
            box(x-.55f,.18f,z*.32f,x+.55f,.27f,z*.32f+1.6f,Material::Concrete);
            box(x-.26f,.27f,z*.32f+.30f,x+.26f,1.60f,z*.32f+1.30f,Material::Metal);
            box(x-.19f,1.02f,z*.32f+.28f,x+.19f,1.42f,z*.32f+.31f,Material::Glass,false);
        }
        box(0,roof,0,w,top,split,Material::Metal,true,true);
        return s;
    }
    // Floor slab with an accessible switchback stairwell opening above RDC.
    const float stairX=std::min(w-2.8f,std::max(.8f,w*.15f));
    const float stairZ=z-5.4f,stairW=2.40f,stairL=4.65f;
    if(level==0)box(0,y-.12f,0,w,y+.18f,z,Material::Concrete);
    else{
        box(0,y-d.slab,0,stairX,y,z,Material::Concrete);
        box(stairX+stairW,y-d.slab,0,w,y,z,Material::Concrete);
        box(stairX,y-d.slab,0,stairX+stairW,y,stairZ,Material::Concrete);
        box(stairX,y-d.slab,stairZ+stairL,stairX+stairW,y,z,Material::Concrete);
    }
    const float bottom=y+(level==0?.18f:0.f),ceiling=top-.24f;
    const float sill=bottom+(shop?.40f:garage?2.45f:house?.95f:.80f);
    const float lintel=std::min(ceiling-.12f,bottom+(garage?3.55f:hall?3.00f:2.45f));
    auto facade=[&](bool side,bool rear,float length){
        auto panel=[&](float l,float h,float lo,float hi,Material m,bool solid=true){
            if(side)box(rear?w-t:0.f,lo,l,rear?w:t,hi,h,m,solid,true);
            else box(l,lo,rear?z-t:0.f,h,hi,rear?z:t,m,solid,true);
        };
        const int bays=std::max(1,int(std::round(length/(garage?4.5f:shop?3.5f:house?2.6f:3.2f))));
        const float pitch=length/bays;
        for(int i=0;i<bays;++i){
            float a=i*pitch,b=(i+1)*pitch;
            const bool entry=level==0&&!side&&!rear&&(garage||i==bays/2||(r.style==Style::Apartment&&bays>3&&i==bays/4));
            const float frame=std::min(.36f,pitch*.20f);
            panel(a,a+frame,bottom,ceiling,r.facade);
            panel(b-frame,b,bottom,ceiling,r.facade);
            if(entry){
                const float doorTop=std::min(ceiling, bottom+(garage?3.8f:2.25f));
                panel(a+frame,b-frame,doorTop,ceiling,r.facade);
                // Garage entry is a genuine opening, designed for vehicles.
            }else{
                panel(a+frame,b-frame,bottom,sill,r.facade);
                panel(a+frame,b-frame,lintel,ceiling,r.facade);
                const float middle=(a+b)*.5f;
                panel(middle-.035f,middle+.035f,sill,lintel,Material::Metal);
                panel(a+frame,middle-.035f,sill,lintel,Material::Glass,true);
                panel(middle+.035f,b-frame,sill,lintel,Material::Glass,true);
            }
            panel(a,b,ceiling,top,Material::Concrete);
        }
    };
    facade(false,false,w);facade(false,true,w);
    facade(true,false,z);facade(true,true,z);
    // Different occupational styles have real structures rather than just
    // different names: storefront soffit, public entry frame, industrial
    // loading protection and apartment window ledges (all within envelope).
    if(level==0&&(shop||garage||r.style==Style::Civic)){
        const float awning=shop?1.05f:garage?.65f:.85f;
        const float entryTop=std::min(ceiling-.14f,bottom+(garage?3.90f:2.35f));
        box(w*.12f,entryTop,t,w*.88f,entryTop+.14f,t+awning,Material::Metal);
    }
    if(r.style==Style::Apartment&&level>0){
        for(float x=w*.16f;x<w-.9f;x+=std::max(2.6f,w/6.f))
            box(x,bottom+.13f,t,std::min(x+1.35f,w-t),bottom+.28f,t+.32f,Material::Concrete);
    }
    // Rear service corridor or separate rooms, with open internal doorways.
    if(!garage&&!hall&&z>7.f){
        const float partition=z*.51f,opening=w*.5f;
        box(t,bottom,partition,opening-.65f,ceiling,partition+.11f,Material::Wall);
        box(opening+.65f,bottom,partition,w-t,ceiling,partition+.11f,Material::Wall);
        box(opening-.65f,bottom+2.20f,partition,opening+.65f,ceiling,partition+.11f,Material::Wall);
    }
    // Physical luminaire boxes share the native analytical light recipe.
    // Wide open rooms receive a row rather than one giant fixture.
    const unsigned lights=unsigned(std::max(1,int(std::ceil(w/14.f))));
    for(unsigned n=0;n<lights;++n){
        const float x=w*(n+.5f)/lights,cz=z*.32f;
        const float ly=ceiling-.10f;
        box(x-.55f,ly,cz-.18f,x+.55f,ly+.08f,cz+.18f,Material::Lamp,false);
        const auto host=s.parts.back().id;
        s.lights.push_back({host,{{w*n/lights,bottom,t},{w*(n+1)/lights,top,z*.51f}},
            {x,ly,cz},Material::Lamp,host});
    }
    if(level+1<d.floors){
        constexpr int steps=10;const float rise=(top-y)*.5f,run=.31f;
        for(int i=0;i<steps;++i){
            const float h=y+rise*(i+1)/steps;
            box(stairX,h-.16f,stairZ+i*run,stairX+1.15f,h,stairZ+(i+1)*run,Material::Concrete);
            const float upper=y+rise+rise*(i+1)/steps;
            box(stairX+1.25f,upper-.16f,stairZ+(steps-i-1)*run,stairX+stairW,upper,stairZ+(steps-i)*run,Material::Concrete);
        }
        box(stairX,y+rise-.18f,stairZ+steps*run,stairX+stairW,y+rise,stairZ+stairL,Material::Concrete);
    }else{
        // Flat roof with parapet; its highest surface is exactly the stated H.
        box(0,top-.38f,0,w,top-.18f,z,Material::Concrete);
        for(float x:{0.f,w-t})box(x,top-.18f,0,x+t,top,z,Material::Metal);
        for(float p:{0.f,z-t})box(0,top-.18f,p,w,top,p+t,Material::Metal);
    }
    return s;
}
} // namespace
