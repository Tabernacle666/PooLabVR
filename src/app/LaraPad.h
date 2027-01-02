#pragma once
#include <Xinput.h>
#include "../core/LaraPanel.h"

namespace OASIS::Social::Review {
struct LaraPad {
    using Page=Hair02::Page;
    Page page=Page::Style,hairPage=Page::Style,personPage=Page::Shape;
    unsigned previous=0;
    bool open=false,chord=false;
    struct Event {
        int step=0;
        bool refresh=false,mode=false,drop=false,jump=false,reset=false,wind=false,rain=false,telemetry=false;
    };
    void disconnect(){previous=0;chord=open=false;}
    Event read(unsigned keys){
        unsigned pressed=keys&~previous,released=previous&~keys;
        previous=keys;
        Event e;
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
                else open=false;
                e.refresh=true;
            }
            chord=false;
        }else if(open){
            int move=int(bool(pressed&XINPUT_GAMEPAD_DPAD_DOWN))-int(bool(pressed&XINPUT_GAMEPAD_DPAD_UP));
            if(move){
                page=Hair02::adjacentPage(page,move);
                (page<Page::Mouth?hairPage:personPage)=page;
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
