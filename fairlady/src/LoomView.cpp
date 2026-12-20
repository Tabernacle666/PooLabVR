#include "FairladyApp.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace fairlady {
namespace {
using namespace wiring;
auto rect(float x,float y,float w,float h){return D2D1::RectF(x,y,x+w,y+h);}
bool hit(float x,float y,D2D1_RECT_F r){return x>=r.left&&x<=r.right&&y>=r.top&&y<=r.bottom;}
std::wstring num(float x,int decimals=0){
    std::wostringstream s;s<<std::fixed<<std::setprecision(decimals)<<x;return s.str();
}
}
void FairladyApp::OpenLoom(bool importCard){
    if(importCard){
        undoLoom_=loom_;canUndo_=true;autoWire_=true;
        if(activeView_==AppView::Studio){
            int i=rig_.rig.diesel?0:1;
            auto edited=Source::Stock(i);edited.spec=rig_.rig;loom_.Populate(i,&edited);
        }else{
            auto& patch=patches_[slot_];
            int i=int(std::find(std::begin(cards),std::end(cards),patch.id)-std::begin(cards))+2;
            if(i>=stocks)return;
            auto edited=Source::Stock(i);edited.patch=patch;loom_.Populate(i,&edited);
        }
    }
    audio_.Silence();activeView_=AppView::Loom;
    labDrag_=studioDrag_=loomDrag_=send_=-1;
    loomTab_=part_=loomPage_=fitMode_=0;
    studioClock_=studioBrake_=studioGas_=studioGrade_=studioDyno_=0;reprise_=-1;
    studioNote_=L"Choisir une pièce puis sa provenance. F2 règle la pièce, F5 ouvre la matrice.";
    Rewire();
}
void FairladyApp::Rewire(bool restart){
    try{
        auto p=std::make_shared<Program>(loom_);
        restart=restart||!compiled_||p->ready!=compiled_->ready||p->stages.size()!=compiled_->stages.size();
        if(restart)workbench_.Reset(*p);
        compiled_=std::move(p);audio_.PublishLoom(compiled_,workbench_.clock,restart);
    }catch(const std::exception&){
        compiled_.reset();audio_.Silence();studioNote_=L"Réglage invalide · Annuler pour revenir au montage précédent";
    }
}
void FairladyApp::LoomDrag(float x){
    float u=(GetKeyState(VK_SHIFT)&0x8000)?loomDragValue_+(x-loomClick_)/loomDragWidth_*.1f:(x-loomDragX_)/loomDragWidth_;
    u=std::clamp(u,0.f,1.f);
    switch(loomDrag_){
        case 200:studioGas_=u;return;
        case 201:studioBrake_=u;return;
        case 202:studioGrade_=std::abs(u-.5f)<.012f?0:20*u-10;return;
        case 203:studioDyno_=6000*u;return;
        case 204:loom_.trim=60*u-48;break;
        case 205:
            if(send_<0||send_>=int(loom_.cords.size()))return;
            loom_.cords[send_].gain=72*u-60;break;
        default:{
            auto& part=loom_.parts[part_];
            if(part.stock<0||loomDrag_<0)return;
            auto s=part.Resolve(part_);
            auto knobs=s.Controls(part_);
            if(loomDrag_>=int(knobs.size()))return;
            auto& k=knobs[loomDrag_];auto& v=part.values.at(k.key);
            k.Move(u);float next=k.Value();
            if(k.key.starts_with("order")){
                for(auto& [key,n]:part.values)if(key.starts_with("order")&&n==next){n=v;break;}
            }
            if(k.key.starts_with("rpm")){
                int j=k.key.back()-'0';
                if(j>0)next=std::max(next,s.spec.rpm[j-1]+1);
                if(j<9)next=std::min(next,s.spec.rpm[j+1]-1);
                if(next<k.low||next>k.high)return;
            }
            v=next;break;
        }
    }
    Rewire(false);
}
void FairladyApp::LoomScreen(bool draw,float x,float y){
    auto label=[&](float left,float top,float width,const std::wstring& text,bool hi=false){
        if(draw)DrawText(text,rect(left,top,width,32),fontBody_.Get(),hi?brushBronze_.Get():brushText_.Get());
    };
    auto button=[&](float left,float top,float width,float height,const std::wstring& title,bool active=false,bool enabled=true){
        auto r=rect(left,top,width,height);
        if(draw)DrawRoundedButton(r,title,enabled,active);
        return !draw&&enabled&&hit(x,y,r);
    };
    auto remember=[&](){undoLoom_=loom_;canUndo_=true;};
    auto refit=[&](){
        if(autoWire_)loom_.Direct();
        loomPage_=0;send_=-1;Rewire();
        studioNote_=autoWire_?L"Branchement direct · ouvrir F5 pour choisir chaque destination":L"Câbles conservés · vérifier les entrées dans F5";
    };
    auto slider=[&](int n,float left,float top,float width,const std::wstring& title,float pos,const std::wstring& value){
        auto r=rect(left,top,width,21);
        if(draw)DrawParameterSlider(r,title,pos,value);
        else if(hit(x,y,rect(left-4,top-9,width+8,38))){
            if(n<200||n>=204)remember();
            loomDrag_=n;loomDragX_=left;loomDragWidth_=width;loomClick_=x;loomDragValue_=pos;
            SetCapture(hwnd_);LoomDrag(x);return true;
        }
        return false;
    };
    if(draw)DrawText(L"CÂBLAGE LIBRE",rect(32,21,315,50),fontTitle_.Get(),brushBronze_.Get());
    if(button(337,15,189,52,L"Établi vide")){
        remember();loom_={};part_=fitMode_=loomTab_=0;autoWire_=true;refit();return;
    }
    if(button(535,15,153,52,L"Annuler",false,canUndo_)){
        std::swap(loom_,undoLoom_);autoWire_=false;refit();return;
    }
    if(button(716,15,67,52,L"−"))memory_=memory_==1?99:memory_-1;
    label(798,30,141,L"Mémoire  "+std::to_wstring(memory_),true);
    if(button(935,15,67,52,L"+"))memory_=memory_%99+1;
    auto folder=userLibrary_.Root()/L"Studio";
    auto path=folder/(L"Atelier-"+std::to_wstring(memory_)+L".flwire");
    if(button(1016,15,154,52,L"Sauver"))studioNote_=loom_.Save(path)?L"Montage vérifié · "+path.filename().wstring():L"Échec de sauvegarde";
    bool load=button(1179,15,154,52,L"Charger"),take=button(1342,15,154,52,L"Prélever");
    if(load||take){
        Board b;
        if(!Board::Load(path,b)){studioNote_=L"Mémoire vide ou invalide";return;}
        if(take&&b.parts[part_].stock<0){studioNote_=L"Pièce absente de cette mémoire";return;}
        remember();
        if(take)loom_.parts[part_]=b.parts[part_];
        else{loom_=std::move(b);autoWire_=false;}
        refit();studioNote_=(take?L"Pièce prélevée · ":L"Montage chargé · ")+path.filename().wstring();return;
    }
    if(button(1505,15,157,52,L"Dossier")){
        std::error_code ec;std::filesystem::create_directories(folder,ec);
        if(!ec)ShellExecuteW(hwnd_,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
    }
    if(button(1671,15,217,52,L"F6    Banque")){LeaveStudio();return;}
    for(int j=0;j<Slots;j++){
        float top=92.f+57*j;
        auto& part=loom_.parts[j];
        auto r=rect(29,top,453,51);
        if(!draw&&hit(x,y,r)){part_=j;loomPage_=fitMode_=0;if(loomTab_==2||part.stock<0)loomTab_=0;return;}
        if(draw){
            DrawPanel(r,4,j==part_);
            label(41,top+13,167,names[j],j==part_);
            label(207,top+13,271,(part.stock>=0&&!part.connected?L"×  ":std::wstring{})+Name(part.stock),part.Active());
        }
    }
    auto& part=loom_.parts[part_];
    bool installed=part.stock>=0;
    if(button(29,840,220,45,part.connected?L"Débrancher":L"Brancher",false,installed)){
        remember();part.connected=!part.connected;refit();return;
    }
    if(button(260,840,222,45,L"Retirer",false,installed)){remember();part={};loomTab_=0;refit();return;}
    const wchar_t* tabs[]={L"F4    Pièces",L"F2    Réglages",L"F5    Matrice"};
    for(int j=0;j<3;j++)if(button(505+262.f*j,92,250,51,tabs[j],loomTab_==j)){loomTab_=j;loomPage_=0;return;}
    if(button(1298,92,298,51,autoWire_?L"Câblage automatique":L"Câblage manuel",autoWire_)){
        remember();autoWire_=!autoWire_;refit();return;
    }
    if(button(1608,92,280,51,L"Connexions directes")){remember();loom_.Direct();send_=-1;Rewire(false);return;}
    if(loomTab_==0){
        const std::wstring modes[]={std::wstring(L"Pièce   /   ")+names[part_],L"Groupe moteur",L"Montage complet"};
        for(int j=0;j<3;j++)if(button(505+j*465.f,170,452,53,modes[j],fitMode_==j))fitMode_=j;
        label(510,241,1370,fitMode_==0?L"Choisir la provenance de la pièce sélectionnée. Prélever reprend ses réglages dans la mémoire indiquée.":
            fitMode_==1?L"Remplacer ensemble le bloc, l’alimentation, l’admission, le turbo et le collecteur. Garder les lignes et la voiture.":
            L"Charger toutes les pièces de la référence et rétablir son câblage direct.",true);
        for(int i=0;i<stocks;i++){
            bool available=fitMode_!=0||Board::Supports(part_,i);
            if(button(505+279.f*(i%5),284+90.f*(i/5),267,79,Name(i),fitMode_==0&&part.stock==i,available)){
                remember();
                if(fitMode_==0)loom_.Fit(part_,i);
                else if(fitMode_==1)loom_.LongBlock(i);
                else{loom_.Populate(i);autoWire_=true;}
                refit();return;
            }
        }
        label(511,752,1370,L"Bloc + alimentation + console pour le banc libre. Ajouter boîte, pont, pneus et châssis pour rouler.",true);
        for(int i=0;i<2;i++){
            auto& inlet=loom_.feed[i];
            const wchar_t* routes[]={L"Collecteur",L"Banc gauche",L"Banc droit",i?L"Sortie A":L"Sortie B"};
            label(511,807+48.f*i,150,i?L"Entrée B":L"Entrée A");
            for(int j=0;j<4;j++)if(button(682+j*303.f,796+48.f*i,294,41,routes[j],inlet==j,j!=3||loom_.feed[1-i]!=3)){
                remember();inlet=j;refit();return;
            }
        }
    }else if(loomTab_==1){
        label(512,177,745,std::wstring(names[part_])+L"     /     "+Name(part.stock),true);
        if(installed){
            auto src=part.Resolve(part_);
            auto knobs=src.Controls(part_);
            int pages=std::max(1,(int(knobs.size())+13)/14);loomPage_=std::min(loomPage_,pages-1);
            if(part_==Motor&&!src.Studio()&&Devil(src.patch.id)){
                int n=src.patch.drive.cylinderCount;
                label(1040,176,180,std::to_wstring(n)+L" cylindres");
                bool sub=button(1219,164,74,48,L"−",false,n>1),plus=button(1301,164,74,48,L"+",false,n<12);
                if(sub||plus){
                    remember();src.patch.Resize(n+(plus?1:-1));loom_.Fit(Motor,part.stock,&src);refit();return;
                }
            }
            if(button(1460,164,107,48,L"◀",false,loomPage_>0))--loomPage_;
            label(1615,176,129,std::to_wstring(loomPage_+1)+L" / "+std::to_wstring(pages));
            if(button(1760,164,125,48,L"▶",false,loomPage_+1<pages))++loomPage_;
            if(knobs.empty())label(512,273,1200,L"Pièce à caractéristiques fixes. Sélectionner une autre provenance dans Pièces.");
            for(int j=0;j<14;j++){
                int k=14*loomPage_+j;if(k>=int(knobs.size()))break;
                auto& control=knobs[k];float left=523+696.f*(j%2),top=268+89.f*(j/2);
                int digits=control.target.index()?0:control.high-control.low<.1f?6:control.high>200?1:3;
                if(slider(k,left,top,648,control.label,control.Position(),num(control.Value(),digits)))return;
                label(left,top+26,645,num(control.low,digits)+L"    —    "+num(control.high,digits));
            }
            label(512,851,1375,L"Maj + glisser   /   précision ×10     ·     Les positions d’allumage s’échangent automatiquement.",true);
        }else label(512,275,1310,L"Choisir la pièce dans F4 ou la prélever dans une mémoire.");
    }else{
        const auto in=loom_.Inputs(),out=loom_.Outputs();
        auto& links=loom_.cords;
        label(511,164,1370,L"Sources en lignes, entrées de console en colonnes. Cliquer pour relier ou débrancher. Les flèches sélectionnent un câble.",true);
        float width=1204.f/std::max(1,int(out.size()));
        for(int j=0;j<int(out.size());j++)label(686+j*width,207,width,pins[out[j]],true);
        if(in.empty()||out.empty())label(512,272,1300,L"Ajouter au moins un bloc et une console.");
        for(int i=0;i<int(in.size());i++){
            float top=244+36.f*i;
            label(510,top+4,168,pins[in[i]]);
            for(int j=0;j<int(out.size());j++){
                auto it=std::find_if(links.begin(),links.end(),[&](auto& c){return c.from==in[i]&&c.to==out[j];});
                bool on=it!=links.end();
                if(button(681+width*j,top,width-6,32,on?(it->invert?L"Ø  ":std::wstring{})+num(it->gain,1):L"·",on)){
                    remember();autoWire_=false;loom_.Connect(in[i],out[j]);
                    send_=int(links.size())-1;Rewire(false);return;
                }
            }
        }
        if(button(508,798,187,50,L"Tout retirer")){remember();links.clear();autoWire_=false;send_=-1;Rewire(false);return;}
        if(!links.empty()){
            int n=int(links.size());send_=std::clamp(send_,0,n-1);
            if(button(710,798,88,50,L"◀"))send_=(send_+n-1)%n;
            if(button(805,798,88,50,L"▶"))send_=(send_+1)%n;
            auto& c=links[send_];
            label(912,812,382,std::wstring(pins[c.from])+L"  →  "+pins[c.to],true);
            if(button(1300,798,132,50,L"Ø",c.invert)){remember();c.invert=!c.invert;autoWire_=false;Rewire(false);}
            if(slider(205,1460,821,412,L"Envoi", (c.gain+60)/72,num(c.gain,1)+L" dB")){autoWire_=false;return;}
            label(511,858,1365,L"Câble "+std::to_wstring(send_+1)+L" / "+std::to_wstring(n)+L"    ·    Les câbles orphelins restent en mémoire. Les voies muettes se règlent dans Console.");
        }
    }
    const auto& a=workbench_.clock.audio;
    if(compiled_&&compiled_->ready){
        float peak=audio_.Meters().masterPeak;
        label(37,910,1204,num(a.rpm)+L" tr/min     ·     "+num(a.speedMps*3.6f,1)+L" km/h     ·     "+(compiled_->rolling?L"R "+num(float(a.gear)):L"Banc libre")+
            L"     ·     "+num(a.engineTorqueNm)+L" Nm     ·     "+num(a.fuelFlowGps,1)+L" g/s     ·     "+
            (compiled_->cords.empty()?L"Aucun câble":peak>0?num(20*std::log10(peak),1)+L" dBFS":L"Silence"),true);
    }else{
        std::wstring missing=L"Banc arrêté   /   ";
        for(int i:{Motor,Metering,Desk})if(!loom_.On(i))missing+=std::wstring(names[i])+L"    ";
        label(37,910,1204,missing,true);
    }
    if(button(1231,900,155,41,L"Relâcher"))studioGas_=studioBrake_=0;
    if(button(1395,900,153,41,L"À plat"))studioGrade_=studioDyno_=0;
    if(button(1557,900,158,41,L"Arrêt 0")){studioGas_=studioBrake_=0;Rewire();}
    if(button(1724,900,164,41,L"M   Muet",audio_.Parameters().muted))audio_.ToggleMute();
    float values[]={studioGas_,studioBrake_,(studioGrade_+10)/20,studioDyno_/6000,(loom_.trim+48)/60};
    const wchar_t* labels[]={L"GAZ   RT / W",L"FREIN   LT / S",L"PENTE",L"FREIN DU BANC",L"SORTIE"};
    std::wstring units[]={num(a.throttle*100)+L" %",num(workbench_.clock.motion.brake*100)+L" %",num(studioGrade_,1)+L" %",num(studioDyno_)+L" N",num(loom_.trim,1)+L" dB"};
    for(int j=0;j<5;j++)if(slider(200+j,43+372.f*j,984,335,labels[j],values[j],units[j]))return;
    label(40,1028,1827,audio_.IsAvailable()?studioNote_:L"Sortie audio indisponible",true);
}
}
