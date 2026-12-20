#include "Loom.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <stdexcept>

namespace fairlady::wiring {
namespace {
constexpr const char* keys[]={"motor","fuel","inlet","turbo","header","line","branch","gearbox","axle","tyres","body","tool","desk"};
std::string key(int i){
    if(i<2)return i?"WRX02":"Ford66";
    const std::wstring s=Entry(cards[i-2]).key;
    return {s.begin(),s.end()};
}
bool one(std::string_view k,std::initializer_list<std::string_view> options){
    return std::find(options.begin(),options.end(),k)!=options.end();
}
int owner(const std::string& k,const std::wstring& page){
    if(k=="c.tireRadiusM"||k=="native.grip"||k=="native.pavement")return Wheels;
    if(k=="c.vehicleMassKg")return Body;
    if(k=="c.finalDrive")return Differential;
    if(k=="c.converterStallRpm"||k.starts_with("gear")||k.starts_with("high")||k.starts_with("low")||page==L"Boîte")return Box;
    if(k.starts_with("c.turbo")||k=="c.wastegateTargetBoostBar"||k=="pipe14"||page==L"Turbo")return Boost;
    if(k=="native.accessory"||page==L"Souffleur"||page==L"Turbine à eau"||page==L"Pompe")return Tool;
    if(page==L"Alimentation")return Metering;
    if(page==L"Admission"||k=="o.intakeGain")return Inlet;
    if(k=="a.downpipeLengthM"||k=="a.tailpipeLengthM")return Line;
    if(k.starts_with("trim")||k.starts_with("tube")||page==L"Collecteur")return Header;
    if(page==L"Deux lignes"||page==L"Silencieux"||k=="o.exhaustGain")return Line;
    if(page==L"Habitacle")return Body;
    if(k=="o.blockGain"||k=="native.mechanical")return Motor;
    if(page==L"Console"||page.starts_with(L"EQ")||k=="p.isolated")return Desk;
    return Motor;
}
int studioOwner(int i,std::string_view k){
    if(i==0||i==6)return Motor;
    if(i==7)return k=="branches"?Header:k=="rack"?Metering:Motor;
    if(i==1)return k=="turbine"?Boost:Header;
    if(i==2)return one(k,{"boost","spool"})?Boost:one(k,{"inlet","mouth","plenum"})?Inlet:Line;
    if(i==3)return k=="axle"?Differential:one(k,{"mass","drag"})?Body:Box;
    if(i==4)return Wheels;
    return k=="master"?Desk:Body;
}
}
const wchar_t* Name(int i){return i<0?L"Vide":i==0?L"Ford 6,6 R2":i==1?L"WRX 2002":Entry(cards[i-2]).name;}
Source Source::Stock(int i){
    if(i<0||i>=stocks)throw std::out_of_range("stock");
    Source s;
    if(i<2){s.design.kernel=Kernel::Studio;s.spec=studio::Factory(i==0);}
    else{s.patch=Patch::Factory(cards[i-2]);s.design=VoiceDesign::From(s.patch.id);}
    return s;
}
std::vector<Parameter> Source::Controls(int slot){
    if(slot==Branch)slot=Line;
    std::vector<Parameter> v;
    if(Studio()){
        for(int i=0;i<8;i++)for(auto k:studio::Controls(spec,i))if(studioOwner(i,k.key)==slot)
            v.push_back({k.key,std::wstring(k.label)+L" "+k.unit,k.value,k.low,k.high});
        if(slot==Desk)for(int i=0;i<studio::tracks;i++){
            auto& t=spec.strips[i];
            auto add=[&](std::string name,std::wstring label,auto& x,float l,float h){
                v.push_back({name+std::to_string(i),std::wstring(studio::labels[i])+L" "+label,&x,l,h});
            };
            add("gain",L"dB",t.gain,-60,12);add("pan",L"pan",t.pan,-1,1);
            add("hp",L"HP",t.hp,15,500);add("lp",L"LP",t.lp,600,20000);
            add("route",L"voie",t.route,0,4);add("mute",L"muet",t.mute,0,1);add("solo",L"solo",t.solo,0,1);
        }
        if(slot==Header)v.push_back({"equal",L"Égaux",&spec.equal,0,1});
        if(slot==Wheels)v.push_back({"ground",L"Sol",&spec.ground,0,2});
        if(slot==Body)v.push_back({"outside",L"Extérieur",&spec.outside,0,1});
        if(slot==Desk)v.push_back({"colour",L"Relief",&spec.colour,0,1});
        if(slot==Line)v.push_back({"tap",L"Prise",&spec.tap,0,3});
    }else{
        for(auto& group:patch.Modules(true))for(auto& k:group.knobs)
            if(owner(k.key,group.name)==slot)v.push_back(k);
        if(slot==Wheels){
            auto& c=patch.drive;
            v.push_back({"crr",L"Résistance",&c.rollingResistanceCoefficient,.001f,.1f});
            v.push_back({"inertia",L"Inertie roue",&c.wheelInertiaKgM2,.01f,20});
        }
        if(slot==Body){
            auto& c=patch.drive;
            v.push_back({"cx",L"Traînée",&c.dragCoefficient,.1f,2});
            v.push_back({"area",L"Surface m²",&c.frontalAreaM2,.2f,20});
        }
    }
    if(slot==Motor){
        const int count=Studio()?spec.Count():patch.drive.cylinderCount;
        for(int i=0;i<count;i++){
            const auto tag="order"+std::to_string(i);
            auto label=L"Allumage "+std::to_wstring(i+1);
            if(Mono())v.push_back({tag,label,&patch.native.engine.engine.firingOrder[i],1,float(count)});
            else v.push_back({tag,label,Studio()?&spec.order[i]:&patch.sound.engine.firingOrder[i],1,float(count)});
        }
        if(Studio())for(int i=0;i<10;i++)v.push_back({"rpm"+std::to_string(i),L"Régime "+std::to_wstring(i+1),&spec.rpm[i],1,12500});
    }
    return v;
}
Source Part::Resolve(int slot)const{
    Source s=Source::Stock(stock);
    auto it=values.find("count");
    if(it!=values.end()){
        if((slot!=Motor&&slot!=Header)||s.Studio()||!Devil(s.patch.id)||it->second<1||it->second>12||it->second!=std::round(it->second))
            throw std::invalid_argument("cylinders");
        s.patch.Resize(int(it->second));
    }
    auto knobs=s.Controls(slot);
    if(knobs.size()+(it!=values.end())!=values.size())throw std::invalid_argument("field count");
    for(auto& k:knobs)if(!k.Assign(values.at(k.key)))throw std::invalid_argument(k.key);
    if(slot==Motor){
        const int n=s.Studio()?s.spec.Count():s.patch.drive.cylinderCount;
        bool seen[13]{};
        for(int i=0;i<n;i++){
            int j=s.Studio()?s.spec.order[i]:s.patch.Cylinder(i);
            if(j<1||j>n||seen[j])throw std::invalid_argument("order");
            seen[j]=true;
        }
        if(s.Studio())for(int i=1;i<10;i++)if(s.spec.rpm[i]<=s.spec.rpm[i-1])throw std::invalid_argument("rpm");
    }
    return s;
}
bool Board::Supports(int slot,int i){
    if(slot<0||slot>=Slots||i<0||i>=stocks)return false;
    if(slot==Boost||slot==Tool){
        if(i<2)return slot==Boost;
        auto s=Source::Stock(i);
        if(slot==Boost)return s.patch.drive.turboEnabled||Devil(s.patch.id);
        return s.Mono()&&(s.patch.native.engine.auxiliary||s.patch.native.engine.diesel||s.patch.native.engine.waterJet||
            s.design.response==Response::FourWheel||s.design.response==Response::Flat);
    }
    return true;
}
void Board::Fit(int slot,int i,const Source* edited){
    if(!Supports(slot,i))throw std::invalid_argument("unsupported module");
    Source s=edited?*edited:Source::Stock(i);
    Part p{i,true,{}};
    if((slot==Motor||slot==Header)&&!s.Studio()&&Devil(s.patch.id))p.values["count"]=float(s.patch.drive.cylinderCount);
    for(auto& k:s.Controls(slot))p.values.emplace(k.key,k.Value());
    parts[slot]=std::move(p);
}
void Board::Populate(int i,const Source* edited){
    *this={};
    auto src=edited?*edited:Source::Stock(i);
    for(int slot=0;slot<Slots;slot++){
        if(slot==Branch||!Supports(slot,i))continue;
        // A disabled compressor can still have a custom passive exhaust restriction.
        if(slot==Boost&&!src.Studio()&&!src.patch.drive.turboEnabled&&
           src.patch.sound.exhaust.turbinePressureTransmissionAtFullLoad==1)continue;
        Fit(slot,i,&src);
    }
    Direct();
}
void Board::LongBlock(int i){
    for(int k:{Motor,Metering,Inlet,Boost,Header}){
        if(Supports(k,i)&&(k!=Boost||i<2||Source::Stock(i).patch.drive.turboEnabled))Fit(k,i);else parts[k]={};
    }
}
bool Board::Ready()const{return On(Motor)&&On(Metering)&&On(Desk);}
void Board::Connect(int a,int b){
    auto it=std::find_if(cords.begin(),cords.end(),[&](const auto& c){return c.from==a&&c.to==b;});
    if(it!=cords.end())cords.erase(it);
    else cords.push_back({a,b});
}
std::vector<int> Board::Outputs()const{
    if(!On(Desk))return {};
    auto s=Source::Stock(parts[Desk].stock);
    if(s.Studio())return {Block,Valve,Intake,Turbo,Tail,Gear,Tyre,Shell};
    if(s.Mono())return {Block,Intake,Tail,Valve,Implement};
    if(s.GT())return {Block,Intake,Tail,Right,Turbo,Gear,Tyre,Shell,Mount};
    if(s.Split())return {Block,Intake,Tail,Left,Right,Turbo,Converter,Gear};
    return {Block,Intake,Tail,Turbo,Converter,Gear};
}
std::vector<int> Board::Inputs()const{
    std::vector<int> v;
    if(!On(Motor))return v;
    const auto m=Source::Stock(parts[Motor].stock);
    v.push_back(Block);
    if(m.Mono()||m.Studio())v.push_back(Valve);
    if(On(Inlet))v.push_back(Intake);
    if(On(Boost)&&!m.Mono())v.push_back(Turbo);
    if(On(Header)&&On(Line)&&(feed[0]!=3||On(Branch))){
        auto l=Source::Stock(parts[Line].stock);
        v.push_back(Tail);
        if(l.Split()&&!l.GT())v.push_back(Left);
        if(l.GT()||l.Split())v.push_back(Right);
    }
    if(On(Header)&&On(Branch)&&(feed[1]!=3||On(Line)))v.push_back(Return);
    if(On(Box)){
        auto b=Source::Stock(parts[Box].stock);
        if(!b.Mono()){
            if(!b.Studio()&&!b.GT())v.push_back(Converter);
            v.push_back(Gear);
        }
    }
    if(On(Wheels)){
        auto s=Source::Stock(parts[Wheels].stock);
        if(s.Studio()||s.GT())v.push_back(Tyre);
    }
    if(On(Body)){
        auto s=Source::Stock(parts[Body].stock);
        if(s.Studio()||s.GT())v.push_back(Shell);
        if(s.GT())v.push_back(Mount);
    }
    if(On(Tool))v.push_back(Implement);
    return v;
}
void Board::Direct(){
    cords.clear();
    const auto out=Outputs();
    if(out.empty())return;
    for(int i:Inputs()){
        int to=i;
        if(std::find(out.begin(),out.end(),to)==out.end()){
            to=(i==Return||i==Left||i==Right)?Tail:i==Converter&&parts[Desk].stock<2?Gear:Block;
        }
        Connect(i,to);
        if(to!=i)cords.back().gain=-6;
    }
}
bool Board::Save(const std::filesystem::path& path)const{
    std::error_code ec;
    if(path.has_parent_path())std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return false;
    auto tmp=path;tmp+=".tmp";
    std::ofstream out(tmp);out.imbue(std::locale::classic());
    out<<std::setprecision(9)<<"FairladyWire 1\ntrim "<<trim<<"\nfeed "<<feed[0]<<" "<<feed[1]<<"\n";
    for(int i=0;i<Slots;i++){
        const auto& p=parts[i];if(p.stock<0)continue;
        out<<"part "<<keys[i]<<" "<<key(p.stock)<<" "<<p.connected<<" "<<p.values.size()<<"\n";
        for(auto& [k,x]:p.values)out<<k<<" "<<x<<"\n";
    }
    for(const auto& c:cords)out<<"wire "<<c.from<<" "<<c.to<<" "<<c.gain<<" "<<c.invert<<"\n";
    out<<"end\n";out.close();Board verify;
    if(!out||!Load(tmp,verify)){std::filesystem::remove(tmp,ec);return false;}
    if(std::filesystem::exists(path,ec)){
        auto bak=path;bak+=".bak";
        std::filesystem::copy_file(path,bak,std::filesystem::copy_options::overwrite_existing,ec);
        if(ec)return false;
    }
    std::filesystem::rename(tmp,path,ec);return !ec;
}
bool Board::Load(const std::filesystem::path& path,Board& dest)try{
    Board b;
    std::ifstream in(path);in.imbue(std::locale::classic());
    std::string op,k,name;
    int v;
    if(!(in>>op>>v>>k>>b.trim)||op!="FairladyWire"||v!=1||k!="trim"||!(b.trim>=-48&&b.trim<=12))return false;
    int& a=b.feed[0];int& z=b.feed[1];
    if(!(in>>op>>a>>z)||op!="feed"||a<0||z<0||a>3||z>3||(a==3&&z==3))return false;
    while(in>>op){
        if(op=="end"){if(in>>k||in.bad())return false;dest=std::move(b);return true;}
        if(op=="wire"){
            Cord c{};
            if(!(in>>c.from>>c.to>>c.gain>>c.invert)||c.from<0||c.to<0||c.from>=PinCount||c.to>=Return||
                !(c.gain>=-60&&c.gain<=12))return false;
            for(auto& w:b.cords)if(w.from==c.from&&w.to==c.to)return false;
            b.cords.push_back(c);
        }else if(op=="part"){
            int n;bool enabled;
            if(!(in>>name>>k>>enabled>>n)||n<0||n>1024)return false;
            int slot=0,i=0;
            while(slot<Slots&&keys[slot]!=name)++slot;
            while(i<stocks&&key(i)!=k)++i;
            if(!Supports(slot,i)||b.parts[slot].stock>=0)return false;
            auto& p=b.parts[slot];p.stock=i;p.connected=enabled;
            for(int j=0;j<n;j++){float x;if(!(in>>k>>x)||!p.values.emplace(k,x).second)return false;}
            p.Resolve(slot);
        }else return false;
    }
    return false;
}catch(const std::exception&){return false;}
}

namespace fairlady::wiring {
Program::Program(const Board& board):trim(board.trim),ready(board.Ready()){
    if(!ready)return;
    for(int i=0;i<Slots;i++)if((wired[i]=board.On(i)))nodes[i]=board.parts[i].Resolve(i);
    feed=board.feed;
    if(feed[0]==3&&feed[1]==3)throw std::invalid_argument("cycle");
    auto inputs=board.Inputs(),outputs=board.Outputs();
    for(auto cord:board.cords)if(std::count(inputs.begin(),inputs.end(),cord.from)&&
        std::count(outputs.begin(),outputs.end(),cord.to))cords.push_back(cord);
    const auto &m=nodes[Motor],&b=nodes[Box],&f=nodes[Metering],&t=nodes[Boost],&w=nodes[Wheels],
        &d=nodes[Desk],&h=nodes[Header],&l=nodes[Line],&a=nodes[Inlet],&body=nodes[Body];
    rolling=wired[Box]&&wired[Differential]&&wired[Wheels]&&wired[Body];
    studioBox=b.Studio();
    externalFuel=studioBox&&!f.Studio();
    engine.design=m.design;
    auto& c=drive;
    // The fuel circuit owns the throttle, injection, governor and carburetor.
    // Copy the other mechanical groups independently of the sound algorithm.
    c=f.patch.drive;
    c.julyPowertrain=m.patch.drive.julyPowertrain;
    c.idleRpm=m.patch.drive.idleRpm;
    c.redlineRpm=m.patch.drive.redlineRpm;
    c.peakTorqueNm=m.patch.drive.peakTorqueNm;
    c.torquePeakRpmFraction=m.patch.drive.torquePeakRpmFraction;
    c.engineDisplacementL=m.patch.drive.engineDisplacementL;
    c.cylinderCount=m.patch.drive.cylinderCount;
    c.combustionType=m.patch.drive.combustionType;
    c.engineInertiaKgM2=m.patch.drive.engineInertiaKgM2;
    c.parasiticLossScale=m.patch.drive.parasiticLossScale;
    c.converterCouplingRpm=b.patch.drive.converterCouplingRpm;
    c.converterStallRpm=b.patch.drive.converterStallRpm;
    c.gearCount=b.patch.drive.gearCount;
    c.gearRatios=b.patch.drive.gearRatios;
    c.converterStallTorqueRatio=b.patch.drive.converterStallTorqueRatio;
    c.converterStallKFactor=b.patch.drive.converterStallKFactor;
    c.converterCouplingKFactor=b.patch.drive.converterCouplingKFactor;
    c.lockupCapacityNm=b.patch.drive.lockupCapacityNm;
    c.lockupApplyRate=b.patch.drive.lockupApplyRate;
    c.lockupReleaseRate=b.patch.drive.lockupReleaseRate;
    c.lockupSpeedKmh=b.patch.drive.lockupSpeedKmh;
    c.upshiftLowKmh=b.patch.drive.upshiftLowKmh;
    c.upshiftHighKmh=b.patch.drive.upshiftHighKmh;
    c.minimumGearHoldSeconds=b.patch.drive.minimumGearHoldSeconds;
    c.kickdownType=b.patch.drive.kickdownType;
    c.kickdownActivationPedal=b.patch.drive.kickdownActivationPedal;
    c.kickdownReleasePedal=b.patch.drive.kickdownReleasePedal;
    c.kickdownMaximumRpmFraction=b.patch.drive.kickdownMaximumRpmFraction;
    c.transferCaseRequired=nodes[Differential].patch.drive.transferCaseRequired;
    c.transferCaseHighRatio=nodes[Differential].patch.drive.transferCaseHighRatio;
    c.drivenWheelCount=nodes[Differential].patch.drive.drivenWheelCount;
    c.drivelineInertiaKgM2=nodes[Differential].patch.drive.drivelineInertiaKgM2;
    c.finalDrive=nodes[Differential].patch.drive.finalDrive;
    c.drivelineEfficiency=nodes[Differential].patch.drive.drivelineEfficiency;
    c.tireNominalDiameterIn=w.patch.drive.tireNominalDiameterIn;
    c.tireSectionWidthIn=w.patch.drive.tireSectionWidthIn;
    c.wheelDiameterIn=w.patch.drive.wheelDiameterIn;
    c.tireLoadedRadiusFactor=w.patch.drive.tireLoadedRadiusFactor;
    c.tireRadiusM=w.patch.drive.tireRadiusM;
    c.speedometerCalibrationRadiusM=w.patch.drive.speedometerCalibrationRadiusM;
    c.tirePressureKpa=w.patch.drive.tirePressureKpa;
    c.tireMassKg=w.patch.drive.tireMassKg;
    c.wheelMassKg=w.patch.drive.wheelMassKg;
    c.wheelInertiaKgM2=w.patch.drive.wheelInertiaKgM2;
    c.rollingResistanceCoefficient=w.patch.drive.rollingResistanceCoefficient;
    c.tractionCoefficient=w.patch.drive.tractionCoefficient;
    c.vehicleMassKg=body.patch.drive.vehicleMassKg;
    c.dragCoefficient=body.patch.drive.dragCoefficient;
    c.frontalAreaM2=body.patch.drive.frontalAreaM2;
    c.turboEnabled=t.patch.drive.turboEnabled;
    c.turboMaximumRpm=t.patch.drive.turboMaximumRpm;
    c.turboShaftInertiaKgM2=t.patch.drive.turboShaftInertiaKgM2;
    c.turboTurbineEfficiency=t.patch.drive.turboTurbineEfficiency;
    c.turboCompressorEfficiency=t.patch.drive.turboCompressorEfficiency;
    c.turboCompressorInducerDiameterM=t.patch.drive.turboCompressorInducerDiameterM;
    c.turboCompressorExducerDiameterM=t.patch.drive.turboCompressorExducerDiameterM;
    c.turboSurgeFlowCoefficient=t.patch.drive.turboSurgeFlowCoefficient;
    c.turboChokeFlowCoefficient=t.patch.drive.turboChokeFlowCoefficient;
    c.turboBearingLossWatts=t.patch.drive.turboBearingLossWatts;
    c.turboBearingLossCoeff=t.patch.drive.turboBearingLossCoeff;
    c.wastegateTargetBoostBar=t.patch.drive.wastegateTargetBoostBar;
    c.turboCompressorMapMaxBoostBar=t.patch.drive.turboCompressorMapMaxBoostBar;
    c.wastegateResponseHz=t.patch.drive.wastegateResponseHz;
    if(m.Studio()){
        const auto& r=m.spec;
        c.idleRpm=r.idle;c.redlineRpm=r.limit;c.engineInertiaKgM2=r.flywheel;c.engineDisplacementL=r.Litres();
        c.cylinderCount=r.Count();
        c.peakTorqueNm=*std::max_element(r.torque.begin(),r.torque.end());
        c.combustionType=r.diesel?EngineCombustionType::DieselDirectInjection:EngineCombustionType::SparkIgnition;
    }else if(!m.GT())c.engineDisplacementL=m.Mono()?m.patch.native.engine.engine.displacementL:m.patch.sound.engine.displacementL;
    if(f.Studio()){
        c.fuelMetering=f.spec.diesel?FuelMeteringType::MechanicalDieselInjection:FuelMeteringType::ElectronicFuelInjection;
        c.maximumFuelFlowGps=std::max(1.f,c.peakTorqueNm*c.redlineRpm*.000009f);
    }
    if(t.Studio()){c.turboEnabled=true;c.wastegateTargetBoostBar=t.spec.boost;c.turboShaftInertiaKgM2=t.spec.spool*.00006f;}
    if(!wired[Boost])c.turboEnabled=false;
    if(w.Studio()){
        c.tireRadiusM=w.spec.radius;c.rollingResistanceCoefficient=w.spec.rolling;c.tirePressureKpa=w.spec.pressure;
        c.tireSectionWidthIn=w.spec.width/25.4f;c.tractionCoefficient=w.spec.contact;
    }
    if(body.Studio()){c.vehicleMassKg=body.spec.mass;c.dragCoefficient=1;c.frontalAreaM2=body.spec.drag;}
    if(nodes[Differential].Studio())c.finalDrive=nodes[Differential].spec.axle;
    engine.patch.id=m.patch.id;engine.patch.drive=c;
    auto& s=vehicle;
    s=m.spec;
    if(!m.Studio()){
        s.order={1,2,3,4,5,6};
        s.displacement=c.engineDisplacementL;s.diesel=c.combustionType!=EngineCombustionType::SparkIgnition;
        s.idle=c.idleRpm;s.limit=c.redlineRpm;s.flywheel=c.engineInertiaKgM2;
        PowertrainSimulation dyno;dyno.Config()=c;
        for(int i=0;i<10;i++){s.rpm[i]=std::lerp(s.idle,s.limit,i/9.f);s.torque[i]=dyno.TorqueAtRpm(s.rpm[i]);}
    }
    s.rearContacts=w.Studio()&&w.spec.diesel?4:2;
    s.externalCount=c.cylinderCount;
    s.rack=f.Studio()?f.spec.rack:0;
    s.automatic=b.spec.automatic;s.ratios=b.spec.ratios;s.shift=b.spec.shift;s.stall=b.spec.stall;
    s.mass=c.vehicleMassKg;s.drag=c.dragCoefficient*c.frontalAreaM2;s.axle=c.finalDrive;
    s.radius=c.tireRadiusM;s.rolling=c.rollingResistanceCoefficient;
    s.ground=w.spec.ground;s.width=w.spec.width;s.pressure=w.spec.pressure;s.blocks=w.spec.blocks;s.pattern=w.spec.pattern;
    s.loadFront=w.spec.loadFront;s.rough=w.spec.rough;s.rubber=w.spec.rubber;s.contact=w.spec.contact;
    s.seat=body.spec.seat;s.aperture=body.spec.aperture;s.glazing=body.spec.glazing;s.seal=body.spec.seal;
    s.bodyHz=body.spec.bodyHz;s.mount=body.spec.mount;s.coupling=body.spec.coupling;s.wind=body.spec.wind;
    s.impact=body.spec.impact;s.outside=body.spec.outside;
    s.boost=c.turboEnabled?c.wastegateTargetBoostBar:0;s.spool=t.spec.spool;
    s.turbine=c.turboEnabled?(t.Studio()?t.spec.turbine:1-t.patch.sound.exhaust.turbinePressureTransmissionAtFullLoad):0;
    s.down=l.spec.down;s.can=l.spec.can;s.absorb=l.spec.absorb;s.pipe=l.spec.pipe;s.boreOut=l.spec.boreOut;s.tap=l.spec.tap;
    s.strips=d.spec.strips;s.master=d.spec.master;s.colour=d.spec.colour;

    auto& p=engine.patch.sound;auto& n=engine.patch.native;auto& o=n.engine;
    const auto& mixer=d.patch.sound;
    p.engine=m.patch.sound.engine;p.cylinders=m.patch.sound.cylinders;
    p.converter=b.patch.sound.converter;p.transmission=b.patch.sound.transmission;p.road=w.patch.sound.road;
    p.turbo=t.patch.sound.turbo;p.exhaust=l.patch.sound.exhaust;p.pipes=l.patch.sound.pipes;
    p.pipes.trim=h.patch.sound.pipes.trim;
    p.exhaust.turbinePressureTransmissionAtFullLoad=!wired[Boost]?1:t.Studio()?1-.5f*s.turbine:t.patch.sound.exhaust.turbinePressureTransmissionAtFullLoad;
    p.masterTrimDb=mixer.masterTrimDb;p.outputReferenceAmplitude=mixer.outputReferenceAmplitude;
    p.busEnabled=mixer.busEnabled;p.busTrimDb=mixer.busTrimDb;p.busMixer=mixer.busMixer;
    p.masterMixer=mixer.masterMixer;p.pipes.drive=mixer.pipes.drive;p.pipes.level=mixer.pipes.level;p.isolated=mixer.isolated;
    n.mechanical=m.patch.native.mechanical;n.body=d.patch.native.body;
    n.yaw=body.patch.native.yaw;n.opening=body.patch.native.opening;n.cabin=body.patch.native.cabin;
    n.outside=body.patch.native.outside;n.grip=w.patch.native.grip;n.pavement=w.patch.native.pavement;
    const auto& tool=nodes[Tool].patch.native;
    n.accessory=tool.accessory;n.jet=tool.jet;n.tool=tool.tool;n.fan=tool.fan;
    n.swivel=tool.swivel;n.deflector=tool.deflector;n.hoist=tool.hoist;
    const auto& block=m.patch.native.engine;
    o=l.Mono()?l.patch.native.engine:block;
    o.engine=block.engine;o.diesel=block.diesel;o.idleCharge=block.idleCharge;o.redlineRpm=block.redlineRpm;
    o.blockGain=block.blockGain;o.cycleDegrees=block.cycleDegrees;
    o.auxiliary=tool.engine.auxiliary;o.waterJet=tool.engine.waterJet;
    o.exhaustTemperatureK=h.Mono()?h.patch.native.engine.exhaustTemperatureK:block.exhaustTemperatureK;
    o.intakeGain=a.Mono()?a.patch.native.engine.intakeGain:block.intakeGain;

    // Translate tube geometry at the boundary. Never copy an upstream firing order.
    auto& i=p.intake;i=a.patch.sound.intake;
    if(a.Mono()){
        auto u=a.patch.native.engine.intake;
        i={u.runnerLengthM,u.runnerDiameterM,u.volumeM3,u.neckLengthM,u.outletDiameterM,u.wallLoss,i.radiationEfficiency};
    }
    if(a.Studio()){i.runnerLengthM=a.spec.inlet;i.plenumVolumeM3=.001f*a.spec.plenum;i.mouthDiameterM=.001f*a.spec.mouth;}
    o.intake={i.runnerLengthM,i.runnerDiameterM,i.plenumVolumeM3,i.plenumNeckLengthM,i.mouthDiameterM,i.wallLossNepersPerM};
    s.inlet=i.runnerLengthM;s.mouth=a.Studio()?a.spec.mouth:1000*i.mouthDiameterM;s.plenum=a.Studio()?a.spec.plenum:1000*i.plenumVolumeM3;
    const auto& x=h.patch.sound.exhaust;
    o.exhaust={x.runnerLengthM,x.runnerDiameterM,x.manifoldVolumeM3,x.manifoldNeckLengthM,x.manifoldOutletDiameterM,x.wallLossNepersPerM};
    if(h.Mono())o.exhaust=h.patch.native.engine.exhaust;
    if(h.Studio()){
        o.exhaust.runnerLengthM=h.spec.Primary(0);o.exhaust.runnerDiameterM=.001f*h.spec.diameter;
        o.exhaust.volumeM3=.001f*h.spec.collector;
    }
    auto& e=p.exhaust;
    e.runnerLengthM=o.exhaust.runnerLengthM;e.runnerDiameterM=o.exhaust.runnerDiameterM;e.manifoldVolumeM3=o.exhaust.volumeM3;
    e.manifoldNeckLengthM=o.exhaust.neckLengthM;e.manifoldOutletDiameterM=o.exhaust.outletDiameterM;e.wallLossNepersPerM=o.exhaust.wallLoss;
    s.diameter=h.Studio()?h.spec.diameter:e.runnerDiameterM*1000;s.collector=h.Studio()?h.spec.collector:e.manifoldVolumeM3*1000;
    s.equal=h.spec.equal;s.valve=h.spec.valve;s.branches=h.spec.branches;
    for(int j=0;j<12;j++){
        const int k=j%(h.Studio()?h.spec.Count():h.patch.drive.cylinderCount);
        const float offset=h.Studio()?h.spec.Primary(k)-e.runnerLengthM:h.Mono()?h.patch.native.engine.engine.exhaustRunnerTrimM[k]:
            h.Split()?h.patch.sound.pipes.trim[k]:0;
        p.pipes.trim[j]=offset;
        if(j<int(std::size(o.engine.exhaustRunnerTrimM)))o.engine.exhaustRunnerTrimM[j]=offset;
        if(j<6)s.tube[j]=h.Studio()?h.spec.tube[k]:std::max(.05f,e.runnerLengthM+offset);
    }
    engine.spec=s;
    p.engine.exhaustValveOpenDegreesAfterFire=h.patch.sound.engine.exhaustValveOpenDegreesAfterFire;
    p.engine.intakeValveEventDegreesBeforeFire=a.patch.sound.engine.intakeValveEventDegreesBeforeFire;
    Compile();
}
void Bench::Reset(const Program& p){
    clock={};motion={};
    sim.SetCircuits(p.nodes[Metering].patch.drive.julyPowertrain,p.nodes[Box].patch.drive.julyPowertrain);
    sim.Config()=p.drive;sim.SetCurve({},{});sim.Reset();
    sim.SetInstalled(ModuleType::Engine,true);sim.SetInstalled(ModuleType::TransferCase,p.drive.transferCaseRequired);
    sim.StartEngine();
}
void Bench::Step(const Program& p,float dt,float gas,float brake,float grade,float dyno){
    if(!p.ready){clock={};return;}
    sim.Config()=p.drive;
    if(p.engine.Studio())sim.SetCurve(p.vehicle.rpm,p.vehicle.torque);
    auto& a=clock.audio;
    if(!p.rolling){
        // Free crankshaft with a brake at 0.1 m. No hidden transmission or road.
        const auto& s=p.vehicle;
        if(!motion.rpm)motion.rpm=s.idle;
        const float rpm=motion.rpm;
        gas=std::clamp(gas,0.f,1.f);
        float fill=gas;
        if(!p.nodes[Metering].Studio()){
            sim.OnShaft(dt,rpm,0,gas);a=Capture(sim);fill=a.combustionLoad;
        }else{
            const float target=gas*s.boost*std::min(1.f,rpm/s.limit*2);
            motion.boost+=(target-motion.boost)*(1-std::exp(-dt/s.spool));
            a.compressorOutletPressureBar=motion.boost;
            a.turboRpm=std::sqrt(motion.boost/(s.boost+.001f))*120000;
            a.airFlowGps=1.18f*s.Litres()*rpm/120*(1+motion.boost)*(.16f+.84f*gas);
            a.fuelFlowGps=a.airFlowGps/(s.diesel?22.f:14.7f);
        }
        const float available=s.Torque(rpm);
        const float drag=available*(.05f+.12f*rpm/s.limit);
        float torque=(available+drag)*fill-drag;
        if(rpm>s.limit)torque=-drag;
        const float brakeTorque=brake*available+dyno*.1f;
        motion.rpm=std::clamp(rpm+dt*9.549297f*(torque-brakeTorque)/s.flywheel,s.idle,1.05f*s.limit);
        a.gear=motion.gear=0;a.throttle=motion.pedal=gas;motion.brake=brake;
        a.cylinderCount=p.drive.cylinderCount;a.engineRunning=true;a.rpm=motion.rpm;
        a.engineTorqueNm=motion.torque=torque;a.engineLoad=a.combustionLoad=motion.load=fill;
        motion.rotor=a.turboRpm;motion.boost=a.compressorOutletPressureBar;
        motion.fuel=a.fuelFlowGps;motion.air=a.airFlowGps;motion.temp=a.exhaustTemperatureK;
    }else if(p.studioBox){
        if(p.externalFuel){
            sim.OnShaft(dt,motion.rpm?motion.rpm:p.vehicle.idle,motion.speed,gas);
            a=Capture(sim);
        }
        motion.Step(p.vehicle,dt,gas,brake,grade,dyno,p.externalFuel?a.combustionLoad:-1);
        a.engineRunning=true;a.gear=motion.gear;a.rpm=motion.rpm;a.speedMps=motion.speed;a.throttle=gas;
        a.cylinderCount=p.drive.cylinderCount;a.engineTorqueNm=motion.torque;a.engineLoad=motion.load;
        a.shifting=motion.change>0;a.pumpRpm=a.rpm;a.turbineRpm=motion.shaft;a.converterSlip=motion.slip;
        a.outputShaftRpm=motion.shaft/p.vehicle.ratios[a.gear-1];a.transmissionInputTorqueNm=motion.torque;
        if(!p.externalFuel){
            a.combustionLoad=motion.load;a.airFlowGps=motion.air;a.fuelFlowGps=motion.fuel;
            a.exhaustTemperatureK=motion.temp;a.turboRpm=motion.rotor;a.compressorOutletPressureBar=motion.boost;
            a.manifoldPressureBar=motion.boost;
        }
    }else{
        sim.Config().roadGradePercent=grade;sim.Config().dynoLoadForceN=dyno;
        sim.SetControls(gas,brake);sim.Update(dt);a=Capture(sim);
        motion.rpm=a.rpm;motion.speed=a.speedMps;motion.pedal=gas;motion.brake=brake;motion.grade=grade;
        motion.torque=a.engineTorqueNm;motion.shaft=a.turbineRpm;motion.slip=a.converterSlip;motion.gear=a.gear;
        motion.load=a.combustionLoad;motion.air=a.airFlowGps;motion.fuel=a.fuelFlowGps;motion.temp=a.exhaustTemperatureK;
        motion.rotor=a.turboRpm;motion.boost=std::max(0.f,a.compressorOutletPressureBar);
    }
    clock.motion=motion;
}
}
