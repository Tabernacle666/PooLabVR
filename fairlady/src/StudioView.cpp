#include "FairladyApp.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace fairlady {
namespace {
using Rect=D2D1_RECT_F;
Rect box(float x,float y,float w,float h){return D2D1::RectF(x,y,x+w,y+h);}
std::wstring fmt(float n,int places=0){
    std::wostringstream o;o<<std::fixed<<std::setprecision(places)<<n;return o.str();
}
float logLevel(float x){return 20*std::log10(std::max(.00001f,x));}
std::wstring dbText(float x){return x<.0001f?L"−∞":fmt(logLevel(x),1);}
Rect panelControl(int i){return box(50+619.f*(i%2),360.f+115*(i/2),548,22);}
Rect consoleControl(int i,int j){
    const float x=46+234.f*i;
    return j==0?box(x+64,403,47,220):box(x,707+70.f*(j-1),188,16);
}
Rect foot(int i){return box(44+i*366.f,970,328,24);}
}
void FairladyApp::OpenStudio(bool diesel){
    activeView_=AppView::Studio;
    studioGas_=studioBrake_=studioGrade_=studioDyno_=studioClock_=0;
    studioPage_=0;studioDrag_=labDrag_=-1;reprise_=-1;useB_=false;
    rig_={studio::Factory(diesel),{}};
    alternate_=rig_.rig;
    studioNote_=L"A et B identiques   ·   Déposer une fiche .flrig ici";
    audio_.PublishStudio(rig_,true);
}
void FairladyApp::LeaveStudio(){
    audio_.Silence();
    studioDrag_=labDrag_=-1;reprise_=-1;simulation_.StopEngine();studioNote_.clear();
    activeView_=AppView::Bank;
}
void FairladyApp::StudioFile(bool save){
    auto path=userLibrary_.Root()/L"Studio"/
        (std::wstring(rig_.rig.diesel?L"Ford66-":L"WRX02-")+(useB_?L"B.flrig":L"A.flrig"));
    if(save){
        studioNote_=studio::Save(path,rig_.rig)?L"Enregistré   ·   "+path.filename().wstring():L"Échec de l’écriture";
    }else{
        studio::Spec tmp;
        if(!studio::Load(path,tmp,studioNote_))return;
        if(tmp.diesel!=rig_.rig.diesel){studioNote_=L"Famille différente";return;}
        rig_.rig=tmp;
        studioNote_=L"Chargé   ·   "+path.filename().wstring();
    }
}
void FairladyApp::StudioDrag(float x,float y){
    if(studioDrag_<0)return;
    auto norm=[&](Rect r){
        const float w=r.right-r.left;
        return std::clamp(studioFine_?studioStartValue_+(x-studioStartX_)/w*.1f:(x-r.left)/w,0.f,1.f);
    };
    auto& s=rig_.rig;
    if(studioDrag_>=100){
        int i=studioDrag_-100;
        float n=norm(foot(i));
        if(i==0){studioGas_=n;studioBrake_=0;}
        if(i==1){studioBrake_=n;studioGas_=0;}
        if(i==2)studioGrade_=std::abs(n-.5f)<.02f?0.f:20*n-10;
        if(i==3)studioDyno_=n*6000;
        if(i==4)s.master=36*n-24;
    }else if(studioDrag_>=20){
        int i=(studioDrag_-20)/4,j=(studioDrag_-20)%4;
        auto& t=s.strips[i];const auto r=consoleControl(i,j);
        float n=norm(r);
        if(j==0)t.gain=studioFine_?std::clamp(studioStartValue_-(y-studioStartY_)*7.2f/(r.bottom-r.top),-60.f,12.f):
            12-72*std::clamp((y-r.top)/(r.bottom-r.top),0.f,1.f);
        if(j==1)t.pan=!studioFine_&&std::abs(n-.5f)<.03f?0:2*n-1;
        if(j==2)t.hp=std::min(500.f,15*std::pow(500.f/15,n));
        if(j==3)t.lp=std::min(20000.f,600*std::pow(20000.f/600,n));
    }else{
        auto list=studio::Controls(s,studioPage_==8?7:studioPage_);
        if(studioDrag_<int(list.size()))list[studioDrag_].Set(norm(panelControl(studioDrag_)));
    }
}
void FairladyApp::StudioScreen(bool draw,float x,float y){
    auto& s=rig_.rig;const auto& m=rig_.state;
    const auto meter=audio_.StudioLevels();
    const auto hit=[&](Rect r){return !draw&&x>=r.left&&x<=r.right&&y>=r.top&&y<=r.bottom;};
    const auto button=[&](Rect r,const std::wstring& text,bool active=false){
        if(draw)DrawRoundedButton(r,text,true,active);
        return hit(r);
    };
    const auto drag=[&](Rect r,int i){
        r.top-=8;r.bottom+=8;
        if(!hit(r))return;
        studioDrag_=i;
        studioFine_=(GetKeyState(VK_SHIFT)&0x8000)!=0;
        if(studioFine_){
            studioStartX_=x;studioStartY_=y;
            if(i>=100){
                const float values[]={studioGas_,studioBrake_,(studioGrade_+10)/20,studioDyno_/6000,(s.master+24)/36};
                studioStartValue_=values[i-100];
            }else if(i>=20){
                const auto& t=s.strips[(i-20)/4];
                const float values[]={t.gain,(t.pan+1)*.5f,std::log(t.hp/15)/std::log(500.f/15),std::log(t.lp/600)/std::log(20000.f/600)};
                studioStartValue_=values[(i-20)%4];
            }else studioStartValue_=studio::Controls(s,studioPage_==8?7:studioPage_)[i].Pos();
        }
        SetCapture(hwnd_);StudioDrag(x,y);
    };
    if(draw){
        DrawText(L"FAIRLADY   /   STUDIO",box(30,23,304,48),fontTitle_.Get(),brushBronze_.Get());
        DrawPanel(box(24,84,1872,99));
    }
    if(button(box(325,14,190,52),L"FORD  6,6  TD",s.diesel)){if(!s.diesel)OpenStudio(true);return;}
    if(button(box(523,14,190,52),L"WRX  2,0  T",!s.diesel)){if(s.diesel)OpenStudio(false);return;}
    for(int i=0;i<2;i++)if(button(box(759+70.f*i,14,62,52),i?L"B":L"A",int(useB_)==i)){
        if(int(useB_)!=i){std::swap(s,alternate_);useB_=!useB_;}
        return;
    }
    if(button(box(905,14,130,52),useB_?L"B → A":L"A → B")){
        alternate_=s;studioNote_=L"Copie vers l’autre mémoire";return;
    }
    if(button(box(1060,14,136,52),L"Sauver")){StudioFile(true);return;}
    if(button(box(1205,14,136,52),L"Charger")){StudioFile(false);return;}
    if(button(box(1350,14,150,52),L"Dossier")){
        const auto folder=userLibrary_.Root()/L"Studio";
        std::error_code ec;std::filesystem::create_directories(folder,ec);
        if(!ec)ShellExecuteW(hwnd_,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        return;
    }
    if(button(box(1509,14,156,52),L"Origine")){s=studio::Factory(s.diesel);studioNote_=L"Référence restaurée";return;}
    if(button(box(1674,14,216,52),L"F6    BANQUE")){LeaveStudio();return;}
    if(draw){
        auto readout=[&](int i,const wchar_t* label,std::wstring value){
            float xx=49+205.f*i;
            DrawText(label,box(xx,96,197,23),fontSmall_.Get(),brushMuted_.Get());
            DrawText(value,box(xx,120,199,51),fontTitle_.Get(),brushText_.Get());
        };
        readout(0,s.diesel?L"6 EN LIGNE  /  DIESEL":L"BOXER 4  /  ESSENCE",fmt(m.rpm)+L" tr/min");
        readout(1,s.automatic?L"AT545  /  GLISSEMENT":L"5MT  /  EMBRAYAGE",std::to_wstring(m.gear)+L"     "+fmt(100*(s.automatic?m.slip:m.clutch))+L" %");
        readout(2,L"VITESSE",fmt(m.speed*3.6f,1)+L" km/h");
        readout(3,L"COUPLE NET",fmt(m.torque)+L" Nm");
        readout(4,L"PUISSANCE",fmt(m.torque*m.rpm/9549,1)+L" kW");
        readout(5,L"SURALIMENTATION",fmt(m.boost,2)+L" bar");
        readout(6,L"ALIMENTATION",fmt(m.fuel,1)+L" g/s");
        readout(7,L"CRÊTE  /  dBFS",dbText(meter.output));
        readout(8,L"RÉDUCTION  /  dB",fmt(meter.maxReduction,1));
    }
    const int tabs=s.diesel?9:8;
    const float tabWidth=1872.f/tabs;
    for(int j=0;j<tabs;j++){
        int i=j==tabs-1?7:j==7?8:j;
        auto text=i==8?std::wstring(L"8     Injection"):i==7?std::wstring(L"F5    CONSOLE"):std::to_wstring(i+1)+L"     "+studio::pages[i];
        if(button(box(24+j*tabWidth,199,tabWidth-8,61),text,studioPage_==i)){studioPage_=i;return;}
    }
    if(studioPage_==7){
        for(int i=0;i<8;i++){
            float xx=27+i*234.f;
            auto& t=s.strips[i];
            auto fader=consoleControl(i,0);
            if(draw){
                DrawPanel(box(xx,280,226,607),4,t.solo);
                DrawText(i==studio::Tail&&s.tap?(s.tap==1?L"Collecteur":s.tap==2?L"Turbine":L"Avant pot"):studio::labels[i],box(xx+16,294,200,33),fontTitle_.Get(),t.mute?brushMuted_.Get():brushText_.Get());
                DrawText(fmt(t.gain,1)+L" dB",box(xx+16,380,190,23),fontBody_.Get(),brushBronze_.Get());
                renderTarget_->FillRectangle(fader,brushGrid_.Get());
                const float line=403+220*(12-t.gain)/72;
                renderTarget_->FillRectangle(box(fader.left-5,line-6,57,12),brushBronze_.Get());
                for(int d=12;d>=-60;d-=12){
                    float yy=403+220*(12-d)/72.f;
                    DrawText(std::to_wstring(d),box(xx+25,yy-8,43,20),fontSmall_.Get(),brushMuted_.Get());
                    DrawLine({xx+59,yy},{xx+77,yy},brushBorder_.Get());
                }
                const float pk=std::clamp((60+logLevel(meter.peak[i]))/60,0.f,1.f);
                const float rms=std::clamp((60+logLevel(meter.rms[i]))/60,0.f,1.f);
                renderTarget_->FillRectangle(box(xx+156,403,28,220),brushGrid_.Get());
                renderTarget_->FillRectangle(box(xx+156,623-220*rms,28,220*rms),brushGreen_.Get());
                renderTarget_->FillRectangle(box(xx+156,621-220*pk,28,3),brushText_.Get());
                DrawText(L"RMS "+dbText(meter.rms[i])+L"     PK "+dbText(meter.peak[i]),box(xx+16,642,207,31),fontSmall_.Get(),brushMuted_.Get());
                for(int k=1;k<=3;k++){
                    auto r=consoleControl(i,k);
                    float v=k==1?(t.pan+1)*.5f:k==2?std::log(t.hp/15)/std::log(500.f/15):std::log(t.lp/600)/std::log(20000.f/600);
                    const auto label=k==1?L"PAN":k==2?L"HP":L"LP";
                    DrawText(label,box(r.left,r.top-23,48,21),fontSmall_.Get(),brushMuted_.Get());
                    DrawText(k==1?fmt(t.pan,2):fmt(k==2?t.hp:t.lp)+L" Hz",box(r.left+65,r.top-23,120,21),fontSmall_.Get(),brushText_.Get(),DWRITE_TEXT_ALIGNMENT_TRAILING);
                    renderTarget_->FillRectangle(r,brushGrid_.Get());
                    renderTarget_->FillRectangle(box(r.left,r.top,188*v,16),brushBlue_.Get());
                }
            }
            if(button(box(xx+12,330,45,38),L"M",t.mute))t.mute=!t.mute;
            if(button(box(xx+62,330,45,38),L"S",t.solo))t.solo=!t.solo;
            if(button(box(xx+112,330,104,38),studio::routes[t.route]))t.route=(t.route+1)%5;
            for(int k=0;k<4;k++)drag(consoleControl(i,k),20+4*i+k);
        }
    }else{
        auto list=studio::Controls(s,studioPage_==8?7:studioPage_);
        auto base=studio::Factory(s.diesel);
        auto defaults=studio::Controls(base,studioPage_==8?7:studioPage_);
        if(draw){
            DrawPanel(box(24,280,1221,607));
            DrawPanel(box(1261,280,635,607));
            DrawText(L"PARAMÈTRES     /     DOC   constructeur       EST   estimation       MIX   écoute       *   modifié",
                box(50,294,1140,28),fontHeader_.Get(),brushBronze_.Get());
        }
        for(int i=0;i<int(list.size());i++){
            auto& k=list[i];auto r=panelControl(i);
            if(draw){
                const int n=k.high>=1000?1:k.high>=100?2:k.high>=10?2:3;
                bool published=(studioPage_==0&&(i<4||(s.diesel&&i==4)))||
                    (studioPage_==3&&i<(s.diesel?4:6))||
                    (studioPage_==6&&(i==5||i==(s.diesel?9:8)));
                std::wstring origin=published?L"DOC":studioPage_==5?L"MIX":L"EST";
                if(*k.value!=*defaults[i].value||(studioPage_==6&&s.rpm[i]!=base.rpm[i]))origin+=L" *";
                auto label=studioPage_==6?fmt(s.rpm[i])+L" tr/min":std::wstring(k.label);
                DrawParameterSlider(r,label,k.Pos(),fmt(*k.value,n)+L" "+k.unit);
                DrawText(origin,box(r.left+211,r.top-21,140,21),fontSmall_.Get(),brushBronze_.Get());
                DrawText(k.hint,box(r.left,r.bottom+9,368,28),fontBody_.Get(),brushMuted_.Get());
                DrawText(fmt(k.low,n)+L" – "+fmt(k.high,n),box(r.left+369,r.bottom+9,179,23),fontSmall_.Get(),brushMuted_.Get(),DWRITE_TEXT_ALIGNMENT_TRAILING);
            }
            drag(r,i);
        }
        if(draw){
            DrawText(L"COURBE NETTE    /    "+fmt(s.Litres(),2)+L" L",box(1291,304,569,42),fontTitle_.Get(),brushText_.Get());
            float maxNm=std::max(1.f,*std::max_element(s.torque.begin(),s.torque.end())*1.1f);
            auto px=[&](float rpm){return 1296+558*std::clamp(rpm/s.rpm.back(),0.f,1.f);};
            auto py=[&](float nm){return 535-177*std::clamp(nm/maxNm,0.f,1.f);};
            for(int i=0;i<=4;i++)DrawLine({1296,535-44.f*i},{1854,535-44.f*i},brushGrid_.Get());
            for(int i=1;i<10;i++)DrawLine({px(s.rpm[i-1]),py(s.torque[i-1])},{px(s.rpm[i]),py(s.torque[i])},brushBronze_.Get(),3);
            DrawLine({px(m.rpm),358},{px(m.rpm),535},brushMuted_.Get());
            renderTarget_->FillEllipse(D2D1::Ellipse({px(m.rpm),py(m.torque)},6,6),brushGreen_.Get());
            DrawText(L"Enveloppe    /    point vert = couple livré",box(1295,547,540,30),fontBody_.Get(),brushMuted_.Get());
            DrawText(studioPage_==1||studioPage_==2?L"Écoute sur la piste Sortie":L"Ordre    ·    cliquer pour permuter",box(1295,599,520,31),fontHeader_.Get(),brushText_.Get());
            DrawText(L"CONTACT    /    longueur estimée par pneu",box(1295,733,550,30),fontHeader_.Get(),brushBronze_.Get());
            DrawText(L"AV   "+fmt(s.Patch(0)*1000)+L" mm         AR   "+fmt(s.Patch(1)*1000)+L" mm",box(1295,771,559,45),fontTitle_.Get(),brushText_.Get());
            DrawText(fmt(m.rpm*s.Count()/120,1)+L" combustions/s     ·     "+fmt(m.speed*std::round(s.blocks)/(6.2831853f*s.radius))+L" pavés/s",box(1295,832,559,30),fontBody_.Get(),brushMuted_.Get());
        }
        if(studioPage_==1||studioPage_==2){
            const wchar_t* taps[]={L"Collecteur",L"Turbine",L"Avant pot",L"Sortie"};
            for(int i=0;i<4;i++)if(button(box(1295+141.f*i,642,134,54),taps[i],s.tap==(i+1)%4))s.tap=(i+1)%4;
        }else for(int i=0;i<s.Count();i++)if(button(box(1295+93.f*i,642,83,54),std::to_wstring(s.order[i])))
            std::swap(s.order[i],s.order[(i+1)%s.Count()]);
    }
    if(s.diesel&&studioPage_==8&&button(box(52,630,548,55),L"Copier A en B sans les quatre effets · gain R1")){
        if(useB_){std::swap(s,alternate_);useB_=false;}
        alternate_=s;alternate_.torsion=alternate_.branches=alternate_.lash=alternate_.rack=0;
        alternate_.master=-6;
        studioNote_=L"A · version courante     B · sans les quatre voies, gain initial";
    }
    if(button(box(29,896,205,39),s.outside?L"Extérieur":L"Habitacle",s.outside))s.outside=!s.outside;
    if(button(box(243,896,220,39),s.colour?L"Relief activé":L"Relief coupé",s.colour))s.colour=!s.colour;
    if(button(box(472,896,235,39),s.equal?L"Primaires égaux":L"Primaires de la fiche",s.equal))s.equal=!s.equal;
    if(button(box(716,896,176,39),studio::surfaces[s.ground]))s.ground=(s.ground+1)%3;
    if(button(box(901,896,145,39),L"Relâcher"))studioGas_=studioBrake_=0;
    if(button(box(1055,896,139,39),L"À plat"))studioGrade_=studioDyno_=0;
    if(button(box(1203,896,147,39),L"Arrêt 0")){rig_.state={};studioGas_=studioBrake_=0;audio_.PublishStudio(rig_,true);}
    if(button(box(1359,896,150,39),L"M   Muet",audio_.Parameters().muted))audio_.ToggleMute();
    if(button(box(1518,896,220,39),L"Effacer M / S"))for(auto& t:s.strips)t.mute=t.solo=false;
    if(button(box(1747,896,139,39),L"F8   Câbler")){OpenLoom(true);return;}
    if(draw){
        DrawParameterSlider(foot(0),L"GAZ   RT / W",m.pedal,fmt(100*m.pedal)+L" %");
        DrawParameterSlider(foot(1),L"FREIN   LT / S",m.brake,fmt(100*m.brake)+L" %");
        DrawParameterSlider(foot(2),L"PENTE",(studioGrade_+10)/20,fmt(studioGrade_,1)+L" %");
        DrawParameterSlider(foot(3),L"FREIN DU BANC",studioDyno_/6000,fmt(studioDyno_)+L" N");
        DrawParameterSlider(foot(4),L"MASTER",(s.master+24)/36,fmt(s.master,1)+L" dB");
        DrawText(audio_.IsAvailable()?studioNote_:L"Sortie audio indisponible",box(44,1026,851,32),fontBody_.Get(),brushBronze_.Get());
        DrawText(L"Maj + glisser   Précision ×10      F4   Couple      F5   Console      F6   Banque      Sauver avant de changer de modèle",box(906,1026,1000,36),fontBody_.Get(),brushMuted_.Get());
    }
    for(int i=0;i<5;i++)drag(foot(i),100+i);
}
}
