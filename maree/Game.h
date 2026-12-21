#pragma once
#include "../strates/Portal.h"
#include "../nacre/Ride.h"
#include "Console.h"
#include "Motion.h"
#include "Seat.h"
#include "Museum.h"
#include <memory>
#include <optional>

namespace OASIS::Maree {
struct Game {
    uint32_t sector{}, destination{};
    Sheet menu = Playing;
    Preferences prefs;
    Museum museum;
    Nacre::Ride ride;
    Strates::Portal portal;
    int setting(Knob k) const {
        if (!baseline || k == Counter) return prefs.value[k];
        // Compare against the first standalone build without discarding custom settings.
        if (k == Shadow || k == Reflection || k == Water) return 0;
        if (k == Decor || k == Readouts || k == TerrainHz) return 72;
        return Preferences::controls[k].initial;
    }
    struct Meter { int fps{}, cpu10{}, gpu10=-1, frame95{}, kiloTris{}; } meter;
    int hudHit=-1, hudRate{}, hudCue=-1;
    double nextHud{};
    uint64_t hudRevision{};
    MapBackground mapImage;
    std::optional<CommandState> commands;
    int painted = -1;
    bool preview{}, baseline{};
    bool pointing{}, triggerCaptured{};
    double nextNudge{};
    int cargo{};
    std::map<uint32_t, std::string> colonies;
    uint32_t neighbor(int i) const {
        if (i == 0) return 0;
        uint32_t x = sector & 65535u, y = sector >> 16;
        if (i == 1) y--;
        if (i == 3) x--;
        if (i == 5) x++;
        if (i == 7) y++;
        return (x & 65535u) | (y << 16);
    }
    Seat seat;
    float tilt = 55;
    World w;
    Motion motion;
    Pilot pilot;
    std::optional<Encounter> tactical;
    Mode mode;
    bool paused = true, quit{}, drag{}, grabbing{}, repair{}, wasFocused{};
    int buildKind = -1, hover = -1, cell = -1, downKey = -1, picked = -1, group = 1;
    V pivot{-36, 0, 61}, boardFocus{}, camera{}, cursor{}, start{}, anchor{}, laser{}, dir{};
    Q rig{};
    float zoom = 42, scale = 1, angle{}, tacticalZoom = 39, hudX{}, hudY{};
    double last{}, carry{}, show{};
    Input prev{};
    Console console;
    explicit Game(Mode m, uint32_t seed) : w(seed), pilot(w), mode(Strategy) { enter(m); }
    bool outside() const { return mode != Tactics && !(mode == Flight && pilot.below); }
    void enter(Mode m) {
        if (m == Flight && (mode != Walk || !pilot.nearShip())) return;
        if (m == Tactics) {
            if (tactical && !w.live(tactical->base)) tactical.reset();
            int id = w.nearest(pivot, 4000, [](auto& u) { return u.selected && Encounter::eligible(u); });
            if (tactical && tactical->result && id >= 0 && id != tactical->base) tactical.reset();
            if (!tactical) {
                if (id < 0)
                    id = w.nearest(pivot, 4000, [](auto& u) { return Encounter::eligible(u) && u.k == Refinery; });
                if (id < 0) id = w.nearest(pivot, 4000, [](auto& u) { return Encounter::eligible(u); });
                if (id < 0) {
                    w.note("CONSTRUIRE UN BATIMENT");
                    return;
                }
                tactical.emplace(w, id);
                boardFocus = {};
            }
        }
        if (mode == Flight && m != Flight) {
            pilot.park(w);
            pilot.dismount(w);
        }
        if (mode == Strategy && m == Walk) {
            for (auto& a : w.units)
                if (a.alive() && a.side == 0 && a.selected) {
                    V landing = Pilot::landingSite(w, a.p + V{0, 0, 4.5f});
                    if (landing.sq() > 0) {
                        pilot.feet = w.ground(landing);
                        pilot.walkYaw = 0;
                    }
                    break;
                }
        }
        if (m == Strategy && (mode == Walk || mode == Flight)) pivot = w.ground(pilot.feet);
        if ((mode == Tactics) != (m == Tactics) || (mode == Flight && m != Flight)) w.effects.clear();
        if (m == Tactics && mode != Tactics) {
            tableAngle = angle;
            angle = pi * .25f;
        }
        if (mode == Tactics && m != Tactics) angle = tableAngle;
        mode = m;
        openSheet(Playing);
        repair = false;
        buildKind = downKey = -1;
    }
    float tableAngle{};
    void cameraPose(const Input& in) {
        rig = view(angle, -tilt * pi / 180);
        if (mode == Strategy || mode == Tactics) {
            float range = mode == Strategy ? zoom : tacticalZoom;
            scale = range / 1.42f;
            V focus = mode == Strategy ? pivot : tactical->origin + boardFocus;
            camera = focus + rig.turn({0, -range * (mode == Tactics ? .205f : .11f), range});
        } else if (mode == Walk) {
            scale = 1;
            camera = pilot.eye();
            rig = view(pilot.walkYaw);
        } else {
            scale = 1;
            camera = pilot.ship;
            rig = pilot.attitude();
        }
        camera = camera + rig.turn(prefs.viewer() * scale);
        laser = camera + rig.turn((in.aim - in.head) * scale);
        dir = rig.turn(in.dir);
        auto uv = Hud::plane(prefs, menu, seat.cue > 0).project(in.aim - in.head, in.dir);
        pointing = uv.z > 0;
        hudX = uv.x;
        hudY = uv.y;
        hover = -1;
        cell = -1;
        if (dir.y < -.025f) {
            float y = mode == Tactics ? tactical->origin.y : 0;
            for (int j = 0; j < 3; j++) {
                cursor = laser + dir * std::max(0.f, (y - laser.y) / dir.y);
                if (mode == Tactics) {
                    int c = tactical->pick(cursor);
                    if (c >= 0) y = tactical->at(c).y;
                } else
                    y = w.height(cursor.x, cursor.z);
            }
            if (mode == Tactics) cell = tactical->pick(cursor);
            if (mode == Strategy && inside(cursor)) {
                float best = 1e8f;
                for (auto& u : w.units)
                    if (u.alive()) {
                        V v = u.p + up * (u.building() ? 2.f : 1.f) - laser;
                        float d = dot(v, dir), radius = std::max(u.building() ? 3.f : 1.7f, .027f * zoom);
                        float score = (v - dir * d).len() / radius;
                        if (score < 1 && d > 0 && score < best) {
                            best = score;
                            hover = u.id;
                        }
                    }
            }
        } else
            cursor = laser + dir * 500;
    }
    void align() {
        angle = mode == Tactics ? pi * .25f : 0;
        tableAngle = 0;
        tilt = 55;
        boardFocus = {};
        openSheet(Playing);
        if (mode == Flight) {
            pilot.roll = 0;
            pilot.pitch = 0;
        }
    }
    int key() const { return pointing && !seat.cue && !preview ? Hud::pick(menu, mode, hudX, hudY) : -1; }
    bool over() const { return preview || key() >= 0; }
    void openSheet(Sheet sheet) {
        preview = baseline = false;
        menu = sheet;
        downKey = -1;
        drag = grabbing = false;
        nextNudge = 0;
    }
    void adjust(double now, const Input& in, int hit) {
        if (menu != ComfortMenu && menu != SeatMenu && !tuning(menu)) return;
        bool dragging = downKey >= 120 && in.trigger;
        int row = (dragging ? downKey : hit) - 120;
        if (row < 0 || row >= Preferences::rows(menu) || !pointing) return;
        int index = Preferences::start(menu) + row;
        auto bounds = Preferences::controls[index];
        int& value = prefs.value[index];
        if (dragging) {
            auto t = sat((hudX - Hud::trackMin) / (Hud::trackMax - Hud::trackMin));
            value = bounds.low + int(std::round(t * (bounds.high - bounds.low)));
        } else if (std::abs(in.rx) < .4f)
            nextNudge = 0;
        else if (now >= nextNudge) {
            value = std::clamp(value + (in.rx > 0 ? 1 : -1), bounds.low, bounds.high);
            nextNudge = now + (nextNudge ? .12 : .36);
        }
    }
    void clearSelection() {
        for (auto& a : w.units) a.selected = false;
    }
    void select(bool army) {
        for (auto& a : w.units)
            a.selected = a.side == 0 && a.alive() && a.mobile() && (army ? a.weapon() : a.group == group);
    }
    void order(V p, int id) {
        int j = 0;
        for (auto& a : w.units)
            if (a.selected && a.alive()) {
                if (a.building()) {
                    a.goal = p;
                    continue;
                }
                if (!a.mobile()) continue;
                V dest = p + polar(j * 2.39996f, 3.1f * std::sqrt(float(j)));
                if (inside(dest) && !w.live(id) && w.freeCell(tile(dest)))
                    dest = w.ground(dest);
                else
                    dest = p;
                w.command(a, dest, a.k == Truck && id < 0 ? -2 : id);
                j++;
            }
        w.effects.push_back({p, {}, w.visual, .65f, 2, 0});
    }
    void release() {
        if (!inside(cursor)) return;
        if (buildKind >= 0) {
            if (w.build(Kind(buildKind), cursor)) buildKind = -1;
        } else if (repair) {
            if (w.live(hover) && w.units[hover].side == 0) {
                auto& u = w.units[hover];
                int cost = std::min(w.grid[0].credits, int(std::ceil((spec[u.k].hp - u.hp) / 3)));
                w.grid[0].credits -= cost;
                u.hp = std::min(float(spec[u.k].hp), u.hp + cost * 3);
                w.effects.push_back({u.p, u.p + up * 4, w.visual, .8f, 3, 0});
            }
            repair = false;
        } else if (dist(start, cursor) > std::max(.65f, .04f * zoom)) {
            if (w.live(picked) && w.units[picked].side == 0) {
                if (!w.units[picked].selected) {
                    clearSelection();
                    w.units[picked].selected = true;
                }
                order(cursor, hover);
            } else {
                clearSelection();
                for (auto& a : w.units)
                    if (a.alive() && a.side == 0 && a.mobile() && (a.p.x - start.x) * (a.p.x - cursor.x) <= 0 &&
                        (a.p.z - start.z) * (a.p.z - cursor.z) <= 0)
                        a.selected = true;
            }
        } else if (w.live(hover) && w.units[hover].side == 0 && w.units[hover].k != Ore) {
            clearSelection();
            w.units[hover].selected = true;
        } else
            order(cursor, hover);
    }
    void press(int k) {
        if (k == 99 || k < 0) return;
        if (k == 91) {
            openSheet(MainMenu);
            return;
        }
        if (k == 92) {
            if (mode == Flight)
                pilot.requestLanding(w);
            else
                enter(mode == Strategy ? Walk : Strategy);
            return;
        }
        if (menu == PlanetMenu) {
            int i = k - 100;
            if (i == 2 || i == 6)
                cargo = std::clamp(cargo + (i == 2 ? 100 : -100), 0, w.grid[0].credits);
            else if (i == 4 || i == 8)
                openSheet(MainMenu);
            else {
                destination = neighbor(i);
                if (destination == sector) openSheet(Playing);
            }
            return;
        }
        if (k == 141) { openSheet(ArcadeMenu); return; }
        if (k == 140 || (k >= 150 && k < 155)) {
            openSheet(Playing);
            museum.begin(k == 140 ? -1 : k-150);
            return;
        }
        if (k >= 100) {
            switch (k) {
            case 100:
                openSheet(Playing);
                break;
            case 101:
                openSheet(ComfortMenu);
                break;
            case 102:
                openSheet(GraphicsMenu);
                break;
            case 103:
                enter(mode == Tactics ? Strategy : Tactics);
                break;
            case 104:
                openSheet(PlanetMenu);
                cargo = 0;
                break;
            case 105:
                seat.pending = true;
                openSheet(Playing);
                break;
            case 106:
                if (mode == Flight)
                    pilot.assist = !pilot.assist;
                else if (mode == Tactics)
                    tactical->end(w);
                else
                    paused = !paused;
                openSheet(Playing);
                break;
            case 108:
                if(portal.mine){portal.home();openSheet(Playing);}
                else quit = true;
                break;
            case 111:
                openSheet(MainMenu);
                break;
            case 112:
                prefs.reset(menu);
                break;
            case 113:
                openSheet(menu == GraphicsMenu ? PerfMenu : menu == PerfMenu ? TimingMenu :
                          menu == TimingMenu ? GraphicsMenu : menu == SeatMenu ? ComfortMenu : SeatMenu);
                break;
            }
            return;
        }
        if (mode == Flight) {
            if (k == 60) pilot.assist = !pilot.assist;
            if (k == 61) pilot.level = !pilot.level;
            if (k == 62) pilot.velocity = {};
            return;
        }
        if (mode == Tactics) {
            auto& b = *tactical;
            if (k < 4 && k >= 0 && b.team[k].hp > 0 && !b.team[k].out) b.active = k;
            if (k == 4) b.end(w);
            if (k >= 5 && k <= 11) b.action = Encounter::Action(k - 5);
            if (k == 12) angle += pi * .5f;
            if (k == 13) angle -= pi * .5f;
            if (k == 14) boardFocus = b.at(22).flat();
            if (k == 19) boardFocus = {};
            if (k >= 15 && k <= 18 && b.result) {
                tactical.reset();
                enter(Strategy);
                enter(Tactics);
            }
            return;
        }
        if (k == 90) {
            pivot = w.ground({std::clamp((hudX - Hud::map.cx()) / 78.f, -1.f, 1.f) * extent, 0,
                              std::clamp((hudY - Hud::map.cy()) / 78.f, -1.f, 1.f) * extent});
            return;
        }
        if (k < 0 || k >= 20) return;
        if (k < 8) {
            buildKind = k + 1;
            repair = false;
            return;
        }
        if (k <= 12) {
            w.train(Kind(k + 1));
            return;
        }
        if (k == 13) repair = !repair;
        if (k == 14) select(true);
        if (k == 15)
            for (auto& a : w.units)
                if (a.selected) {
                    a.p = a.pos(w.time);
                    a.moving = false;
                    a.hold = true;
                    a.order = -1;
                    a.goal = a.p;
                }
        if (k == 16) {
            for (auto& a : w.units)
                if (a.selected) a.group = group;
            w.note("GROUPE " + num(group) + " MEMORISE");
        }
        if (k == 17) {
            if (prev.grip > .5f) group = group % 4 + 1;
            select(false);
        }
        if (k == 18) paused = !paused;
        if (k == 19) pivot = w.units[w.hq[0]].p;
    }
    void stepFrame(double now, Input in) {
        float dt = last ? float(std::clamp(now - last, 0., .25)) : 0;
        last = now;
        if (!in.focus) {
            drag = grabbing = wasFocused = false;
            downKey = -1;
            prev = in;
            cameraPose(in);
            return;
        }
        if (seat.cue > 0) {
            downKey = -1;
            drag = grabbing = false;
            prev = in;
            cameraPose(in);
            return;
        }
        if (!wasFocused) {
            prev = in;
            wasFocused = true;
        }
        bool click = in.trigger && !prev.trigger, upClick = !in.trigger && prev.trigger;
        bool back = menu && in.b && !prev.b;
        if (!in.trigger)
            triggerCaptured = false;
        else if (menu)
            triggerCaptured = true;
        if (in.y && !prev.y)
            openSheet(menu ? Playing : MainMenu);
        else if (back)
            openSheet(menu == MainMenu ? Playing : MainMenu);
        baseline = tuning(menu) && in.x;
        preview = baseline || ((menu == ComfortMenu || menu == SeatMenu || tuning(menu)) && in.a);
        if (preview) downKey = -1;
        if (!menu && in.x && !prev.x) {
            if (mode == Strategy) paused = !paused;
            if (mode == Tactics) tactical->end(w);
            if (mode == Flight) pilot.assist = !pilot.assist;
        }
        if (!back && !menu && in.b && !prev.b) {
            if (mode == Walk) {
                if (pilot.nearShip())
                    enter(Flight);
                else
                    w.note("NAVETTE / LOSANGE OR SUR LA CARTE");
            } else if (mode == Flight)
                pilot.requestLanding(w);
            else if (buildKind >= 0 || repair || drag) {
                buildKind = -1;
                drag = repair = false;
            } else if (mode == Tactics)
                tactical->action = Encounter::Move;
            else if (mode == Strategy)
                clearSelection();
        }
        if (!menu && mode == Strategy && in.a && !prev.a) select(true);
        if (!menu) {
            if (mode == Strategy || mode == Tactics) {
                auto& z = mode == Strategy ? zoom : tacticalZoom;
                if (in.lift > .5f)
                    tilt = std::clamp(tilt + in.ry * dt * 45, 25.f, 90.f);
                else
                    z = std::clamp(z * std::exp(-in.ry * dt * 1.55f), mode == Strategy ? 3.f : 8.f,
                                   mode == Strategy ? 2800.f : 60.f);
                angle -= in.rx * dt * 1.6f;
                auto motionDelta = view(angle).turn({in.lx, 0, -in.ly}) * (dt * z * .7f);
                if (mode == Strategy)
                    pivot = pivot + motionDelta;
                else {
                    boardFocus = boardFocus + motionDelta;
                    boardFocus.x = std::clamp(boardFocus.x, -14.f, 14.f);
                    boardFocus.z = std::clamp(boardFocus.z, -14.f, 14.f);
                }
            }
            auto controls = in;
            if (mode == Walk || mode == Flight) {
                cameraPose(in);
                if (in.trigger && over()) triggerCaptured = true;
                if (triggerCaptured) controls.trigger = false;
            }
            if (mode == Walk) pilot.walk(w, controls, dt);
            if (mode == Flight) {
                float left = dt;
                while (left > .00001f) {
                    float d = std::min(.01f, left);
                    if (pilot.landing) {
                        if (pilot.descend(w, d)) {
                            enter(Walk);
                            break;
                        }
                    } else
                        pilot.fly(w, controls, d);
                    left -= d;
                }
            }
            if (outside() && !paused && w.win < 0) {
                carry += dt;
                while (carry >= .05) {
                    w.tick(.05f);
                    carry -= .05;
                }
            } else if (mode == Walk || mode == Flight) {
                w.sky += dt;
            }
        }
        if (menu != GraphicsMenu) {
            show += dt;
            w.animate(dt);
        }
        cameraPose(in);
        int k = key();
        if (click && !preview) {
            downKey = k;
            picked = hover;
            start = cursor;
            drag = !menu && mode == Strategy && ((k < 0 && inside(cursor)) || (k >= 0 && k < 8));
            if (k >= 0 && k < 8 && drag) press(k);
            if (k < 0 && mode == Tactics && !menu) tactical->play(w, cell);
        }
        adjust(now, in, k);
        if (upClick && !preview) {
            if (drag && k < 0)
                release();
            else if (k == downKey && k >= 0 && !(drag && k < 8))
                press(k);
            downKey = -1;
            drag = false;
        }
        if (!menu && mode == Strategy) {
            if (in.grip > .6f && !grabbing && !over() && inside(cursor)) {
                anchor = cursor;
                grabbing = true;
            }
            if (in.grip < .38f) grabbing = false;
            if (grabbing && dir.y < -.1f) pivot = pivot + (anchor - cursor).flat();
            pivot = w.ground({std::clamp(pivot.x, -extent, extent), 0, std::clamp(pivot.z, -extent, extent)});
            if (w.win >= 0 && in.a && !prev.a) {
                w.reset(w.seed);
                pilot = Pilot(w);
                motion.samples.clear();
                tactical.reset();
                paused = true;
                align();
                zoom = 42;
                pivot = w.units[w.hq[0]].p;
            }
        }
        cameraPose(in);
        prev = in;
    }
};
}
