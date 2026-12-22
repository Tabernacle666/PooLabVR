#pragma once
#include "Save.h"
#include <openxr/openxr.h>
#include <cstring>

namespace OASIS::Maree {
struct Touch {
    XrActionSet set{};
    XrAction sticks[2]{}, buttons[4]{}, values[4]{}, aim{}, recenter{};
    XrSpace pointer{};

    static void ok(XrResult r) {
        if (XR_FAILED(r)) throw std::runtime_error("Touch XR " + std::to_string(r));
    }
    void open(XrInstance instance, XrSession session) {
        XrActionSetCreateInfo ci{XR_TYPE_ACTION_SET_CREATE_INFO};
        std::strcpy(ci.actionSetName, "maree");
        std::strcpy(ci.localizedActionSetName, "Maree inverse");
        ok(xrCreateActionSet(instance, &ci, &set));
        auto path = [&](const std::string& name) {
            XrPath p;
            ok(xrStringToPath(instance, name.c_str(), &p));
            return p;
        };
        std::vector<XrActionSuggestedBinding> bindings;
        auto make = [&](XrAction& handle, const char* name, XrActionType type, bool left, const char* input) {
            XrActionCreateInfo ac{XR_TYPE_ACTION_CREATE_INFO};
            ac.actionType = type;
            std::strcpy(ac.actionName, name);
            std::strcpy(ac.localizedActionName, name);
            ok(xrCreateAction(set, &ac, &handle));
            auto prefix = left ? "/user/hand/left/input/" : "/user/hand/right/input/";
            bindings.push_back({handle, path(std::string(prefix) + input)});
        };
        make(sticks[0], "deplacement", XR_ACTION_TYPE_VECTOR2F_INPUT, true, "thumbstick");
        make(sticks[1], "orientation", XR_ACTION_TYPE_VECTOR2F_INPUT, false, "thumbstick");
        make(buttons[0], "armee", XR_ACTION_TYPE_BOOLEAN_INPUT, false, "a/click");
        make(buttons[1], "annuler", XR_ACTION_TYPE_BOOLEAN_INPUT, false, "b/click");
        make(buttons[2], "temps", XR_ACTION_TYPE_BOOLEAN_INPUT, true, "x/click");
        make(buttons[3], "echelles", XR_ACTION_TYPE_BOOLEAN_INPUT, true, "y/click");
        make(values[0], "ordre", XR_ACTION_TYPE_FLOAT_INPUT, false, "trigger/value");
        make(values[1], "saisir", XR_ACTION_TYPE_FLOAT_INPUT, false, "squeeze/value");
        make(values[2], "monter", XR_ACTION_TYPE_FLOAT_INPUT, true, "trigger/value");
        make(values[3], "roulis", XR_ACTION_TYPE_FLOAT_INPUT, true, "squeeze/value");
        make(recenter, "recentrer", XR_ACTION_TYPE_BOOLEAN_INPUT, true, "thumbstick/click");
        make(aim, "viseur", XR_ACTION_TYPE_POSE_INPUT, false, "aim/pose");
        XrInteractionProfileSuggestedBinding profile{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        profile.interactionProfile = path("/interaction_profiles/oculus/touch_controller");
        profile.suggestedBindings = bindings.data();
        profile.countSuggestedBindings = uint32_t(bindings.size());
        ok(xrSuggestInteractionProfileBindings(instance, &profile));
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets = 1;
        attach.actionSets = &set;
        ok(xrAttachSessionActionSets(session, &attach));
        XrActionSpaceCreateInfo space{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        space.action = aim;
        space.poseInActionSpace.orientation.w = 1;
        ok(xrCreateActionSpace(session, &space, &pointer));
    }
    static V vec(XrVector3f v) { return {v.x, v.y, v.z}; }
    static Q quat(XrQuaternionf q) { return {q.x, q.y, q.z, q.w}; }
    Input read(XrSession session,XrSpace local,XrTime time,bool focused,XrView* views,
               const Input& prev,bool& reset,Q& head){
        Input in;
        in.head = (vec(views[0].pose.position) + vec(views[1].pose.position)) * .5f;
        head = Seat::middle(quat(views[0].pose.orientation), quat(views[1].pose.orientation));
        in.look = head.turn({0, 0, -1});
        reset = false;
        in.aim = in.head;
        in.dir = in.look;
        XrActiveActionSet active{set, XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
        sync.countActiveActionSets = 1;
        sync.activeActionSets = &active;
        if (focused && xrSyncActions(session, &sync) == XR_SUCCESS) {
            in.focus = true;
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
            for (int i = 0; i < 2; i++) {
                get.action = sticks[i];
                XrActionStateVector2f stick{XR_TYPE_ACTION_STATE_VECTOR2F};
                ok(xrGetActionStateVector2f(session, &get, &stick));
                auto dead = [](float v) { return std::copysign(sat((std::abs(v) - .24f) / .76f), v); };
                if (stick.isActive) {
                    (i ? in.rx : in.lx) = dead(stick.currentState.x);
                    (i ? in.ry : in.ly) = dead(stick.currentState.y);
                }
            }
            bool* buttonsOut[] = {&in.a, &in.b, &in.x, &in.y};
            for (int i = 0; i < 4; i++) {
                get.action = buttons[i];
                XrActionStateBoolean value{XR_TYPE_ACTION_STATE_BOOLEAN};
                ok(xrGetActionStateBoolean(session, &get, &value));
                *buttonsOut[i] = value.isActive && value.currentState;
            }
            get.action = recenter;
            XrActionStateBoolean click{XR_TYPE_ACTION_STATE_BOOLEAN};
            ok(xrGetActionStateBoolean(session, &get, &click));
            reset = click.isActive && click.currentState;
            auto read = [&](XrAction a) {
                get.action = a;
                XrActionStateFloat value{XR_TYPE_ACTION_STATE_FLOAT};
                ok(xrGetActionStateFloat(session, &get, &value));
                return value.isActive ? value.currentState : 0.f;
            };
            in.gas = read(values[0]);
            in.trigger = in.gas > (prev.trigger ? .31f : .64f);
            in.grip = read(values[1]);
            in.lift = read(values[2]);
            in.bank = read(values[3]);
            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
            ok(xrLocateSpace(pointer, local, time, &loc));
            if (loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)
                in.dir = quat(loc.pose.orientation).turn({0, 0, -1});
            if (loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) in.aim = vec(loc.pose.position);
        }
        return in;
    }
    void update(Scene& scene, XrSession session, XrSpace local, XrTime time, bool focused, XrView* views, double gpuMs=-1, double cpuMs=0) {
        auto& g = *scene.game;
        bool reset{};
        Q head;
        auto in=read(session,local,time,focused,views,g.prev,reset,head);
        if (g.seat.track(double(time) * 1.e-9, in.focus, reset, in.head, head) && !g.museum.active && !g.ride.active && !g.portal.active()) g.align();
        in.aim = g.seat.position(in.aim);
        in.dir = g.seat.inverse.turn(in.dir);
        in.look = g.seat.inverse.turn(in.look);
        in.head = {};
        auto& portal=g.portal;
        if(portal.active()){
            double now=double(time)*1.e-9;
            float dt=g.last?float(std::clamp(now-g.last,0.,.06)):0;
            if(portal.mode==Strates::Portal::Home){
                int button=portal.choose(in,g.prev);
                if(button>=0){
                    portal.enter(button);
                    g.painted=-1;
                    if(button==Strates::Portal::Strategy){
                        g.openSheet(Playing);if(g.mode!=Strategy)g.enter(Strategy);
                        g.cameraPose(in);g.wasFocused=false;
                    }else if(button==Strates::Portal::Terra){
                        g.ride.active=true;g.ride.menu=false;g.ride.armed=false;
                        g.ride.pose(g.camera,g.rig,false);g.scale=1;
                    }else if(button==Strates::Portal::Museum)g.museum.begin();
                    else if(button==Strates::Portal::Quit)g.quit=true;
                }
            }else if(portal.room){
                if(in.focus&&((in.y&&!g.prev.y)||(in.b&&!g.prev.b)))portal.home();
                else portal.room->tick(in,g.prev,dt);
            }else if(portal.trial()){
                auto& b=portal.bench;
                int old=b.serial;
                if(in.focus&&((in.b&&!g.prev.b)||(in.y&&!g.prev.y)))b.cancel();
                else if(in.focus){
                    b.collect(Museum::clock(),cpuMs,gpuMs,portal.load);
                    b.work(*portal.exhibit);
                }else b.previous=-1;
                if(b.serial!=old){portal.report=b.csv;++portal.reportRevision;}
                if(b.done)portal.home();
            }else portal.play(in,g.prev,dt,g.seat.offset);
            g.prev=in;g.last=now;
        }else if(g.ride.active){
            double now=double(time)*1.e-9;
            auto& r=g.ride;
            r.controls(in,g.prev,g.last?std::clamp(now-g.last,0.,.09):0.);
            r.pose(g.camera,g.rig,in.x&&!r.menu);
            g.scale=1;
            if(r.menu){
                r.panel(g.console,gpuMs);
                if(in.b&&!g.prev.b){
                    r.active=false;
                    portal.home();g.painted=-1;
                }
            }
            g.last=now;g.prev=in;
        }else if(g.museum.active){
            g.last=double(time)*1.e-9;
            if(in.focus&&portal.directMuseum&&in.grip>.8f&&g.prev.grip<=.8f){
                g.museum.stop();portal.enter(Strates::Portal::Clock);
            }else g.museum.advance(Museum::clock(),in,g.prev,gpuMs,cpuMs);
            g.prev=in;
            if(!g.museum.active&&!portal.room){
                if(portal.directMuseum)portal.home();
                else g.openSheet(g.museum.arcade?ArcadeMenu:MainMenu);
                g.cameraPose(in);
                g.painted=-1;
            }
        }else g.stepFrame(double(time)*1.e-9,in);
        if (g.destination != g.sector) {
            Archive::travel(g);
            g.cameraPose(in);
        }
        if(portal.active()){
            g.scale=1;g.rig={};g.camera={0,.17f,.56f};
            if(portal.mode==Strates::Portal::Home)portal.menu(g.console,in);
            else if(portal.room){g.camera=portal.room->eye;g.rig=portal.room->mesh.rig;}
            else if(portal.trial())g.camera=portal.bench.camera();
            else if(portal.mode==Strates::Portal::Free){
                g.camera=portal.eye;g.rig=view(portal.yaw);
                if(portal.toast>0)portal.label(g.console);
            }
        }else if(g.museum.active){
            g.rig={}; g.camera={};g.scale=1;
        }else if(!g.ride.active) display(g,true);
        scene.origin = {g.camera.x, g.camera.y, g.camera.z};
        scene.light = scene.origin + WorldPoint{-1000, 360, -310};
        for (int i = 0; i < 2; i++) {
            auto& pose = views[i].pose;
            auto p = g.rig.turn(g.seat.position(vec(pose.position))) * g.scale;
            auto q = g.rig * g.seat.inverse * quat(pose.orientation);
            pose.position = {p.x, p.y, p.z};
            pose.orientation = {q.x, q.y, q.z, q.w};
        }
    }
};
}
