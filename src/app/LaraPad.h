#pragma once
#include <Xinput.h>
#include "../core/LaraPanel.h"

namespace OASIS::Social::Review {
struct LaraPad {
    using Page=Hair02::Page;
    Page page=Page::Style,hairPage=Page::Style,personPage=Page::Shape,facePage=Page::Generate;
    unsigned previous=0;
    bool open=false,chord=false;
    unsigned held=0;
    double since=0,repeatAt=0;
    struct Event {
        int step=0;
        bool refresh=false,mode=false,drop=false,jump=false,reset=false,wind=false,rain=false,telemetry=false;
    };
    void disconnect(){previous=held=0;chord=open=false;}
    Event read(unsigned keys,double now=0){
        unsigned pressed=keys&~previous,released=previous&~keys;
        previous=keys;
        Event e;
        // Same initial delay and progressive detents as OrbitTool. Real
        // input time, never simulation ticks. Only solitary directions repeat.
        unsigned dpad=keys&(XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|
                            XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT);
        if(!open||(keys&XINPUT_GAMEPAD_BACK)||!dpad||(dpad&(dpad-1)))held=0;
        else if(pressed&dpad){
            held=dpad;since=now;repeatAt=now+.30;
        }else if(held==dpad&&now>=repeatAt){
            bool moving=bool(held&(XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN));
            if(moving||page<Page::Export||page==Page::Library||page==Page::Faces||
               (page>=Page::Iris&&page<=Page::Elf))pressed|=held;
            repeatAt=now+(now-since<1.?1./6.:moving?1./12.:1./15.);
        }
        // Back alone advances on release, so holding it for a shortcut
        // never flashes the menu or changes the selected row.
        if(keys&XINPUT_GAMEPAD_BACK){
            e.wind=(pressed&XINPUT_GAMEPAD_DPAD_LEFT)!=0;
            e.rain=(pressed&XINPUT_GAMEPAD_DPAD_RIGHT)!=0;
            e.reset=(pressed&XINPUT_GAMEPAD_DPAD_DOWN)!=0;
            e.refresh=e.wind||e.rain||e.reset;
            chord|=e.refresh||bool(pressed&XINPUT_GAMEPAD_DPAD_UP);
        }else if(released&XINPUT_GAMEPAD_BACK){
            if(!chord){
                if(!open){open=true;page=hairPage;}
                else if(page<Page::Mouth)page=personPage;
                else if(page<Page::Generate)page=facePage;
                else open=false;
                e.refresh=true;
            }
            chord=false;
        }else if(open){
            int move=int(bool(pressed&XINPUT_GAMEPAD_DPAD_DOWN))-int(bool(pressed&XINPUT_GAMEPAD_DPAD_UP));
            if(move){
                page=Hair02::adjacentPage(page,move);
                if(page>=Page::Generate)facePage=page;
                else (page<Page::Mouth?hairPage:personPage)=page;
            }
            // A rolling diagonal must never edit the newly selected row.
            if(!(keys&(XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN)))
                e.step=int(bool(pressed&XINPUT_GAMEPAD_DPAD_RIGHT))-int(bool(pressed&XINPUT_GAMEPAD_DPAD_LEFT));
            e.refresh=move||e.step;
        }
        e.telemetry=(pressed&XINPUT_GAMEPAD_Y)!=0;
        e.jump=(pressed&XINPUT_GAMEPAD_A)!=0;
        e.mode=(pressed&XINPUT_GAMEPAD_START)!=0;
        e.drop=(pressed&XINPUT_GAMEPAD_LEFT_THUMB)!=0;
        return e;
    }
    static int cycle(int value,int step,int count){return (value+step+count)%count;}
};
}
