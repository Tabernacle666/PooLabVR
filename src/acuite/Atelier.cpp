#include "Rendu.h"
#include <xinput.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <filesystem>
#include <fstream>
#include <memory>
namespace OASIS {
void DiagnosticLine(const char* text) noexcept { OutputDebugStringA(text); }
}
namespace Relief {
namespace fs=std::filesystem;
enum Button : unsigned { Oui=1,Non=2,Doute=4,Encore=8,Avant=16,Suite=32,Menu=64,Centre=128 };
unsigned buttons(const OASIS::InputSystem& in){
    unsigned b=0;
    auto bind=[&](bool active,Button k){if(active)b|=k;};
    auto touch=[&](const char* key,int hand,Button k){
        auto id=in.FindPhysicalControl(key);
        bind(id&&in.LastPhysical().State(id).down[hand],k);
    };
    touch("primary_click",1,Oui);touch("secondary_click",1,Non);
    touch("primary_click",0,Doute);touch("secondary_click",0,Encore);
    touch("thumbstick_click",0,Avant);touch("thumbstick_click",1,Suite);
    touch("menu_click",0,Menu);
    // Never spend a presentation polling absent XInput devices.
    static bool connected[XUSER_MAX_COUNT]{};
    static ULONGLONG nextScan{};
    auto now=GetTickCount64();
    bool scan=now>=nextScan;
    if(scan)nextScan=now+1000;
    for(DWORD i=0;i<XUSER_MAX_COUNT;++i){
        if(!connected[i]&&!scan)continue;
        XINPUT_STATE state{};
        connected[i]=XInputGetState(i,&state)==ERROR_SUCCESS;
        if(!connected[i])continue;
        auto k=state.Gamepad.wButtons;
        bind(k&XINPUT_GAMEPAD_A,Oui);bind(k&XINPUT_GAMEPAD_B,Non);
        bind(k&XINPUT_GAMEPAD_X,Doute);bind(k&XINPUT_GAMEPAD_Y,Encore);
        bind(k&(XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_LEFT_SHOULDER),Avant);
        bind(k&(XINPUT_GAMEPAD_DPAD_RIGHT|XINPUT_GAMEPAD_RIGHT_SHOULDER),Suite);
        bind(k&XINPUT_GAMEPAD_START,Menu);bind(k&XINPUT_GAMEPAD_BACK,Centre);
    }
    return b;
}
void speak(int id){
    if(id<0)PlaySoundW(nullptr,nullptr,0);
    else PlaySoundW(MAKEINTRESOURCEW(100+id),GetModuleHandleW(nullptr),SND_RESOURCE|SND_ASYNC|SND_NODEFAULT);
}
struct Session {
    Study study{std::random_device{}()};
    Answer current{};
    fs::path file;
    std::string display;
    enum Stage{Welcome,Compare,Decide,Paused,Thanks} stage=Welcome,beforePause=Welcome;
    bool dirty=true,done=false,started=false;
    unsigned held{};
    XrTime last{};
    double elapsed{};
    float focal{};
    int shown{};
    bool bothSeen{};
    XMMATRIX anchor=XMMatrixIdentity();
    Renderer& r;
    explicit Session(Renderer& renderer):r(renderer){
        std::wstring module(32768,0);
        auto n=GetModuleFileNameW(nullptr,module.data(),DWORD(module.size()));
        if(!n||n==module.size())Fail("Chemin de l'atelier");
        module.resize(n);
        auto root=fs::path(module).parent_path();
        while(!root.empty()&&root!=root.root_path()&&root.filename()!=L"build")root=root.parent_path();
        if(root.filename()!=L"build")root=fs::path(module).parent_path();
        auto dir=root.parent_path()/L".oasis-local";
        fs::create_directories(dir);
        SYSTEMTIME t{};GetLocalTime(&t);wchar_t name[96];
        swprintf(name,std::size(name),L"acuite-%04d%02d%02d-%02d%02d%02d-%u.txt",
            t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,study.seed);
        file=dir/name;
    }
    void save(){
        auto tmp=file;tmp+=L".tmp";
        std::ofstream out(tmp,std::ios::binary);
        out<<"\xef\xbb\xbf"<<study.report(!study.next())<<"\n"<<display;
        if(auto* sha=std::getenv("OASIS_SOURCE_REVISION"))out<<"Révision "<<sha<<"\n";
        out.close();
        if(!out||!MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING))
            Fail("Impossible d'enregistrer le bilan dans .oasis-local");
    }
    void open(){
        speak(-1);
        if(!started)return;
        save();
        if(INT_PTR(ShellExecuteW(nullptr,L"open",file.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            MessageBoxW(nullptr,file.c_str(),L"Bilan enregistré",MB_OK);
    }
    void panel(){
        if(!dirty||stage==Compare)return;
        dirty=false;
        auto count=std::to_wstring(study.log.size());
        if(stage==Welcome){
            std::wstring rev;
            if(auto* hash=std::getenv("OASIS_SOURCE_REVISION"))
                for(size_t k=0;k<7&&hash[k];++k)rev.push_back(wchar_t(hash[k]));
            r.art.paint(L"Acuité 4   ·   500 × 500 m   ·   seuil 4 m   ·   "+rev,L"B  Invisible      X  Visible sans importance      A  Marquant",
            L"A  Commencer    ·    Menu  Pause     ·     Y  Réécouter",0,false);
        }
        if(stage==Paused)r.art.paint(L"Pause   ·   "+count+L" réponses",L"A  Continuer      ·      B  Terminer et ouvrir le bilan",
            L"X  Recentrer     ·     Y  Réécouter",0,false);
        if(stage==Thanks)r.art.paint(L"Merci !",count+L" réponses enregistrées",L"Ton bilan va s’ouvrir sur le PC.",0,false);
        if(stage==Decide)r.art.paint(L"La différence de relief compte-t-elle ?",L"Essai "+std::to_wstring(study.log.size()+1)+L" / 24"+
            (current.reply==Pending?L"   ·   Prends ton temps":L"   ·   Suivant pour confirmer"),
            L"← / clic G   Précédent       → / clic D   Suivant       Menu   Pause",current.reply,true);
        r.updatePanel();
    }
    void enter(Stage s,int voice){
        stage=s;dirty=true;elapsed=0;speak(voice);
    }
    int prompt()const{
        return current.trial.side()?(study.log.size()%2?3:1):(study.log.size()%2?7:2);
    }
    void compare(bool voice){
        shown=0;bothSeen=current.trial.side();
        enter(Compare,voice?prompt():-1);
    }
    void load(Answer a){
        current=a;r.scenes(a.trial);
        current.treeCount=r.planting[0].size();current.triangleCount=r.treeTriangles;
        // Guide the first two encounters with each format. Y brings back the
        // spoken question whenever wanted, without spending another question.
        auto previous=std::count_if(study.log.begin(),study.log.end(),[&](auto& entry){
            return entry.trial.side()==a.trial.side();
        });
        compare(previous<2);
    }
    void center(const OASIS::XRFrame& f){
        auto m=OASIS::Matrix(f.input.head);
        auto z=m.r[2];
        anchor=XMMatrixRotationY(atan2f(XMVectorGetX(z),XMVectorGetZ(z)))*XMMatrixTranslationFromVector(m.r[3]);
    }
    void handle(unsigned k,const OASIS::XRFrame& f){
        if(stage==Thanks)return;
        if((k&Centre)||(stage==Paused&&(k&Doute))){
            center(f);
            if(stage==Compare||stage==Decide){++current.restarts;compare(false);}
            return;
        }
        if(stage==Paused){
            if(k&Non)enter(Thanks,6);
            else if(k&(Menu|Oui|Suite)){
                if(beforePause==Compare){++current.restarts;compare(false);}
                else if(beforePause==Decide)enter(Decide,-1);
                else enter(Welcome,0);
            }
            else if(k&Encore)speak(4);
            return;
        }
        if(k&Menu){beforePause=stage;enter(Paused,4);return;}
        if(stage==Welcome){
            if(k&(Suite|Oui))load(Answer{*study.next()});
            else if(k&Encore)speak(0);
            return;
        }
        if((k&Avant)&&!study.log.empty()){
            auto a=study.log.back();study.log.pop_back();save();
            ++a.replays;load(a);return;
        }
        if(k&Encore){++current.replays;compare(true);return;}
        if(stage==Compare){
            if(!bothSeen||!(k&(Oui|Non|Doute|Suite)))return;
            enter(Decide,-1);
            if(k&Suite)return;
        }
        if(stage!=Decide)return;
        auto reply=(k&Oui)?Yes:(k&Non)?No:(k&Doute)?Unsure:Pending;
        if(reply!=Pending){
            if(current.decisionSeconds<0)current.decisionSeconds=current.seconds;
            if(current.reply!=Pending&&current.reply!=reply)++current.edits;
            current.reply=reply;dirty=true;
        }else if((k&Suite)&&current.reply!=Pending){
            study.log.push_back(current);save();
            if(auto t=study.next())load(Answer{*t});else enter(Thanks,6);
        }
    }
    void observe(const OASIS::XRFrame& f,double dt){
        for(unsigned i=0;i<f.viewCount;++i)for(int j=0;j<(current.trial.side()?2:1);++j){
            auto inv=XMMatrixInverse(nullptr,r.placement(anchor,current.trial,j));
            auto p=XMVector3TransformCoord(XMLoadFloat3(&f.eyes[i]),inv);
            double d=XMVectorGetX(XMVector3Length(p));
            if(d<=0)continue;
            double angle=asin(std::clamp(XMVectorGetY(p)/d,-1.,1.))*180/pi;
            current.nearEye=std::min(current.nearEye,d);current.farEye=std::max(current.farEye,d);
            current.lowAngle=std::min(current.lowAngle,angle);current.highAngle=std::max(current.highAngle,angle);
        }
        ++current.frames;
        if(dt>1.5e-9*f.displayPeriod)++current.gaps;
    }
    void suspend(){
        if(last){speak(-1);last=0;}
    }
    void frame(OASIS::XR& xr,OASIS::XRFrame& f,const OASIS::InputSystem& in){
        if(!f.input.focused){
            suspend();
            if(!started)center(f);
            // Submit a neutral stereo image while waiting for OpenXR focus.
            r.draw(xr,f,anchor,current.trial,-1,0,false);return;
        }
        unsigned b=buttons(in);
        if(!last){
            held=b;
            if(!started){
                center(f);started=true;
                auto& eye=f.fov[0];
                focal=float(xr.Width())/(tanf(eye.angleRight)-tanf(eye.angleLeft));
                std::ostringstream meta;
                meta<<"OpenXR par œil "<<xr.Width()<<" × "<<xr.Height()<<"   cible "<<f.headsetTargetHz
                    <<" Hz   focale de diagnostic "<<focal<<" px   écartement rendu "<<f.immersionObservation.renderedMm<<" mm\n";
                display=meta.str();save();
            }else if(stage==Compare)++current.restarts;
            if(stage==Compare)compare(false);
            else enter(stage,stage==Welcome?0:stage==Paused?4:stage==Thanks?6:-1);
        }
        double dt=last?(f.displayTime-last)*1e-9:0;
        last=f.displayTime;elapsed+=dt;
        if(stage==Compare||stage==Decide)current.seconds+=dt;
        handle(b&~held,f);held=b;
        int view=-1;
        // Same total viewing time as the first protocol. The original
        // response card has its own stage, never composed over either mesh.
        constexpr double interval=1.5;
        if(stage==Compare&&elapsed>=4*interval)enter(Decide,-1);
        if(stage==Compare){
            int now=current.trial.side()?0:int(fmod(elapsed,2*interval)>=interval);
            if(now!=shown){++current.switches;bothSeen=true;shown=now;}
            view=shown;
            observe(f,dt);
        }
        if(stage==Thanks&&elapsed>=7.2)done=true;
        panel();r.draw(xr,f,anchor,current.trial,view,float(elapsed),stage!=Compare);
        if(view>=0)current.exposed=r.exposed;
    }
};
int run(){
    OASIS::InputSystem in;
    Renderer renderer;OASIS::XR xr;
    xr.InitializeInstance({"OASIS Perception","OASIS",1},in);
    renderer.init(xr);
    Session session(renderer);
    const float farPlane=session.study.farPlane();
    auto frame=std::make_unique<OASIS::XRFrame>();
    while(!session.done){
        xr.PollEvents();if(xr.ExitRequested())break;
        if(!xr.Running()){session.suspend();Sleep(10);continue;}
        auto& f=*frame;
        if(!xr.BeginFrame(f))continue;
        if(f.render){
            f.input.farClipMeters=std::max(f.input.farClipMeters,farPlane);
            xr.LocateLate(f);
        }
        if(f.render&&f.tracked&&f.headValid&&xr.AcquireSwapchains(f))session.frame(xr,f,in);
        else session.suspend();
        xr.EndFrame(f);
    }
    session.open();return 0;
}
}
int WINAPI WinMain(HINSTANCE,HINSTANCE,LPSTR,int){
    try{return Relief::run();}
    catch(const std::exception& error){OASIS::Fail(error.what());}
}
