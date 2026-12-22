#pragma once
#include "Bench.h"
#include "../maree/Seat.h"

namespace OASIS::Rubin {
struct Race {
    Course course;
    Ship player,ship;
    Bench bench;
    Seat seat;
    Input prev{};
    Console panel;
    enum Item {Drive,Palette,Background,Filter,Music,Scale,Glaze,FX,Trial,Restart,Quit,Count};
    int cursor{},palette{},filter=1;
    Quality options;
    bool menu=true,music=true,stick{},quit{},started{},dirty{},error{};
    float clock{},hz{};
    double last{};
    std::string message;
    std::filesystem::path folder;
    Quality quality()const{return bench.active?bench.quality():options;}
    float animation()const{return bench.active?bench.frame/120.f:clock;}
    int colors()const{return bench.active?0:palette;}
    void load(std::filesystem::path dir){
        folder=dir;
        std::ifstream in(folder/"rubin.cfg");
        int p,b,f,m,s,l; double record;
        if(in>>p>>b>>f>>m>>s>>l>>record&&p>=0&&p<4&&b>=0&&b<3&&f>=0&&f<4
            &&(s==70||s==85||s==100)&&(l==1||l==3)&&record>=0&&record<=433){
            palette=p;filter=f;music=m;options={s,b,l};player.best=record;
            int fx;
            if(in>>fx&&(fx==0||fx==4||fx==8||fx==16||fx==32))options.taps=fx;
        }
    }
    void save(){
        auto write=[&](const char* name,const std::string& data){
            auto dest=folder/name;
            auto temp=dest.string()+".tmp";
            std::ofstream out(temp);
            out<<data;out.close();
            if(!out||std::rename(temp.c_str(),dest.c_str())!=0)error=true;
        };
        if(dirty){
            std::ostringstream cfg;
            cfg<<palette<<' '<<options.sky<<' '<<filter<<' '<<music<<' '<<options.scale<<' '<<options.layers<<' '<<player.best<<' '<<options.taps;
            write("rubin.cfg",cfg.str());dirty=false;
        }
        if(bench.dirty){write("rubin.csv",bench.csv);bench.dirty=false;}
    }
    void pause(){
        last=0;
        if(bench.active)bench.pause();
        else menu=true;
    }
    void change(int dir){
        dirty=true;
        switch(cursor){
        case Palette:palette=(palette+dir+4)%4;break;
        case Background:options.sky=(options.sky+dir+3)%3;break;
        case Filter:filter=(filter+dir+4)%4;break;
        case Music:music=!music;break;
        case Scale:options.scale=70+((options.scale-70)/15+dir+3)%3*15;break;
        case Glaze:options.layers=4-options.layers;break;
        case FX:{
            constexpr int choices[]={0,4,8,16,32};
            for(int i=0;i<5;i++)if(choices[i]==options.taps){options.taps=choices[(i+dir+5)%5];break;}
            break;
        }
        default:break;
        }
    }
    void controls(const Input& in,double now,int width,int height){
        float dt=last?float(std::clamp(now-last,0.,.08)):0;
        last=now;
        bool a=in.a&&!prev.a,b=in.b&&!prev.b,y=in.y&&!prev.y;
        if(!in.focus){pause();prev=in;return;}
        if(!bench.active)clock+=dt;
        if(bench.active){
            if(b||y){
                auto q=quality();
                bench.finish(width*q.scale/100,height*q.scale/100,true);
                message="TEST INTERROMPU";cursor=Drive;
            }
        }else if(menu){
            float x=std::abs(in.lx)>std::abs(in.rx)?in.lx:in.rx;
            float z=std::abs(in.ly)>std::abs(in.ry)?in.ly:in.ry;
            float size=std::max(std::abs(x),std::abs(z));
            if(size<.22f)stick=false;
            if(size>.5f&&!stick){
                stick=true;
                if(std::abs(z)>std::abs(x))cursor=(cursor+(z<0?1:Count-1))%Count;
                else change(x>0?1:-1);
            }
            if((b||y)&&started)menu=false;
            else if(a){
                if(cursor==Quit)quit=true;
                else if(cursor==Trial){bench.begin();message.clear();}
                else if(cursor==Drive||cursor==Restart){
                    if(cursor==Restart){double best=player.best;player={};player.best=best;}
                    menu=false;started=true;message.clear();
                }else change(1);
            }
        }else if(b||y){menu=true;cursor=Drive;stick=true;}
        else{
            if(a)player.cruise=!player.cruise;
            if(in.x&&!prev.x){music=!music;dirty=true;}
            int lap=player.lap;
            player.move(course,in,dt);
            if(player.lap!=lap)dirty=true;
        }
        prev=in;
        ship=bench.active?bench.pilot:player;
    }
    static std::string timer(double t){
        if(!t)return "--:--.---";
        char str[32];
        std::snprintf(str,sizeof str,"%02d:%02d.%03d",int(t)/60,int(t)%60,int(t*1000)%1000);
        return str;
    }
    void display(){
        if(bench.active)return;
        auto& c=panel;
        constexpr uint32_t pink=0xffff609d,white=0xfffff7fa,mint=0xff65ffe1;
        auto num=[](double v){return std::to_string(int(v+.5));};
        if(menu){
            c.pixels.fill(0xba0e0921);
            c.rect(0,0,1080,4,pink);
            c.text(26,16,"RUBIN",pink,5);
            c.text(215,22,"PRISME  /  12 KM",white,3);
            c.text(598,24,hz?num(hz)+" HZ":"HZ --",hz>=119.5f?mint:Console::Gold,2);
            c.text(738,24,"RECORD  "+timer(player.best),white,2);
            const char* palettes[]={"GRENADINE","LAGON","AGRUMES","IRIS"};
            const char* skies[]={"NUIT","AURORE","KALEIDOSCOPE"};
            const char* filters[]={"LIBRE","8 KHZ","4 KHZ","2 KHZ"};
            std::string labels[]={started?"REPRENDRE":"PILOTER",std::string("PALETTE   ")+palettes[palette],
                std::string("FOND      ")+skies[options.sky],std::string("AIGUS     ")+filters[filter],
                music?"MUSIQUE   ON":"MUSIQUE   OFF","RESOLUTION  "+num(options.scale)+" %",
                "VERRE       "+num(options.layers)+" X",
                options.taps?"POSTFX      "+num(options.taps):"POSTFX      OFF",
                "BENCHMARK   12 KM","RECOMMENCER","QUITTER"};
            for(int i=0;i<Count;i++){
                int x=i<5?25:550,y=54+(i<5?i:i-5)*26;
                if(i==cursor)c.rect(x-4,y-3,500,25,0xff87305c);
                c.text(x+8,y,i==cursor?"> "+labels[i]:labels[i],i==cursor?white:mint,3);
            }
            std::string help="STICK HAUT / BAS    < > REGLER    A VALIDER    B REPRENDRE";
            if(cursor==Drive)help="RT GAZ   LT FREIN   STICK VIRER   GRIPS AEROFREINS   A GAZ AUTO   B PAUSE";
            if(cursor==Trial)help="1 TOUR / 24 SECTEURS / VUE FIXE / B OU Y ARRETER";
            c.center(540,227,error?"ERREUR ECRITURE":!message.empty()&&cursor==Drive?message:help,white,2);
        }else{
            c.pixels.fill(0);
            c.rect(58,68,964,106,0xbb0b0619);
            c.text(86,87,num(ship.speed)+" KM/H",ship.boost>0?mint:white,5);
            c.text(432,84,"TOUR "+num(ship.lap)+"   "+timer(ship.time),white,3);
            c.text(432,121,"DERNIER  "+timer(ship.lastLap),mint,3);
            c.text(86,131,ship.scrape>0?"CONTACT":ship.boost>0?"BOOST":ship.cruise?"AUTO":"RUBIN",pink,3);
            c.text(858,103,num(ship.s)+" M",white,3);
            c.rect(58,169,int(964*ship.s/circuit),5,pink);
        }
        if(seat.cue)c.center(menu?540:530,menu?30:38,seat.cue==4?"SNAP":num(seat.cue),Console::Gold,3);
    }
};
}
