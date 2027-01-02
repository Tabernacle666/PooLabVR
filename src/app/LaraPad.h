#pragma once
#include <Xinput.h>
#include "../core/LaraPanel.h"

namespace OASIS::Social::Review {
struct LaraPad {
    using Page=Hair02::Page;
    using Axis=Hair02::Axis;
    Page page=Page::Style;
    unsigned previous=0;
    bool waking=false;
    struct Event {
        Page page;
        int lr=0,ud=0;
        bool show=false,mode=false,jump=false,reset=false,telemetry=false;
    };
    void disconnect(){previous=0;waking=false;}
    Event read(unsigned keys,bool visible=true){
        constexpr unsigned dirs=XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT|
                                XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN;
        const unsigned pressed=keys&~previous;
        const unsigned released=previous&~keys;
        previous=keys;
        const bool back=(keys&XINPUT_GAMEPAD_BACK)!=0;
        Event e{page};
        if(!(keys&dirs))waking=false;
        if(released&XINPUT_GAMEPAD_BACK){
            if(visible)page=Page((unsigned(page)+1)%unsigned(Page::Count));
            e.page=page;e.show=true;
        }else if(!back){
            // Outside the menu, a single horizontal press selects the model.
            // Consume the full gesture so rolling a diagonal cannot edit a look.
            if(!visible&&(pressed&dirs)&&!waking){
                waking=true;e.show=true;
                const auto direction=keys&dirs;
                if(direction==XINPUT_GAMEPAD_DPAD_LEFT||direction==XINPUT_GAMEPAD_DPAD_RIGHT){
                    e.page=Page::Character;
                    e.lr=direction==XINPUT_GAMEPAD_DPAD_RIGHT?1:-1;
                }
            }
            if(visible&&!waking){
                e.lr=int(bool(pressed&XINPUT_GAMEPAD_DPAD_RIGHT))-int(bool(pressed&XINPUT_GAMEPAD_DPAD_LEFT));
                e.ud=int(bool(pressed&XINPUT_GAMEPAD_DPAD_UP))-int(bool(pressed&XINPUT_GAMEPAD_DPAD_DOWN));
                e.show|=e.lr!=0||e.ud!=0;
            }
        }
        e.reset=(pressed&XINPUT_GAMEPAD_LEFT_THUMB)!=0;
        e.telemetry=(pressed&XINPUT_GAMEPAD_Y)!=0;
        e.jump=(pressed&XINPUT_GAMEPAD_A)!=0;
        e.mode=(pressed&XINPUT_GAMEPAD_START)!=0;
        return e;
    }
    static int cycle(int value,int step,int count){return (value+step+count)%count;}
};
}
