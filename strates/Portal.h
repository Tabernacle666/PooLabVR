#pragma once
#include "../maree/Console.h"
#include "Bench.h"
#include <memory>
#include "../museum/Clockwork.h"

namespace OASIS::Strates {
using Maree::Console;
using Maree::Input;
struct Portal {
    enum Mode {Outside,Home,Free,Trial,Arcade};
    Mode mode=Outside;
    enum Entry {Strategy,Terra,Museum,Mine,Benchmark,Quit,Racing,Clock,Mood};
    std::shared_ptr<Clockwork::Room> room;
    int selection=Mine,material=4,tool=0;
    bool pinned{},nudge{};
    V horizontal{},vertical{};
    std::string report;
    bool stick{},armed{},snapTurn{},changed{},directMuseum{},saveError{};
    double cooldown{},clock{},toast{},held{};
    float yaw{};
    V eye{0,.235f,-4.56f},aim{},direction{};
    Hit hit;
    Edit target{};
    std::shared_ptr<Matter> mine,exhibit,original;
    Bench bench;
    Load load;
    unsigned clicks{},reportRevision{};
    bool active()const{return mode!=Outside;}
    bool trial()const{return mode==Trial;}
    Matter& world(){return mode==Free?*mine:*exhibit;}
    const Matter& world()const{return mode==Free?*mine:*exhibit;}
    void start(){
        exhibit=std::make_shared<Matter>();exhibit->generate();
        original=exhibit;
        mine=std::make_shared<Matter>(*exhibit);
        home();
    }
    void home(){room.reset();exhibit=original;mode=Home;stick=true;armed=false;directMuseum=false;hit={};}
    void enter(int index){
        selection=index;pinned=false;held=0;armed=false;stick=true;hit={};cooldown=0;
        if(index>=Racing){room=std::make_shared<Clockwork::Room>(index==Racing,index==Mood);mode=Arcade;}
        else if(index==Mine){mode=Free;toast=2.;}
        else if(index==Benchmark){
            exhibit=std::make_shared<Matter>(*original);
            bench.begin();load={};mode=Trial;
        }else{mode=Outside;directMuseum=index==Museum;}
    }
    static constexpr float distance=1.12f,density=872.f;
    int hover(const Input& in)const{
        if(in.dir.z>=-.08f)return -1;
        float t=(-distance-in.aim.z)/in.dir.z;
        if(t<0)return -1;
        V p=in.aim+in.dir*t;
        float x=p.x*density+540,y=126-p.y*density;
        if(x<12||x>=1068||y<48||y>=210)return -1;
        return int((x-12)/352)+3*int((y-48)/54);
    }
    int choose(const Input& in,const Input& prev){
        if(!in.focus){armed=false;return -1;}
        if(!in.trigger&&!in.a)armed=true;
        float x=std::abs(in.rx)>std::abs(in.lx)?in.rx:in.lx;
        float y=std::abs(in.ry)>std::abs(in.ly)?in.ry:in.ly;
        if(std::max(std::abs(x),std::abs(y))<.24f)stick=false;
        else if(!stick&&std::max(std::abs(x),std::abs(y))>.55f){
            stick=true;
            if(std::abs(x)>std::abs(y))selection=selection/3*3+(selection%3+(x>0?1:2))%3;
            else selection=(selection+(y>0?6:3))%9;
        }
        if(armed&&in.trigger&&!prev.trigger&&hover(in)>=0)return hover(in);
        if(armed&&in.a&&!prev.a)return selection;
        return -1;
    }
    void menu(Console& c,const Input& in)const{
        c.pixels.fill(0);
        c.rect(0,0,1080,252,0xed031625);
        c.rect(0,0,1080,4,Console::Cyan);
        c.text(22,13,"OASIS",Console::Lit,4);
        c.text(173,18,"/   PORTAIL",Console::Cyan,3);
        c.text(808,18,"QUEST 3S   10",Console::Gold,3);
        static constexpr const char* title[]={"STRATEGIE","PLANETE","MUSEE","STRATES","BENCH VOXEL","QUITTER","RUBIN","CLOCKWORK","MOOD"};
        static constexpr const char* sub[]={"MAREE / ARCADE","TERRA / BIG RED","VISITE VULKAN","LIBRE / 1 MM","RAPPORT USB","SAUVEGARDER","COURSE / 12 KM","MUSEE / ORANGE","GET THE HELL IN"};
        int h=hover(in);
        for(int i=0;i<9;i++){
            int x=14+i%3*352,y=48+i/3*54;
            auto ink=i==selection?Console::Gold:i==h?Console::Cyan:Console::Line;
            c.rect(x,y,346,50,ink);c.rect(x+3,y+3,340,44,i==selection?0xff493529:0xff0b2636);
            c.rect(x+11,y+8,4,34,ink);
            c.center(x+173,y+16,title[i],Console::Lit,3);
            c.center(x+173,y+36,sub[i],i==selection?Console::Gold:Console::Cyan,2);
        }
        if(saveError)c.center(540,229,"ERREUR / SAUVEGARDE",Console::Red,3);
        else c.center(540,229,"STICK + A    /    POINTER + RT    /    Y POUR REVENIR",Console::Lit,2);
    }
    static constexpr const char* names[]={"AIR","BASALTE","SCHISTE","INDIGO","AMETHYSTE","OPALE","AMBRE"};
    void label(Console& c)const{
        c.pixels.fill(0);
        c.rect(122,154,836,93,Console::Dark);
        c.center(540,177,std::to_string(1<<tool)+" MM    "+names[material]+"    A -   B +   X MATIERE",Console::Gold,3);
        c.center(540,229,"RT CREUSER   LT POSER   GRIP G ANNULER   D PRECISION   Y ACCUEIL",Console::Cyan);
    }
    // An undo can restore rock where the player now stands. Find the nearest
    // clear block centre, also used if a loaded game covered the entry point.
    void recover(){
        if(mine->clear(eye,.12f))return;
        float best=1.e9f;V safe=eye;
        for(int i=0;i<int(mine->roots.size());++i){
            if(mine->roots[i]&&mine->roots[i]<Matter::branch)continue;
            V v=meters(Matter::corner(i))+V{.512f,.512f,.512f};
            float d=(v-eye).sq();
            if(d<best&&mine->clear(v,.12f)){best=d;safe=v;}
        }
        eye=safe;pinned=false;
    }
    void play(const Input& in,const Input& prev,float dt,V head){
        if(!in.focus){armed=false;pinned=false;return;}
        clock+=dt;toast-=dt;cooldown-=dt;
        if(in.y&&!prev.y){home();return;}
        if(!in.trigger&&in.lift<.12f&&in.bank<.2f&&!in.a&&!in.b)armed=true;
        bool precision=in.grip>.45f;
        if(!precision)pinned=false;
        if(precision&&!pinned&&hit.valid){
            // Capture the face before trigger pressure moves the controller.
            direction=meters(hit.at)-meters(hit.adjacent);
            direction=direction.unit();
            aim=meters(hit.adjacent)+V{.0005f,.0005f,.0005f};
            horizontal=std::abs(direction.y)>.5f?V{1,0,0}:cross(direction,up);
            vertical=cross(horizontal,direction);
            pinned=true;nudge=true;
        }
        if(std::abs(in.rx)<.24f)snapTurn=false;
        if(!precision&&!snapTurn&&std::abs(in.rx)>.69f){
            yaw-=std::copysign(Maree::pi/6,in.rx);snapTurn=true;
        }
        V delta=pinned?V{}:view(yaw).turn({in.lx,in.ry,-in.ly})*(dt*(precision?.085f:2.15f));
        for(V d:{V{delta.x,0,0},V{0,delta.y,0},V{0,0,delta.z}})
            if(mine->clear(eye+d,.12f))eye=eye+d;
        if(armed){
            if(in.a&&!prev.a){tool=std::max(0,tool-1);toast=1.5;}
            if(in.b&&!prev.b){tool=std::min(10,tool+1);toast=1.5;}
            if(!in.a&&!in.b)held=0;
            else if(in.a!=in.b){
                if(in.a!=prev.a||in.b!=prev.b)held=0;
                held+=dt;
                if(held>=.55){tool=in.a?0:10;toast=1.5;}
            }
            if(in.x&&!prev.x){material=material%6+1;toast=1.5;}
            if(in.bank>.65f&&prev.bank<=.65f&&mine->undo()){recover();changed=true;mine->rebuild();++clicks;}
        }
        V origin=eye+view(yaw).turn(in.aim),dir=view(yaw).turn(in.dir);
        if(pinned){
            float movement=std::max(std::abs(in.lx),std::abs(in.ly));
            if(movement<.2f)nudge=false;
            if(!nudge&&movement>.55f){
                V step=std::abs(in.lx)>std::abs(in.ly)?horizontal*std::copysign(1.f,in.lx)
                                                       :vertical*std::copysign(1.f,in.ly);
                auto next=aim+step*((1<<tool)*.001f);
                if(Matter::inside(mm(next))&&!mine->cell(mm(next)))aim=next;
                nudge=true;
            }
        }else{aim=origin;direction=dir;}
        hit=mine->cast(aim,direction);
        bool fill=in.lift>.52f;
        if(!hit.valid)return;
        int size=1<<tool;Point at=fill?hit.adjacent:hit.at;
        for(int& k:at)k=snap(k,size);
        target={at,size,fill?material:0};
        if(!armed||(!in.trigger&&!fill)||cooldown>0)return;
        if(fill){
            auto overlaps=[&](V p){
                auto a=mm(p);
                for(int i=0;i<3;i++)if(a[i]+135<at[i]||a[i]-135>=at[i]+size)return false;
                return true;
            };
            if(overlaps(eye)||overlaps(eye+view(yaw).turn(head)))return;
        }
        if(mine->set(target)){
            mine->rebuild();++clicks;changed=true;
            if(pinned&&fill&&mine->cell(mm(aim)))aim=aim-direction*(size*.001f);
        }
        cooldown=precision?.32:.092;
    }
};
}
