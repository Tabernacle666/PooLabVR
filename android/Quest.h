#pragma once
#include <android_native_app_glue.h>
#include <android/log.h>
#include <atomic>
#include <thread>
#include <filesystem>
#include <chrono>

#define QUEST_LOG(...) __android_log_print(ANDROID_LOG_INFO,"OASIS",__VA_ARGS__)

struct Quest {
    ANativeActivity* activity{};
    std::atomic<bool> resumed{}, window{}, finish{}, save{}, done{};
    bool ready() const {return resumed && window && !finish;}
    static void event(android_app* app,int32_t cmd){
        auto& self=*static_cast<Quest*>(app->userData);
        switch(cmd){
            case APP_CMD_RESUME: self.resumed=true; break;
            case APP_CMD_INIT_WINDOW: self.window=true; break;
            case APP_CMD_TERM_WINDOW: self.window=false; break;
            case APP_CMD_PAUSE: self.resumed=false; self.save=true; break;
            case APP_CMD_SAVE_STATE: self.save=true; break;
            case APP_CMD_DESTROY: self.finish=true; break;
        }
    }
};
