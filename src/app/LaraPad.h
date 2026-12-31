#pragma once
#include <Xinput.h>
#include "../core/LaraPanel.h"

namespace OASIS::Social::Review {
struct LaraPad {
    using Page=Hair02::Page;
    using Axis=Hair02::Axis;
    Page page=Page::Hair;
    unsigned previous=0;
    bool chord=false,waking=false;
    struct Event {
        Page page;
        int lr=0,ud=0;
        bool show=false,mode=false,drop=false,jump=false,reset=false,wind=false,rain=false,telemetry=false;
    };
    void disconnect(){previous=0;chord=waking=false;}
    Event read(unsigned keys,bool visible=true){
        constexpr unsigned dirs=XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT|
                                XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN;
        unsigned pressed=keys&~previous;
        const unsigned released=previous&~keys;
        previous=keys;
        const bool back=(keys&XINPUT_GAMEPAD_BACK)!=0;
        Event e{page};
        // Consume the whole waking gesture, including a rolling diagonal.
        // Holding Back during it must not trigger a shortcut or a page turn.
        if(!(keys&dirs))waking=false;
        if(!visible&&(pressed&dirs)){
            waking=true;e.show=true;
            if(released&XINPUT_GAMEPAD_BACK)chord=true;
        }
        if(waking)pressed&=~dirs;
        // Keep the original shortcuts. Every adjustment is also reachable
        // sequentially with a single thumb, without a held modifier.
        if(back&&(keys&dirs))chord=true;
        if(back){
            e.wind=(pressed&XINPUT_GAMEPAD_DPAD_LEFT)!=0;
            e.rain=(pressed&XINPUT_GAMEPAD_DPAD_RIGHT)!=0;
            e.reset=(pressed&XINPUT_GAMEPAD_DPAD_DOWN)!=0;
            if(e.wind||e.rain){e.page=Page::Weather;e.show=true;}
            if(e.reset){e.page=Page::Posture;e.show=true;}
        }else{
            if(released&XINPUT_GAMEPAD_BACK){
                if(!chord){
                    page=Page((unsigned(page)+1)%unsigned(Page::Count));
                    e.page=page;e.show=true;
                }
                chord=false;
            }
            e.lr=int(bool(pressed&XINPUT_GAMEPAD_DPAD_RIGHT))-int(bool(pressed&XINPUT_GAMEPAD_DPAD_LEFT));
            e.ud=int(bool(pressed&XINPUT_GAMEPAD_DPAD_UP))-int(bool(pressed&XINPUT_GAMEPAD_DPAD_DOWN));
            e.show|=e.lr!=0||e.ud!=0;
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
