#include "Studio.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>
namespace fairlady::studio {
float Control::Pos()const{return std::clamp((*value-low)/(high-low),0.f,1.f);}
void Control::Set(float n){*value=std::lerp(low,high,std::clamp(n,0.f,1.f));}
std::vector<Control> Controls(Spec& s,int page){
    std::vector<Control> v;
    switch(page){
    case 0:
        v.push_back({"bore",L"Alésage",L"mm",L"Surface du piston",&s.bore,70.0f,145.0f});
        v.push_back({"stroke",L"Course",L"mm",L"Cylindrée par événement",&s.stroke,55.0f,170.0f});
        v.push_back({"compression",L"Compression",L":1",L"Énergie du choc",&s.compression,6.0f,24.0f});
        v.push_back({"idle",L"Ralenti",L"tr/min",L"Consigne sans accélérateur",&s.idle,450.0f,1100.0f});
        v.push_back({"limit",L"Régulation",L"tr/min",L"Seuil moteur sous charge",&s.limit,1800.0f,8500.0f});
        v.push_back({"flywheel",L"Inertie",L"kg·m²",L"Montée et retombée du régime",&s.flywheel,0.1f,3.0f});
        v.push_back({"burn",L"Combustion",L"°",L"Largeur du coup de pression",&s.burn,8.0f,110.0f});
        v.push_back({"spread",L"Dispersion",L"×",L"Écart entre cylindres et cycles",&s.spread,0.0f,0.21f});
        v.push_back({"blockHz",L"Mode bloc",L"Hz",L"Résonance du carter",&s.blockHz,55.0f,420.0f});
        v.push_back({"loss",L"Amortissement",L"×",L"Extinction du carter",&s.loss,0.1f,0.7f});
        break;
    case 1:
        v.push_back({"tube[0]",L"Primaire 1",L"m",L"Trajet soupape → collecteur",&s.tube[0],0.1f,2.4f});
        v.push_back({"tube[1]",L"Primaire 2",L"m",L"Trajet soupape → collecteur",&s.tube[1],0.1f,2.4f});
        v.push_back({"tube[2]",L"Primaire 3",L"m",L"Trajet soupape → collecteur",&s.tube[2],0.1f,2.4f});
        v.push_back({"tube[3]",L"Primaire 4",L"m",L"Trajet soupape → collecteur",&s.tube[3],0.1f,2.4f});
        if(s.diesel)v.push_back({"tube[4]",L"Primaire 5",L"m",L"Trajet soupape → collecteur",&s.tube[4],0.1f,2.4f});
        if(s.diesel)v.push_back({"tube[5]",L"Primaire 6",L"m",L"Trajet soupape → collecteur",&s.tube[5],0.1f,2.4f});
        v.push_back({"valve",L"Ouverture",L"°",L"Soupape après combustion",&s.valve,85.0f,170.0f});
        v.push_back({"diameter",L"Diamètre",L"mm",L"Réflexion à la jonction",&s.diameter,25.0f,95.0f});
        v.push_back({"collector",L"Collecteur",L"L",L"Résonance avant turbine",&s.collector,0.5f,15.0f});
        v.push_back({"turbine",L"Turbine",L"×",L"Perte des aigus à la turbine",&s.turbine,0.0f,1.0f});
        break;
    case 7:
        if(s.diesel){
            v.push_back({"torsion",L"Flexion longitudinale",L"×",L"Réponse opposée des extrémités",&s.torsion,0,1});
            v.push_back({"branches",L"Deux groupes de trois",L"×",L"Écart des trajets vers la turbine",&s.branches,0,1});
            v.push_back({"lash",L"Claquements",L"×",L"Chocs transmis par la culasse",&s.lash,0,1});
            v.push_back({"rack",L"Pompe d’injection",L"×",L"Dispersion de l’attaque sous charge",&s.rack,0,1});
        }
        break;
    case 2:
        v.push_back({"inlet",L"Conduit",L"m",L"Retard de l’aspiration",&s.inlet,0.1f,1.5f});
        v.push_back({"mouth",L"Entrée",L"mm",L"Col du résonateur",&s.mouth,30.0f,130.0f});
        v.push_back({"plenum",L"Plénum",L"L",L"Fréquence de l’admission",&s.plenum,0.8f,20.0f});
        v.push_back({"boost",L"Pression",L"bar",L"Charge disponible",&s.boost,0.0f,1.6f});
        v.push_back({"spool",L"Inertie turbo",L"s",L"Réponse en reprise",&s.spool,0.05f,1.6f});
        v.push_back({"down",L"Descente",L"m",L"Onde vers le silencieux",&s.down,0.2f,3.0f});
        v.push_back({"can",L"Silencieux",L"m",L"Retour dans la chambre",&s.can,0.1f,1.4f});
        v.push_back({"absorb",L"Absorption",L"×",L"Atténuation et réflexions",&s.absorb,0.0f,1.0f});
        v.push_back({"pipe",L"Sortie",L"m",L"Trajet jusqu’à l’air libre",&s.pipe,0.15f,5.0f});
        v.push_back({"boreOut",L"Diamètre final",L"mm",L"Rayonnement de sortie",&s.boreOut,30.0f,140.0f});
        break;
    case 3:
        v.push_back({"ratios[0]",L"Première",L":1",L"Démarrage",&s.ratios[0],2.5f,5.5f});
        v.push_back({"ratios[1]",L"Deuxième",L":1",L"Reprise",&s.ratios[1],1.6f,3.0f});
        v.push_back({"ratios[2]",L"Troisième",L":1",L"Charge sur la route",&s.ratios[2],1.1f,1.8f});
        v.push_back({"ratios[3]",L"Quatrième",L":1",L"Régime de croisière",&s.ratios[3],0.8f,1.1f});
        if(!s.automatic)v.push_back({"ratios[4]",L"Cinquième",L":1",L"Surmultipliée",&s.ratios[4],0.5f,0.9f});
        v.push_back({"axle",L"Pont",L":1",L"Démultiplication finale",&s.axle,2.0f,6.5f});
        v.push_back({"shift",L"Passage",L"s",L"Transfert de couple",&s.shift,0.1f,1.0f});
        v.push_back({"mass",L"Masse",L"kg",L"Accélération et charge au sol",&s.mass,850.0f,14000.0f});
        v.push_back({"drag",L"Surface CdA",L"m²",L"Résistance de l’air",&s.drag,0.35f,9.0f});
        if(s.automatic)v.push_back({"stall",L"Facteur K",L"K",L"Capacité du convertisseur",&s.stall,50.0f,220.0f});
        break;
    case 4:
        v.push_back({"radius",L"Rayon",L"m",L"Rayon sous charge",&s.radius,0.22f,0.7f});
        v.push_back({"width",L"Largeur",L"mm",L"Empreinte par pneu",&s.width,135.0f,440.0f});
        v.push_back({"pressure",L"Pression",L"kPa",L"Longueur de contact",&s.pressure,140.0f,1000.0f});
        v.push_back({"blocks",L"Pavés",L"/tour",L"Fréquence de passage",&s.blocks,20.0f,115.0f});
        v.push_back({"pattern",L"Pas variable",L"×",L"Étale la raie de roulement",&s.pattern,0.0f,0.45f});
        v.push_back({"loadFront",L"Avant",L"×",L"Fraction du poids à l’avant",&s.loadFront,0.3f,0.75f});
        v.push_back({"rough",L"Rugosité",L"×",L"Texture de la surface",&s.rough,0.0f,1.0f});
        v.push_back({"rubber",L"Gomme",L"×",L"Amortissement des aigus",&s.rubber,0.0f,1.0f});
        v.push_back({"contact",L"Contact",L"×",L"Roulement et adhérence",&s.contact,0.0f,1.0f});
        v.push_back({"rolling",L"Résistance",L"Crr",L"Charge de roulement",&s.rolling,0.004f,0.05f});
        break;
    case 5:
        v.push_back({"glazing",L"Vitrage",L"×",L"Filtrage des aigus extérieurs",&s.glazing,0.0f,1.0f});
        v.push_back({"seal",L"Isolation",L"×",L"Transmission dans la cabine",&s.seal,0.0f,1.0f});
        v.push_back({"bodyHz",L"Caisse",L"Hz",L"Résonance des panneaux",&s.bodyHz,40.0f,220.0f});
        v.push_back({"mount",L"Supports",L"Hz",L"Vibration du berceau",&s.mount,15.0f,95.0f});
        v.push_back({"coupling",L"Liaison",L"×",L"Vibration au siège",&s.coupling,0.0f,1.0f});
        v.push_back({"aperture",L"Ouverture",L"×",L"Fuite des vitrages",&s.aperture,0.0f,1.0f});
        v.push_back({"wind",L"Vent",L"×",L"Pression dynamique",&s.wind,0.0f,1.0f});
        v.push_back({"seat",L"Siège",L"×",L"Décalage latéral d’écoute",&s.seat,-1.0f,1.0f});
        v.push_back({"impact",L"Choc boîte",L"×",L"Transmission de l’à-coup",&s.impact,0.0f,1.0f});
        v.push_back({"master",L"Master",L"dB",L"Niveau avant limiteur",&s.master,-24.0f,12.0f});
        break;
    case 6:
        for(int i=0;i<10;i++){
            static constexpr const char* keys[]={"nm0","nm1","nm2","nm3","nm4","nm5","nm6","nm7","nm8","nm9"};
            v.push_back({keys[i],L"Couple",L"Nm",L"Enveloppe nette à pleine charge",&s.torque[i],0,1200});
        }
        break;
    }
    return v;
}
// Text interchange supports partial builds. The base determines architecture,
// fuel, transmission, wheel layout and the initial acoustic calibration.
bool Save(const std::filesystem::path& path,const Spec& s){
    std::error_code ec;
    if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return false;
    auto tmp=path;tmp+=".tmp";
    std::ofstream out(tmp);out.imbue(std::locale::classic());
    out<<std::setprecision(9)<<"FairladyRig 2 "<<(s.diesel?"Ford66":"WRX02")<<"\n";
    Spec copy=s;
    for(int i=0;i<8;i++)for(auto k:Controls(copy,i))out<<k.key<<' '<<*k.value<<"\n";
    out<<"rpm";
    for(auto n:s.rpm)out<<' '<<n;
    out<<"\norder";
    for(int i=0;i<s.Count();i++)out<<' '<<s.order[i];
    out<<"\ntap "<<s.tap<<"\nlisten "<<s.ground<<' '<<s.outside<<' '<<s.colour<<' '<<s.equal<<"\n";
    for(int i=0;i<tracks;i++){
        const auto& t=s.strips[i];
        out<<"bus"<<i<<' '<<t.gain<<' '<<t.pan<<' '<<t.hp<<' '<<t.lp<<' '<<t.route<<' '<<t.mute<<' '<<t.solo<<"\n";
    }
    out.close();if(!out)return false;
    if(std::filesystem::exists(path,ec)){
        auto backup=path;backup+=".bak";
        std::filesystem::copy_file(path,backup,std::filesystem::copy_options::overwrite_existing,ec);
        if(ec)return false;
    }
    std::filesystem::rename(tmp,path,ec);
    return !ec;
}
bool Load(const std::filesystem::path& path,Spec& dest,std::wstring& error){
    std::ifstream in(path);in.imbue(std::locale::classic());
    std::string name,model,line;
    int version=0;
    error=L"Fiche absente ou format inconnu";
    if(!(in>>name>>version>>model)||name!="FairladyRig"||(version!=1&&version!=2)||(model!="Ford66"&&model!="WRX02"))return false;
    Spec s=Factory(model=="Ford66");
    if(version==1&&s.diesel){
        s.master=-6;s.torsion=s.branches=s.lash=s.rack=0;
    }
    std::set<std::string> seen;
    int number=0;
    while(std::getline(in,line)){
        number++;
        std::istringstream row(line.substr(0,line.find('#')));row.imbue(std::locale::classic());
        if(!(row>>name))continue;
        error=L"Fiche invalide · ligne "+std::to_wstring(number);
        if(number==1||!seen.insert(name).second)return false;
        if(name=="order"){
            bool used[7]{};
            for(int i=0;i<s.Count();i++){
                auto& id=s.order[i];
                if(!(row>>id)||id<1||id>s.Count()||used[id])return false;
                used[id]=true;
            }
        }else if(name=="rpm"){
            float last=0;
            for(auto& n:s.rpm){
                if(!(row>>n)||!(n>last&&n<=12500))return false;
                last=n;
            }
        }else if(name=="tap"){
            if(!(row>>s.tap)||s.tap<0||s.tap>3)return false;
        }else if(name=="listen"){
            if(!(row>>s.ground>>s.outside>>s.colour>>s.equal)||s.ground<0||s.ground>2)return false;
        }else if(name.size()==4&&name.substr(0,3)=="bus"&&name[3]>='0'&&name[3]<'0'+tracks){
            auto& t=s.strips[name[3]-'0'];
            if(!(row>>t.gain>>t.pan>>t.hp>>t.lp>>t.route>>t.mute>>t.solo)||
               !(t.gain>=-60&&t.gain<=12&&std::abs(t.pan)<=1&&t.hp>=15&&t.hp<=500&&t.lp>=600&&t.lp<=20000&&t.route>=0&&t.route<=Direct))return false;
        }else{
            bool found=false;
            for(int i=0;i<8&&!found;i++)for(auto k:Controls(s,i))if(name==k.key){
                if(!(row>>*k.value)||!(*k.value>=k.low&&*k.value<=k.high))return false;
                found=true;break;
            }
            if(!found)return false;
        }
        std::string spare;if(row>>spare)return false;
    }
    if(in.bad())return false;
    error.clear();dest=s;return true;
}
}
