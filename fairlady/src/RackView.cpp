#include "FairladyApp.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
namespace fairlady {
namespace {
using Rect=D2D1_RECT_F;
Rect box(float x,float y,float w,float h){return D2D1::RectF(x,y,x+w,y+h);}
bool inside(float x,float y,Rect r){return x>=r.left&&x<=r.right&&y>=r.top&&y<=r.bottom;}
std::wstring val(float x,int precision=0){
    std::wostringstream out;out<<std::fixed<<std::setprecision(precision)<<x;return out.str();
}
std::wstring level(float x){return x<.00001f?L"−∞":val(20*std::log10(x),1);}
Rect control(int i){return box(358+511.f*(i%2),326+96.f*(i/2),461,20);}
Rect foot(int i){return box(44+i*366.f,970,328,24);}
constexpr int count=int(std::size(cards));
const wchar_t* family(VehiclePreset id){
    if(GranTurismo(id))return L"GT94   /   STÉRÉO";
    if(Devil(id))return L"DEVIL   /   DEUX LIGNES";
    if(Oasis(id))return L"OASIS   /   MONO";
    return July(id)?L"FAIRLADY   /   JUILLET":L"FAIRLADY   /   CLASSIQUE";
}
}
void FairladyApp::SelectCard(){
    if(selection_<2)OpenStudio(selection_==0);
    else OpenRack(Patch::Factory(cards[selection_-2]));
}
void FairladyApp::BankScreen(bool draw,float x,float y){
    auto wire=box(603,32,347,66);
    if(!draw&&inside(x,y,wire)){OpenLoom(false);return;}
    if(draw){
        DrawRoundedButton(wire,L"F8    CÂBLAGE LIBRE",true,true);
        DrawText(L"FAIRLADY     /     STUDIO",box(42,27,570,45),fontLarge_.Get(),brushText_.Get());
        DrawText(L"OASIS     ·     BANQUE DE MOTEURS",box(44,79,640,28),fontHeader_.Get(),brushBronze_.Get());
        DrawText(L"Déposer une fiche .flpatch, .flrig ou un montage .flwire",box(1000,42,870,40),fontTitle_.Get(),brushMuted_.Get(),DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    for(int i=0;i<count+2;i++){
        const float xx=40+370.f*(i%5),yy=132+170.f*(i/5);
        const auto r=box(xx,yy,357,155);
        const auto* rec=i<2?nullptr:&Entry(cards[i-2]);
        if(!draw){if(inside(x,y,r)){selection_=i;SelectCard();return;}continue;}
        const bool active=selection_==i||inside(mouseLogicalX_,mouseLogicalY_,r);
        DrawPanel(r,6,active);
        DrawText(rec?family(rec->preset):L"STUDIO   /   STÉRÉO",box(xx+19,yy+13,312,29),fontSmall_.Get(),active?brushBronze_.Get():brushMuted_.Get());
        DrawText(rec?rec->name:i?L"WRX · 2002":L"Ford · Grognon R2",box(xx+19,yy+47,320,42),fontTitle_.Get(),brushText_.Get());
        DrawText(rec?rec->detail:i?L"Boxer 4   ·   Turbo   ·   5MT":L"6,6 L   ·   Diesel   ·   AT545",box(xx+19,yy+94,320,45),fontBody_.Get(),brushMuted_.Get());
    }
    if(draw)DrawText(studioNote_.empty()?L"Croix + A ou Entrée     ·     F10   Ford     ·     M   Muet     ·     F11   Plein écran":studioNote_,box(43,998,1800,50),fontHeader_.Get(),brushBronze_.Get());
}
void FairladyApp::OpenRack(Patch a){
    audio_.Silence();activeView_=AppView::Rack;
    labDrag_=studioDrag_=-1;slot_=group_=leaf_=0;
    studioClock_=studioBrake_=studioGas_=studioGrade_=studioDyno_=0;reprise_=-1;
    solo_=-1;patches_[0]=a;patches_[1]=patches_[2]=Patch::Factory(a.id);
    a.Start(simulation_);frame_=Capture(simulation_);audio_.Publish(a,frame_,true);
    studioNote_=L"Origine en A, B, C     ·     Sauver avant de quitter la carte";
}
void FairladyApp::RackModule(std::wstring name){
    auto groups=patches_[slot_].Modules();
    for(int i=0;i<int(groups.size());i++)if(groups[i].name==name){group_=i;leaf_=0;return;}
    group_=leaf_=0;
}
void FairladyApp::Recall(bool save){
    auto& a=patches_[slot_];
    const std::wstring key=Entry(a.id).key;
    const auto path=userLibrary_.Root()/L"Studio"/(key+L"-"+wchar_t(L'A'+slot_)+L".flpatch");
    if(save){
        studioNote_=a.Save(path)?L"Recette écrite et relue   ·   "+path.filename().wstring():L"Échec de sauvegarde";
        return;
    }
    auto b=Patch::Factory(a.id);
    if(std::filesystem::exists(path)){
        if(!Patch::Load(path,b)||b.id!=a.id){studioNote_=L"Fiche invalide · mémoire intacte";return;}
        studioNote_=L"Chargé   ·   "+path.filename().wstring();
    }else if(Devil(a.id)&&userLibrary_.LoadWorkshop(key,slot_,b.sound,b.drive)){
        studioNote_=L"Ancienne mémoire Devil importée · Sauver pour convertir";
    }else if(!Oasis(a.id)&&slot_==0&&userLibrary_.ApplyDefaults(key,b.sound)){
        studioNote_=L"Anciens réglages importés · Sauver pour convertir";
    }else{studioNote_=L"Pas de recette dans cette mémoire";return;}
    a=b;solo_=-1;group_=leaf_=0;
}
void FairladyApp::RackDrag(float x){
    if(labDrag_<0)return;
    const bool bench=labDrag_>=100;
    const auto r=bench?foot(labDrag_-100):control(labDrag_);
    const float n=std::clamp(studioFine_?studioStartValue_+(x-studioStartX_)*.1f/(r.right-r.left):(x-r.left)/(r.right-r.left),0.f,1.f);
    auto& a=patches_[slot_];
    if(bench){
        switch(labDrag_){
        case 100:studioGas_=n;studioBrake_=0;reprise_=-1;break;
        case 101:studioBrake_=n;studioGas_=0;reprise_=-1;break;
        case 102:studioGrade_=std::abs(n-.5f)<.01f?0:20*n-10;break;
        case 103:studioDyno_=6000*n;break;
        case 104:a.sound.masterTrimDb=60*n-40;break;
        }
        return;
    }
    auto groups=a.Modules();
    if(group_>=int(groups.size()))return;
    auto& list=groups[group_].knobs;
    int index=12*leaf_+labDrag_;
    if(index>=int(list.size()))return;
    auto& k=list[index];k.Move(n);
    if(k.key=="pipe6")a.drive.engineDisplacementL=a.sound.engine.displacementL;
    if(k.key=="pipe11"&&!GranTurismo(a.id)&&!a.drive.julyPowertrain)
        a.drive.intakeManifoldVolumeM3=a.sound.intake.plenumVolumeM3;
    if(k.key=="p.converter.housingRadiationEfficiency")a.sound.busEnabled[4]=k.Value()>0;
    if(k.key=="p.transmission.caseRadiationEfficiency")a.sound.busEnabled[5]=k.Value()>0;
    if(k.key=="t.housingRadiationEfficiency")a.sound.busEnabled[3]=k.Value()>0;
}
void FairladyApp::RackScreen(bool draw,float x,float y){
    auto& a=patches_[slot_];auto& c=a.drive;auto& p=a.sound;
    const auto& rec=Entry(a.id);const auto m=audio_.Meters();
    const auto sources=a.Sources();
    if(std::none_of(sources.begin(),sources.end(),[&](const auto& s){return s.first==solo_;}))solo_=-1;
    auto groups=a.Modules();
    group_=std::clamp(group_,0,int(groups.size())-1);
    auto& section=groups[group_];
    const int leaves=(int(section.knobs.size())+11)/12;
    leaf_=std::clamp(leaf_,0,leaves-1);
    auto button=[&](Rect r,const std::wstring& label,bool active=false){
        if(draw)DrawRoundedButton(r,label,true,active);
        return !draw&&inside(x,y,r);
    };
    auto drag=[&](Rect r,int index,float position){
        r.top-=10;r.bottom+=10;
        if(draw||!inside(x,y,r))return;
        studioFine_=(GetKeyState(VK_SHIFT)&0x8000)!=0;
        studioStartX_=x;studioStartValue_=position;labDrag_=index;
        SetCapture(hwnd_);RackDrag(x);
    };
    if(draw){
        DrawText(rec.name,box(33,15,375,50),fontTitle_.Get(),brushText_.Get());
        DrawText(family(a.id),box(400,15,302,50),fontHeader_.Get(),brushBronze_.Get());
        DrawPanel(box(24,84,1872,99));
        auto status=[&](int i,const wchar_t* name,std::wstring value){
            const float xx=48+205.f*i;
            DrawText(name,box(xx,94,197,26),fontSmall_.Get(),brushMuted_.Get());
            DrawText(value,box(xx,121,196,46),fontTitle_.Get(),brushText_.Get());
        };
        status(0,L"VILEBREQUIN",val(frame_.rpm)+L" tr/min");
        status(1,L"CHARGE",val(frame_.combustionLoad*100)+L" %");
        status(2,L"VITESSE",reprise_>=0?L"Banc":val(frame_.speedMps*3.6f,1)+L" km/h");
        status(3,L"COUPLE",reprise_>=0?L"—":val(frame_.engineTorqueNm)+L" Nm");
        status(4,L"AIR",val(frame_.airFlowGps,1)+L" g/s");
        status(5,L"CARBURANT",val(frame_.fuelFlowGps,2)+L" g/s");
        status(6,L"ALLUMAGES",val(frame_.rpm*c.cylinderCount/(a.id==VehiclePreset::SPX?60:120),1)+L" Hz");
        status(7,L"CRÊTE   /   dBFS",level(m.masterPeak));status(8,L"RMS   /   dBFS",level(m.masterRms));
    }
    for(int i=0;i<3;i++)if(button(box(685+69.f*i,14,61,52),std::wstring(1,wchar_t(L'A'+i)),i==slot_)){
        slot_=i;solo_=-1;RackModule(section.name);return;
    }
    if(button(box(905,14,130,52),slot_==0?L"A → B":slot_==1?L"B → C":L"C → A")){
        patches_[(slot_+1)%3]=a;studioNote_=L"Copie dans la mémoire suivante";return;
    }
    if(button(box(1060,14,136,52),L"Sauver")){Recall(true);return;}
    if(button(box(1205,14,136,52),L"Charger")){Recall(false);return;}
    if(button(box(1350,14,150,52),L"Dossier")){
        const auto folder=userLibrary_.Root()/L"Studio";
        std::error_code ec;std::filesystem::create_directories(folder,ec);
        if(!ec)ShellExecuteW(hwnd_,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        return;
    }
    if(button(box(1509,14,156,52),L"Origine")){a=Patch::Factory(a.id);solo_=-1;group_=leaf_=0;studioNote_=L"Référence restaurée";return;}
    if(button(box(1674,14,216,52),L"F6    BANQUE")){LeaveStudio();return;}
    const float step=std::min(68.f,678.f/groups.size());
    for(int i=0;i<int(groups.size());i++)
        if(button(box(24,202+i*step,283,step-4),groups[i].name,i==group_)){group_=i;leaf_=0;return;}
    if(draw){
        DrawPanel(box(326,202,1029,676));
        DrawText(section.name,box(357,213,525,50),fontTitle_.Get(),brushBronze_.Get());
        DrawPanel(box(1376,202,520,676));
        DrawText(L"ORDRE   /   "+std::to_wstring(c.cylinderCount)+L" CYL.",box(1400,216,282,40),fontHeader_.Get(),brushBronze_.Get());
    }
    if(leaves>1){
        if(button(box(1040,216,71,43),L"‹")){leaf_=(leaf_+leaves-1)%leaves;return;}
        if(draw)DrawText(std::to_wstring(leaf_+1)+L" / "+std::to_wstring(leaves),box(1140,216,91,43),fontHeader_.Get(),brushText_.Get());
        if(button(box(1240,216,71,43),L"›")){leaf_=(leaf_+1)%leaves;return;}
    }
    for(int i=0;i<12&&leaf_*12+i<int(section.knobs.size());i++){
        auto& k=section.knobs[leaf_*12+i];
        const auto r=control(i);
        const int digits=k.target.index()!=0?0:k.high>=10000?0:k.high>10?1:k.high>1?3:5;
        if(k.target.index()==3){
            if(button(box(r.left,r.top-24,461,53),k.label+(k.Value()?L"     OUI":L"     NON"),k.Value()!=0)){
                k.Assign(1-k.Value());
                if(!Oasis(a.id)&&k.Value()!=0){
                    if(k.key=="bus3on"&&p.turbo.housingRadiationEfficiency==0)p.turbo.housingRadiationEfficiency=.002f;
                    if(k.key=="bus4on"&&p.converter.housingRadiationEfficiency==0)p.converter.housingRadiationEfficiency=.002f;
                    if(k.key=="bus5on"&&p.transmission.caseRadiationEfficiency==0)p.transmission.caseRadiationEfficiency=.002f;
                }
                if(k.key=="c.turboEnabled"){RackModule(L"Alimentation");solo_=-1;}
                return;
            }
        }else{
            if(draw){
                DrawParameterSlider(r,k.label,k.Position(),val(k.Value(),digits));
                DrawText(val(k.low,digits)+L"     —     "+val(k.high,digits),box(r.left,r.bottom+4,453,25),fontSmall_.Get(),brushMuted_.Get());
            }
            drag(r,i,k.Position());
        }
    }
    if(Devil(a.id)){
        if(button(box(1700,215,76,43),L"−")){a.Resize(c.cylinderCount-1);return;}
        if(button(box(1788,215,76,43),L"+")){a.Resize(c.cylinderCount+1);return;}
    }
    for(int i=0;i<c.cylinderCount;i++){
        auto r=box(1400+78.f*(i%6),272+61.f*(i/6),68,52);
        if(c.cylinderCount==1){if(draw)DrawText(L"1",r,fontTitle_.Get(),brushText_.Get());}
        else if(button(r,std::to_wstring(a.Cylinder(i)))){a.SwapSlot(i);return;}
    }
    const int lanes=int(sources.size());
    for(int i=0;i<lanes;i++){
        auto [id,label]=sources[i];
        if(button(box(1400+118.f*(i%4),736+58.f*(i/4),111,49),label,id==solo_)){
            solo_=id==solo_?-1:id;
            if(solo_>=0&&!Oasis(a.id)){
                if((id==3&&p.turbo.housingRadiationEfficiency==0)||
                   (id==4&&p.converter.housingRadiationEfficiency==0)||
                   (id==5&&p.transmission.caseRadiationEfficiency==0)){
                    studioNote_=L"Niveau à zéro · monter le rayonnement dans Turbo ou Boîte";
                    RackModule(id==3?L"Turbo":L"Boîte");
                }
            }
            return;
        }
    }
    if(draw){
        DrawText(c.cylinderCount==1?L"Monocylindre":L"Cliquer pour permuter avec le suivant",box(1400,404,461,30),fontBody_.Get(),brushMuted_.Get());
        const bool curve=section.name==L"Banc"&&reprise_<0;
        DrawText(curve?L"COUPLE DU BANC    /    Nm":solo_<0?L"SORTIE    /    L + R":L"SOLO    /    L + R",box(1400,466,456,36),fontHeader_.Get(),brushBronze_.Get());
        if(curve){
            auto dot=[&](float rpm){
                return D2D1::Point2F(1402+464*rpm/c.redlineRpm,
                    627-120*simulation_.TorqueAtRpm(rpm)/c.peakTorqueNm);
            };
            for(int i=1;i<=96;i++)DrawLine(dot(c.redlineRpm*(i-1)/96),dot(c.redlineRpm*i/96),brushBronze_.Get(),2);
            renderTarget_->FillEllipse(D2D1::Ellipse(dot(std::min(frame_.rpm,c.redlineRpm)),5,5),brushGreen_.Get());
        }else{
        auto wave=audio_.Waveform();
        DrawLine({1402,568},{1866,568},brushGrid_.Get());
        for(int i=1;i<int(wave.size());i++){
            float xx=1402+464.f*i/float(wave.size());
            DrawLine({xx-464.f/float(wave.size()),568-72*wave[i-1]},{xx,568-72*wave[i]},brushBlue_.Get());
        }
        }
        DrawText(L"Master    /    "+level(m.masterPeak)+L" dBFS",box(1400,640,464,37),fontTitle_.Get(),brushText_.Get());
        renderTarget_->FillRectangle(box(1400,685,464,16),brushGrid_.Get());
        float u=std::clamp(1+std::log10(std::max(m.masterPeak,.00001f))/3,0.f,1.f);
        renderTarget_->FillRectangle(box(1400,685,464*u,16),m.masterPeak>=.99f?brushRed_.Get():brushGreen_.Get());
        DrawText(Devil(a.id)&&p.isolated?L"Bloc seul · désactiver dans Bloc pour ouvrir la ligne":L"SOLO   /   recliquer pour revenir au mix",box(1400,697,460,28),fontSmall_.Get(),brushMuted_.Get());
    }
    if(button(box(29,896,185,39),L"Relâcher")){studioGas_=studioBrake_=0;reprise_=-1;}
    if(button(box(225,896,175,39),L"À plat"))studioGrade_=studioDyno_=0;
    if(button(box(411,896,185,39),L"Arrêt 0")){
        studioGas_=studioBrake_=0;reprise_=-1;a.Start(simulation_);audio_.Publish(a.Solo(solo_),Capture(simulation_),true);
    }
    if(button(box(607,896,182,39),L"M   Muet",audio_.Parameters().muted))audio_.ToggleMute();
    if(button(box(800,896,189,39),L"F5   Console")){RackModule(L"Console");return;}
    if(button(box(1001,896,166,39),L"F4   Banc")){RackModule(L"Banc");return;}
    if(Devil(a.id)&&button(box(1180,896,303,39),reprise_>=0?L"Arrêter":a.id==VehiclePreset::Cobra?L"Passage 4   /   5,5 s":L"Reprise   /   25 s",reprise_>=0)){
        reprise_=reprise_>=0?-1:0;studioGas_=studioBrake_=0;
    }
    if(button(box(1495,896,240,39),L"F8    Câblage")){OpenLoom(true);return;}
    if(button(box(1747,896,139,39),L"F11"))ToggleFullscreen();
    const float values[]={studioGas_,studioBrake_,(studioGrade_+10)/20,studioDyno_/6000,(p.masterTrimDb+40)/60};
    const wchar_t* labels[]={L"GAZ   RT / W",L"FREIN   LT / S",L"PENTE",L"FREIN DU BANC",L"MASTER"};
    const std::wstring units[]={val(100*frame_.throttle)+L" %",val(100*simulation_.State().brake)+L" %",val(studioGrade_,1)+L" %",val(studioDyno_)+L" N",val(p.masterTrimDb,1)+L" dB"};
    for(int i=0;i<5;i++){
        if(draw)DrawParameterSlider(foot(i),labels[i],values[i],units[i]);
        drag(foot(i),100+i,values[i]);
    }
    if(draw){
        DrawText(audio_.IsAvailable()?studioNote_:L"Sortie audio indisponible",box(44,1026,935,36),fontBody_.Get(),brushBronze_.Get());
        DrawText(L"Maj + glisser   Précision ×10      F2   Bloc      F4   Banc      F5   Console      F6   Banque",box(1040,1026,832,36),fontBody_.Get(),brushMuted_.Get());
    }
}
}
