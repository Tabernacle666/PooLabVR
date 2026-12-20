#include "Rack.h"
#include "Workshop.h"
#include <fstream>
#include <iomanip>
#include <locale>
#include <limits>
#include <type_traits>
#include <set>

namespace fairlady {
float Parameter::Value()const{return std::visit([](auto p){return float(*p);},target);}
float Parameter::Position()const{return std::clamp((Value()-low)/(high-low),0.f,1.f);}
bool Parameter::Assign(float v){
    if(!(v>=low&&v<=high)||(target.index()!=0&&v!=std::round(v)))return false;
    std::visit([v](auto p){*p=static_cast<std::remove_reference_t<decltype(*p)>>(v);},target);
    return true;
}
void Parameter::Move(float fraction){
    float v=std::lerp(low,high,std::clamp(fraction,0.f,1.f));
    Assign(target.index()==0?v:std::round(v));
}
Patch Patch::Factory(VehiclePreset preset){
    Patch x;x.id=preset;
    auto& p=x.sound;
    BuildFactoryPreset(preset,x.drive,p);
    if(GranTurismo(preset)){
        if(preset==VehiclePreset::GTDevil){
            p.engine.firingOrder=devil::crossPlane;
            p.engine.blockModalFrequencyHz=148;
            p.engine.blockDampingRatio=.23f;
        }else{
            p.engine.firingOrder={1,5,3,7,4,8,2,6,9,10,11,12};
            p.engine.cylinderBank={0,0,0,0,1,1,1,1};
        }
    }else if(Oasis(preset))x.native.engine=OASIS::VehicleLab::EngineProfile(Entry(preset).model);
    return x;
}
void Patch::Resize(int n){
    if(Devil(id))ResizeEngine(sound,drive,n);
}
int Patch::Cylinder(int slot)const{
    return Oasis(id)&&!GranTurismo(id)?int(native.engine.engine.firingOrder[slot]):sound.engine.firingOrder[slot];
}
void Patch::SwapSlot(int slot){
    int next=(slot+1)%drive.cylinderCount;
    if(Oasis(id)&&!GranTurismo(id))std::swap(native.engine.engine.firingOrder[slot],native.engine.engine.firingOrder[next]);
    else std::swap(sound.engine.firingOrder[slot],sound.engine.firingOrder[next]);
}
void Patch::Apply(PowertrainSimulation& sim)const{
    sim.Config()=drive;
    if(!Oasis(id))sim.Config().engineDisplacementL=sound.engine.displacementL;
    if(Oasis(id)&&!GranTurismo(id)){
        sim.Config().engineDisplacementL=native.engine.engine.displacementL;
    }
}
std::vector<std::pair<int,std::wstring>> Patch::Sources()const{
    if(Devil(id)&&sound.isolated)return {{0,L"Bloc"}};
    if(Oasis(id)&&!GranTurismo(id)){
        std::vector<std::pair<int,std::wstring>> s={{0,L"Bloc"},{1,L"Admission"},{2,L"Sortie"},{3,L"Soupapes"}};
        if(native.engine.diesel||native.engine.auxiliary||native.engine.waterJet||
           id==VehiclePreset::FourTrax||id==VehiclePreset::Civic||id==VehiclePreset::Japan)
            s.emplace_back(4,native.engine.waterJet?L"Jet":native.engine.auxiliary?L"Souffleur":native.engine.diesel?L"Pompe / turbo":L"Rapports");
        return s;
    }
    if(GranTurismo(id))return {{0,L"Bloc"},{1,L"Admission"},{2,L"Sortie"},{3,L"Turbo"},{4,L"Boîte"},{5,L"Pneus"},{6,L"Vent"},{7,L"Caisse"}};
    std::vector<std::pair<int,std::wstring>> s={{0,L"Bloc"},{1,L"Admission"},{2,L"Sortie"}};
    if(drive.turboEnabled&&July(id))s.emplace_back(3,L"Carter turbo");
    s.emplace_back(4,L"Convertisseur");s.emplace_back(5,L"Boîte");
    return s;
}
Patch Patch::Solo(int source)const{
    auto x=*this;
    if(source<0)return x;
    if(Oasis(id)&&!GranTurismo(id)){
        auto& o=x.native.engine;
        if(source!=0)o.blockGain=0;
        if(source!=1)o.intakeGain=0;
        if(source!=2)o.exhaustGain=0;
        if(source!=3)x.native.mechanical=0;
        if(source!=4)x.native.accessory=0;
    }else{
        x.sound.busEnabled.fill(false);
        if(source<7)x.sound.busEnabled[source]=true;
        if(source!=7)x.native.body=0;
    }
    return x;
}
void Patch::Start(PowertrainSimulation& sim)const{
    Apply(sim);sim.Reset();
    sim.SetInstalled(ModuleType::Engine,true);
    sim.SetInstalled(ModuleType::TransferCase,drive.transferCaseRequired);
    sim.StartEngine();
}

std::vector<Module> Patch::Modules(bool all){
    std::vector<Module> modules;
    auto page=[&](std::wstring name){modules.push_back({name,{}});};
    auto knob=[&](std::string key,std::wstring label,auto& x,float lo,float hi){
        modules.back().knobs.push_back({key,label,&x,lo,hi});
    };
    auto many=[&](std::string key,std::wstring label,auto& array,int n,float lo,float hi){
        for(int i=0;i<n;i++)knob(key+std::to_string(i),label+L" "+std::to_wstring(i+1),array[i],lo,hi);
    };
    auto& c=drive;auto& p=sound;auto& e=p.engine;
    const bool gt=GranTurismo(id),mono=Oasis(id)&&!gt,split=Devil(id)||id==VehiclePreset::GTDevil;
    const bool turbo=c.turboEnabled||(all&&Devil(id));
    const bool isolated=Devil(id)&&p.isolated&&!all;
    int n=c.cylinderCount;
    const auto hardware=Workshop(p,c);
    auto pipe=[&](int i){
        const auto& a=hardware[i];
        knob("pipe"+std::to_string(i),a.label+std::wstring(L" ")+a.unit,*a.value,a.low,i==4?750.f:a.high);
    };
#define K(x,text,a,b) knob(#x,L##text,x,a,b)
    page(L"Bloc");
    if(mono){
        auto& o=native.engine;auto& m=o.engine;
        K(m.displacementL,"Cylindrée · L",.05f,10);
        K(m.boreM,"Alésage · m",.03f,.16f);
        K(m.blockFrequencyHz,"Mode · Hz",40,1500);
        K(m.blockDamping,"Amortissement",.01f,.9f);
        K(m.blockMassKg,"Masse · kg",5,1200);
        K(o.idleCharge,"Charge au ralenti",0,.5f);
        K(m.combustionDegrees,"Combustion · °",6,150);
        K(m.harmonicCount,"Harmoniques",1,96);
        K(m.exhaustOpenAfterFire,"Échappement · °",30,220);
        K(m.intakeOpenBeforeFire,"Admission · °",30,540);
        if(n>1){
            page(L"Cylindres");
            many("angle",L"Avance °",m.ignitionTrimDegrees,n,-90,90);
            many("tube",L"Correction m",m.exhaustRunnerTrimM,n,-.5f,1.5f);
        }
        page(L"Admission");
        K(o.intake.runnerLengthM,"Conduit · m",.03f,2);
        K(o.intake.runnerDiameterM,"Diamètre · m",.01f,.18f);
        K(o.intake.volumeM3,"Plénum · m³",.00005f,.04f);
        K(o.intake.neckLengthM,"Col · m",.01f,1);
        K(o.intake.outletDiameterM,"Bouche · m",.01f,.22f);
        K(o.intake.wallLoss,"Pertes · Np/m",0,3);
        page(L"Collecteur");
        K(o.exhaust.runnerLengthM,"Primaire · m",.03f,2.5f);
        K(o.exhaust.runnerDiameterM,"Diamètre · m",.01f,.18f);
        K(o.exhaust.volumeM3,"Volume · m³",.00005f,.04f);
        K(o.exhaust.neckLengthM,"Col · m",.01f,1);
        K(o.exhaust.outletDiameterM,"Sortie · m",.01f,.22f);
        K(o.exhaust.wallLoss,"Pertes · Np/m",0,3);
        K(o.exhaustTemperatureK,"Gaz · K",300,1300);
        page(L"Silencieux");
        K(o.downpipeM,"Descente · m",.01f,8);
        K(o.downpipeDiameterM,"Entrée · m",.01f,.2f);
        K(o.firstChamber.lengthM,"Chambre 1 · m",.02f,2);
        K(o.firstChamber.diameterM,"Diamètre 1 · m",.02f,.6f);
        K(o.firstChamber.absorption,"Absorption 1",0,1);
        K(o.interconnectM,"Raccord · m",.01f,3);
        K(o.interconnectDiameterM,"Passage · m",.01f,.22f);
        K(o.secondChamber.lengthM,"Chambre 2 · m",.02f,2);
        K(o.secondChamber.diameterM,"Diamètre 2 · m",.02f,.6f);
        K(o.secondChamber.absorption,"Absorption 2",0,1);
        K(o.tailpipeM,"Sortie · m",.01f,8);
        K(o.tailpipeDiameterM,"Embout · m",.01f,.2f);
        if(o.auxiliary){
            page(L"Souffleur");
            K(native.fan,"Réduction rotor",1,12);
            K(native.tool,"Charge de neige",0,1);
            K(native.swivel,"Rotation chute",-1,1);
            K(native.deflector,"Déflecteur",-1,1);
            K(native.hoist,"Levage",-1,1);
        }
        if(o.waterJet){page(L"Turbine à eau");K(native.jet,"Eau à la pompe",0,1);}
        if(o.diesel){page(L"Pompe");K(native.tool,"Charge mécanique",0,1);}
    }else{
        if(!gt){
            for(int i:{0,1,2,3,4,5,6,7,39})pipe(i);
            K(e.combustionEfficiency,"Rendement",.05f,.7f);
            K(e.pressureConversionEfficiency,"Conversion",.05f,.8f);
            if(Devil(id))K(p.isolated,"Bloc seul · 0/1",0,1);
            if(e.waveform==CylinderWaveform::HarmonicBank){
                page(L"Harmoniques");
                K(e.harmonicCount,"Nombre actif",1,24);
                int count=all?24:e.harmonicCount;
                many("amp",L"Amplitude",e.harmonicAmplitude,count,-2,2);
                many("phase",L"Phase °",e.harmonicPhaseDegrees,count,-180,180);
            }else{
                K(e.combustionDurationDegrees,"Combustion · °",8,160);
                K(e.harmonicCount,"Harmoniques",1,24);
            }
        }else{pipe(2);pipe(3);}
        page(L"Cylindres");
        many("angle",L"Avance °",e.ignitionPhaseTrimDegrees,n,-90,90);
        many("bank",L"Banc 0/1",e.cylinderBank,n,0,1);
        if(split&&!isolated)many("trim",L"Primaire ± m",p.pipes.trim,n,-.45f,.8f);
        if(!isolated){
            page(L"Admission");
            pipe(10);pipe(11);
            if(!gt){
                pipe(9);
                K(p.intake.runnerDiameterM,"Conduit · m",.01f,.16f);
                K(p.intake.plenumNeckLengthM,"Col · m",.01f,.5f);
                K(p.intake.mouthDiameterM,"Entrée · m",.02f,.2f);
                K(p.intake.wallLossNepersPerM,"Pertes · Np/m",0,3);
                K(p.intake.radiationEfficiency,"Rayonnement",0,.5f);
            }
            page(L"Collecteur");
            pipe(8);pipe(12);pipe(13);
            auto& a=p.exhaust;
            K(a.manifoldVolumeM3,"Volume · m³",.0001f,.03f);
            if(!gt){
                K(a.runnerDiameterM,"Diamètre · m",.01f,.2f);
                K(a.manifoldOutletDiameterM,"Sortie · m",.01f,.2f);
                K(a.manifoldNeckLengthM,"Col · m",.01f,.5f);
                if(turbo)pipe(14);
                page(L"Silencieux");
                K(a.downpipeDiameterM,"Entrée · m",.01f,.2f);
                K(a.chamber1LengthM,"Chambre 1 · m",.03f,2);
                K(a.chamber1DiameterM,"Diamètre 1 · m",.02f,.6f);
                K(a.chamber1Absorption,"Absorption 1",0,.98f);
                K(a.interconnectLengthM,"Raccord · m",.01f,2);
                K(a.interconnectDiameterM,"Passage · m",.01f,.22f);
                K(a.chamber2LengthM,"Chambre 2 · m",.03f,2);
                K(a.chamber2DiameterM,"Diamètre 2 · m",.02f,.6f);
                K(a.chamber2Absorption,"Absorption 2",0,.98f);
                K(a.tailpipeDiameterM,"Embout · m",.01f,.22f);
                K(a.tailpipeRadiationEfficiency,"Rayonnement",0,.6f);
            }
            K(a.downpipeLengthM,"Descente · m",.05f,3);
            K(a.tailpipeLengthM,"Sortie · m",.05f,3);
            if(split){
                page(L"Deux lignes");
                for(int i=15;i<=31;i++)if(i!=19||!gt)pipe(i);
                if(!gt)for(int i=32;i<=35;i++)pipe(i);
            }
            if(turbo){
                page(L"Turbo");
                auto& t=p.turbo;
                if(!July(id)){
                    K(t.ductModalFrequencyHz,"Conduit · Hz",300,8000);
                    if(!gt){
                        K(t.ductDampingRatio,"Amortissement",.03f,1);
                        K(t.ductRadiationEfficiency,"Rayonnement",0,.3f);
                        K(t.inletDuctLengthM,"Aspiration · m",.05f,2);
                        K(t.chargePipeLengthM,"Pression · m",.05f,2);
                        K(t.intercoolerVolumeM3,"Échangeur · m³",.0005f,.02f);
                        K(t.intercoolerLoss,"Pertes",0,.96f);
                        K(t.inducerTurbulenceEfficiency,"Turbulence",0,.3f);
                        K(t.bladeLoadingEfficiency,"Pales",0,.1f);
                        K(t.tipLeakageEfficiency,"Fuite",0,.2f);
                        K(t.surgePulsationEfficiency,"Pompage",0,.4f);
                    }
                }
                if(!gt){
                    K(t.compressorBladeCount,"Aubes compresseur",1,30);
                    K(t.turbineBladeCount,"Aubes turbine",1,30);
                    if(July(id)){
                    K(t.housingModalFrequencyHz,"Carter · Hz",100,9500);
                    K(t.housingDampingRatio,"Amort. carter",.01f,.95f);
                    K(t.housingRadiationEfficiency,"Niveau carter",0,.3f);
                    }
                }
            }
        }
        if(gt){
            page(L"Habitacle");
            K(native.outside,"Extérieur · 0/1",0,1);
            K(native.yaw,"Tête · °",-180,180);
            K(native.cabin,"Isolation · 0 à 3",0,3);
            K(native.opening,"Ouverture · 0 à 3",0,3);
            K(native.grip,"Contact pneus",0,1);
            K(native.pavement,"Asphalte",0,1);
        }
    }
    page(L"Alimentation");
    if(Devil(id))K(c.turboEnabled,"Turbo installé",0,1);
    if(!Oasis(id)&&!c.julyPowertrain)K(c.intakeManifoldVolumeM3,"Volume moteur · m³",.0005f,.04f);
    K(c.maximumFuelFlowGps,"Débit max · g/s",1,150);
    K(c.volumetricEfficiency,"Remplissage",.35f,1.25f);
    if(turbo){
        K(c.wastegateTargetBoostBar,"Pression · bar",0,1.6f);
        K(c.turboMaximumRpm,"Régime turbo",10000,260000);
    }
    if(c.fuelMetering==FuelMeteringType::MechanicalDieselInjection){
        K(c.dieselIdleFuelGps,"Ralenti · g/s",.01f,4);
        K(c.dieselFullLoadAfr,"AFR charge",12,40);
        K(c.dieselInjectionPumpResponseHz,"Pompe · Hz",1,35);
    }else if(c.fuelMetering==FuelMeteringType::Carburetor){
        K(c.carbPrimaryBoreDiameterM,"Corps 1 · m",.01f,.12f);
        K(c.carbSecondaryBoreDiameterM,"Corps 2 · m",.01f,.12f);
        K(c.carbSecondaryStartPedal,"Ouverture 2",.05f,.95f);
        K(c.carbPowerAfr,"AFR puissance",9,18);
        K(c.acceleratorPumpCapacityCc,"Pompe · cm³",0,4);
    }else if(!c.julyPowertrain){
        K(c.throttleBoreDiameterM,"Papillon · m",.01f,.16f);
        K(c.efiFullLoadAfr,"AFR charge",9,18);
        K(c.injectorResponseHz,"Injecteurs · Hz",1,80);
    }
    page(L"Banc");
    K(c.idleRpm,"Ralenti · tr/min",400,2250);
    K(c.redlineRpm,"Limite · tr/min",2300,13000);
    K(c.peakTorqueNm,"Couple · Nm",5,1400);
    K(c.torquePeakRpmFraction,"Sommet / limite",.25f,.82f);
    K(c.engineInertiaKgM2,"Inertie · kg·m²",.02f,3);
    K(c.vehicleMassKg,"Masse · kg",100,18000);
    K(c.finalDrive,"Pont",1,20);
    K(c.tireRadiusM,"Rayon chargé · m",.12f,1);
    K(c.converterStallRpm,"Décrochage",800,5600);
    many("gear",L"Rapport",c.gearRatios,c.gearCount,.2f,6);
    many("low",L"Passage léger km/h",c.upshiftLowKmh,c.gearCount-1,1,300);
    many("high",L"Passage fort km/h",c.upshiftHighKmh,c.gearCount-1,1,440);
    if(!Oasis(id)&&!isolated){
        page(L"Boîte");
        K(p.converter.housingRadiationEfficiency,"Niveau convert.",0,.4f);
        K(p.converter.housingModalFrequencyHz,"Carter · Hz",70,5000);
        K(p.converter.pumpBladeCount,"Aubes pompe",5,70);
        K(p.converter.turbineBladeCount,"Aubes turbine",5,70);
        K(p.transmission.caseRadiationEfficiency,"Niveau boîte",0,.4f);
        K(p.transmission.caseModalFrequencyHz,"Boîte · Hz",100,6000);
        many("teeth",L"Dents",p.transmission.drivingToothCount,c.gearCount,8,80);
    }
    page(L"Console");
    K(p.masterTrimDb,"Master · dB",-40,20);
    if(mono){
        auto& o=native.engine;
        K(o.blockGain,"Bloc",0,10);
        K(o.intakeGain,"Admission",0,10);
        K(o.exhaustGain,"Sortie",0,120);
        K(native.mechanical,"Soupapes",0,3);
        if(Sources().size()==5)
            K(native.accessory,"Équipement / rapports",0,3);
    }else{
        if(split){pipe(36);pipe(37);}
        if(gt)K(native.body,"Caisse",0,3);
        const wchar_t* names[]={L"Bloc",L"Admission",L"Sortie",L"Turbo",gt?L"Boîte":L"Convertisseur",gt?L"Pneus":L"Boîte",L"Vent",L"Master"};
        for(int i=0;i<8;i++){
            if((i==6&&!gt)||(isolated&&i>0&&i!=7)||(i==3&&(!turbo||(!gt&&!July(id)))))continue;
            std::string key="bus"+std::to_string(i);
            if(i<7){
                knob(key+"on",std::wstring(names[i])+L" · 0/1",p.busEnabled[i],0,1);
                knob(key+"db",std::wstring(names[i])+L" · dB",p.busTrimDb[i],-60,20);
            }
        }
        if(!gt)for(int i=0;i<8;i++){
            if(i==6||(i==3&&(!turbo||(!gt&&!July(id))))||(isolated&&i>0&&i!=7))continue;
            if(!all&&i<7&&!p.busEnabled[i])continue;
            page(L"EQ · "+std::wstring(names[i]));
            auto& eq=i==7?p.masterMixer:p.busMixer[i];
            std::string key="eq"+std::to_string(i);
            knob(key+"hp",L"Passe-haut · Hz",eq.highPassHz,20,500);
            knob(key+"lp",L"Passe-bas · Hz",eq.lowPassHz,600,20000);
            knob(key+"tail",L"Queue",eq.tailDamping,0,1);
            for(int j=0;j<7;j++)knob(key+"band"+std::to_string(j),std::to_wstring(int(kMixerEqFrequenciesHz[j]))+L" Hz · dB",eq.eqGainDb[j],-18,18);
        }
    }
#undef K
    return modules;
}
}

namespace fairlady {
namespace {
std::string keyOf(VehiclePreset id){
    std::wstring key=Entry(id).key;
    return {key.begin(),key.end()};
}
}
bool Patch::Save(const std::filesystem::path& path){
    std::error_code ec;
    if(path.has_parent_path())std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return false;
    auto tmp=path;tmp+=".tmp";
    std::ofstream out(tmp);out.imbue(std::locale::classic());
    out<<std::setprecision(std::numeric_limits<float>::max_digits10);
    out<<"FairladyPatch 1 "<<keyOf(id)<<" "<<drive.cylinderCount<<"\norder";
    for(int i=0;i<drive.cylinderCount;i++)out<<" "<<Cylinder(i);
    out<<"\n";
    for(const auto& group:Modules(true))for(const auto& k:group.knobs)
        out<<k.key<<' '<<k.Value()<<'\n';
    out.close();if(!out)return false;
    Patch check;
    if(!Load(tmp,check))return false;
    if(std::filesystem::exists(path,ec)){
        auto bak=path;bak+=".bak";
        std::filesystem::copy_file(path,bak,std::filesystem::copy_options::overwrite_existing,ec);
        if(ec)return false;
    }
    std::filesystem::rename(tmp,path,ec);return !ec;
}
bool Patch::Load(const std::filesystem::path& path,Patch& dest){
    std::ifstream in(path);in.imbue(std::locale::classic());
    std::string token,name;
    int version,n;
    if(!(in>>token>>version>>name>>n)||token!="FairladyPatch"||version!=1||n<1||n>12)return false;
    auto found=std::find_if(std::begin(cards),std::end(cards),[&](auto preset){return keyOf(preset)==name;});
    if(found==std::end(cards))return false;
    Patch x=Factory(*found);
    if(n!=x.drive.cylinderCount)x.Resize(n);
    if(n!=x.drive.cylinderCount||!(in>>token)||token!="order")return false;
    std::set<int> used;
    for(int i=0;i<n;i++){
        int k;
        if(!(in>>k)||k<1||k>n||!used.insert(k).second)return false;
        if(Oasis(x.id)&&!GranTurismo(x.id))x.native.engine.engine.firingOrder[i]=unsigned(k);
        else x.sound.engine.firingOrder[i]=k;
    }
    auto modules=x.Modules(true);
    for(auto& group:modules)for(auto& k:group.knobs){
        float v;
        if(!(in>>token>>v)||token!=k.key||!k.Assign(v))return false;
    }
    if(in>>token||in.bad())return false;
    if(!Oasis(x.id))x.drive.engineDisplacementL=x.sound.engine.displacementL;
    dest=x;return true;
}
}
