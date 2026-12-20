#include "../maree/Save.h"
#include "../maree/Display.h"
#include <iostream>
#include <chrono>
using namespace OASIS::Maree;
static void verify(bool b, int n) {
    if (!b) throw std::logic_error("test " + std::to_string(n));
}
#define CHECK(x) verify((x), __LINE__)
int main() {
    {
        Unit u;
        u.moving=true; u.selected=true; u.leg={12,0,0}; u.arrival=2; u.order=7;
        Motion motion;
        auto pose=[&](int frame, int hz) {
            double t=frame/72.;
            return motion.pose(u,{0,0,5},{0,0,-1},1,t,t,hz).p.x;
        };
        CHECK(pose(0,24)==0 && pose(1,24)==0 && pose(2,24)==0);
        CHECK(pose(3,24)>.24f && pose(4,72)>.32f);
        u.order=9;
        CHECK(pose(5,24)>.41f);
        u.moving=false;
        u.p=u.leg;
        CHECK(pose(6,24)==12);
        auto game=std::make_unique<Game>(Strategy,1993);
        game->last=1.;
        game->prefs.value[Readouts]=12;
        display(*game,true);
        auto first=game->hudRevision;
        game->last+=1./72.;
        display(*game,true);
        CHECK(game->hudRevision==first);
        game->pointing=true;
        game->hudX=Hud::hamburger.cx();game->hudY=Hud::hamburger.cy();
        display(*game,true);
        CHECK(game->hudRevision>first && game->console.data[13].f==game->hudX);
    }
    {
        Seat seat;
        V pose{3, 1.27f, -2};
        Q q = view(.72f, .39f, -.35f);
        Q flipped{-q.x, -q.y, -q.z, -q.w};
        CHECK(!seat.track(10, true, false, {}, {}));
        CHECK(seat.cue == 3);
        CHECK(!seat.track(11, true, false, {}, q) && seat.cue == 2);
        CHECK(!seat.track(12, true, false, {}, q) && seat.cue == 1);
        CHECK(seat.track(13, true, false, pose, Seat::middle(q, flipped)) && seat.cue == 4);
        V aim{.3f, -.1f, -.5f};
        CHECK((seat.position(pose + q.turn(aim)) - aim).len() < 1.e-5f);
        CHECK((seat.relative.turn(up) - up).len() < 1.e-5f);
        for (float x : {-.032f, .032f}) {
            V eye{x, 0, 0};
            CHECK((seat.position(pose + q.turn(eye)) - eye).len() < 1.e-5f);
        }
        CHECK(!seat.track(14, true, true, {}, q) && seat.cue == 3);
        CHECK(!seat.track(15, false, false, {}, q) && seat.cue == 0);
        CHECK(!seat.track(16, true, false, {}, q) && seat.cue == 3);
        CHECK(seat.track(19, true, false, {}, {}));
        CHECK(seat.position(aim).x == aim.x);
    }
    for (int seed = 0; seed < 200; seed++) {
        int n = 0;
        for (int i = 0; i < 100; i++) n += Encounter::optimum(seed, i);
        CHECK(n == 62);
    }
    {
        auto g = std::make_unique<Game>(Strategy, 1993);
        auto& w = g->w;
        auto& p = g->pilot;
        Input hand;
        hand.focus = true;
        double t = 0;
        auto tick = [&] { g->stepFrame(1 + (t += 1. / 72), hand); };
        tick();
        auto pivot = g->pivot;
        g->angle = .45f;
        g->tilt = 29;
        g->press(105);
        CHECK(g->seat.pending);
        g->align();
        tick();
        CHECK(g->angle == 0 && g->tilt == 55 && dist(g->pivot, pivot) < .001f);
        CHECK(std::abs(g->rig.turn({1, 0, 0}).y) < 1.e-6f);
        g->enter(Flight);
        CHECK(g->mode == Strategy);
        g->press(92);
        CHECK(g->mode == Walk && p.nearShip());
        hand.b = true;
        tick();
        CHECK(g->mode == Flight && g->outside());
        hand.b = false;
        hand.lift = 1;
        for (int i = 0; i < 100; i++) tick();
        CHECK(p.ship.y > 10);
        hand.lift = 0;
        hand.b = true;
        tick();
        hand.b = false;
        CHECK(p.landing);
        for (int i = 0; i < 240; i++) tick();
        CHECK(g->mode == Walk && p.nearShip());
        hand.b = true;
        tick();
        hand.b = false;
        tick();
        p.ship = Pilot::gate(w);
        hand.b = true;
        tick();
        hand.b = false;
        tick();
        CHECK(p.below && !g->outside());
        hand.b = true;
        tick();
        hand.b = false;
        tick();
        CHECK(!p.below && g->outside());
        auto ore = w.nearest({}, 150, [](auto& a) { return a.k == Ore; });
        CHECK(ore >= 0);
        int money = w.grid[0].credits;
        p.pulse(w, w.units[ore].p + up * 10, up * (-1));
        CHECK(w.grid[0].credits == money + 15);
        g->enter(Walk);
        int relay = w.nearest({}, 2000, [](auto& a) { return World::relay(a); });
        CHECK(relay >= 0);
        auto& tower = w.units[relay];
        p.feet = tower.p + V{4, 0, 0};
        int watts = w.grid[0].supply;
        hand.trigger = true;
        tick();
        tick();
        CHECK(w.grid[0].credits == money + 195 && w.grid[0].supply == watts + 25 && p.fragments == 0);
        bool built = false;
        for (int i = 0; i < 16 && !built; i++) built = w.build(Reactor, tower.p + polar(i * pi / 8, 18));
        CHECK(built);
        for (int i = 0; i < 140; i++) w.tick(.05f);
        CHECK(w.units.back().active && w.units.back().link == relay);
        for (auto kind : {Base, Refinery, Reactor, Works, Hangar, Barracks}) {
            int id = w.spawn(kind, 0, {-84.f + int(kind) * 6, 0, 120});
            g->clearSelection();
            w.units[id].selected = true;
            g->enter(Tactics);
            CHECK(!g->outside() && g->tactical->base == id);
            auto& e = *g->tactical;
            for (int i = 4; i < 8; i++) e.team[i].hp = 0;
            CHECK(!e.path(e.team[0].cell, Encounter::slot(7, 2)).empty());
            e.intel = true;
            for (int i = 0; i < 4; i++) e.team[i].out = true;
            e.outcome(w);
            CHECK(e.result == 1 && w.units[id].charge == 1);
            if (kind == Works || kind == Hangar || kind == Barracks) CHECK(w.units[id].queue.size() == 1);
            g->enter(Strategy);
            CHECK(g->outside() && w.effects.empty());
        }
    }
    for (unsigned seed = 0; seed < 50; seed++) {
        World w(seed);
        CHECK(std::count_if(w.units.begin(), w.units.end(), World::relay) == 24);
        Pilot p(w);
        CHECK(p.nearShip() && Pilot::clearPad(w, p.ship));
        for (auto& a : w.units)
            if (a.k < Ore) CHECK(a.p.y > w.sea());
        CHECK(w.beach().y > w.sea());
        for (int j = 0; j < 900; j++) {
            w.tick(.05f);
            w.animate(.05);
        }
        CHECK(w.grid[0].credits > 850);
        auto& a = w.units[w.hq[0]];
        auto& b = w.units[w.hq[1]];
        Unit courier;
        courier.k = Guard;
        courier.p = a.p;
        for (int i = 0; i < 200 && dist(courier.p, b.p) > 7; i++) courier.p = w.site(w.route(courier, b.p));
        CHECK(dist(courier.p, b.p) < 7);
    }
    {
        auto user = std::make_unique<Game>(Strategy, 1993);
        Input hand;
        hand.focus = true;
        double now = 1;
        auto frame = [&](V aim, bool down) {
            hand.dir = aim.unit();
            hand.trigger = down;
            user->stepFrame(now, hand);
            now += 1. / 72.;
            display(*user);
        };
        frame({0, 0, -1}, false);
        auto point = [&](V p) { return user->rig.inv().turn(p - user->camera); };
        auto unit = point(user->w.units[6].p + up);
        frame(unit, true);
        frame(unit, false);
        CHECK(user->w.units[6].selected);
        V goal{-42, 0, 30};
        auto target = point(user->w.ground(goal));
        frame(target, true);
        frame(target, false);
        CHECK(dist(user->w.units[6].goal, goal) < 1);
        auto button = [&](int x, int y) {
            auto plane = Hud::plane(user->prefs, user->menu, false);
            return V{plane.center.x + (x - Hud::width * .5f) / plane.pixels,
                     plane.center.y - (y - Hud::height * .5f) / plane.pixels, -plane.center.z};
        };
        auto tap = [&](Box box) {
            auto dir = button(box.cx(), box.cy());
            frame(dir, true);
            frame(dir, false);
        };
        auto reactor = Hud::action(0);
        frame(button(reactor.cx(), reactor.cy()), true);
        CHECK(user->buildKind == Reactor);
        V pad{-36, 0, 72};
        auto drop = point(user->w.ground(pad));
        frame(drop, true);
        frame(drop, false);
        CHECK(user->w.units.back().k == Reactor);
        CHECK(dist(user->w.units.back().p, pad) < .1f);
        CHECK(user->console.pixels[127 * Hud::width + 388] == 0);
        auto compareRefresh = [&] {
            display(*user);
            auto copy = std::make_unique<Console>(user->console);
            user->painted = -1;
            display(*user);
            CHECK(copy->pixels == user->console.pixels);
        };
        compareRefresh();
        user->w.grid[0].credits = 100;
        compareRefresh();
        auto previous = user->w.grid[0].credits;
        frame(button(reactor.cx(), reactor.cy()), false);
        compareRefresh();
        CHECK(user->w.grid[0].credits == previous);
        CHECK(std::abs(user->console.data[13].f - reactor.cx()) < .1f);
        CHECK(Hud::pick(Playing, Strategy, 388, 130) < 0);
        CHECK(Hud::pick(Playing, Walk, 725, 128) < 0);
        CHECK(Hud::pick(Playing, Strategy, 242, 4) < 0);
        CHECK(Hud::pick(Playing, Strategy, 170, 79) < 0);
        tap(Hud::swap);
        CHECK(user->mode == Walk);
        compareRefresh();
        int relic = user->w.nearest({}, 200, [](auto& a) { return a.k == Relic; });
        CHECK(relic >= 0);
        user->pilot.feet = user->w.units[relic].p + V{3, 0, 0};
        frame(button(Hud::swap.cx(), Hud::swap.cy()), true);
        frame(button(395, 114), true);
        frame(button(395, 114), false);
        CHECK(user->pilot.fragments == 0 && user->mode == Walk);
        tap(Hud::swap);
        CHECK(user->mode == Strategy);
        tap(Hud::hamburger);
        CHECK(user->menu == MainMenu);
        compareRefresh();
        tap(Hud::tileKey(1));
        CHECK(user->menu == ComfortMenu);
        auto slide = [&](int row, int x) {
            frame(button(Hud::trackMin, Hud::slider(row).cy()), true);
            frame(button(x, Hud::slider(row).cy()), true);
            frame(button(x, Hud::slider(row).cy()), false);
        };
        auto sameCamera = user->camera;
        slide(0, Hud::trackMax);
        slide(1, Hud::trackMin);
        slide(2, Hud::trackMax);
        slide(3, Hud::trackMin);
        CHECK((user->camera - sameCamera).len() < 1.e-4f);
        CHECK(user->prefs.value[0] == 150 && user->prefs.value[1] == -22 && user->prefs.value[2] == 26 &&
              user->prefs.value[3] == 42);
        hand.a = true;
        frame({0, 0, -1}, false);
        CHECK(user->preview && user->console.data[7].v.z == 1.5f);
        hand.a = false;
        frame({0, 0, -1}, false);
        CHECK(!user->preview && user->console.data[7].v.z == 1.f);
        tap(Hud::other);
        CHECK(user->menu == SeatMenu);
        for (int i = 0; i < 3; i++) slide(i, Hud::trackMax);
        CHECK((user->rig.inv().turn(user->camera - sameCamera) * (1 / user->scale) - user->prefs.viewer()).len() <
              .0001f);
        tap(Hud::restore);
        CHECK(user->prefs.viewer().len() < .001f);
        tap(Hud::back);
        CHECK(user->menu == MainMenu);
        tap(Hud::tileKey(2));
        CHECK(user->menu == GraphicsMenu);
        for (int i = 0; i < 4; i++) slide(i, Hud::trackMax + 25);
        auto visual = user->console.data[16];
        CHECK(visual.v.x == 4 && visual.v.y == 4 && visual.v.z == 4 && visual.f == 10);
        hand.rx = -1;
        frame(button(Hud::trackMax, Hud::slider(2).cy()), false);
        hand.rx = 0;
        CHECK(user->prefs.value[9] == 3);
        double frozen = user->show;
        hand.x = true;
        frame({0, 0, -1}, false);
        CHECK(user->preview && user->baseline && user->console.data[16].v.z == 0);
        hand.x = false;
        hand.a = true;
        frame({0, 0, -1}, false);
        CHECK(user->preview && !user->baseline && user->console.data[16].v.z == 3);
        CHECK(user->show == frozen && user->prefs.value[9] == 3);
        hand.a = false;
        frame({0, 0, -1}, false);
        CHECK(!user->preview);
        tap(Hud::other);
        CHECK(user->menu == PerfMenu);
        slide(0, Hud::trackMin);
        slide(1, Hud::trackMax);
        slide(2, Hud::trackMax);
        slide(3,Hud::trackMin);
        CHECK(user->setting(TerrainHz)==24);
        CHECK(user->setting(Resolution) == 60 && user->setting(Geometry) == 30 && user->setting(Counter) == 2);
        tap(Hud::other);
        CHECK(user->menu == TimingMenu);
        for(int i=0;i<4;++i) slide(i,Hud::trackMin);
        CHECK(user->setting(Actors)==24 && user->setting(Decor)==24 && user->setting(Readouts)==12 && user->setting(ShadowsHz)==12);
        hand.x=true;
        frame({0,0,-1},false);
        CHECK(user->setting(Actors)==72 && user->setting(Resolution)==100 && user->setting(Geometry)==11);
        hand.x=false;
        frame({0,0,-1},false);
        auto config =
            std::filesystem::temp_directory_path() /
            ("interface-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".cfg");
        user->prefs.write(config);
        Preferences restored;
        restored.read(config);
        CHECK(restored.value == user->prefs.value);
        std::ofstream(config) << "MAREE-1 -8";
        restored.read(config);
        CHECK(restored.value == user->prefs.value);
        std::filesystem::remove(config);
        tap(Hud::restore);
        tap(Hud::other);
        CHECK(user->menu==GraphicsMenu);
        tap(Hud::other);
        tap(Hud::restore);
        tap(Hud::other);
        tap(Hud::other);
        tap(Hud::restore);
        CHECK(user->prefs.value[7] == 1 && user->prefs.value[10] == 6 && user->prefs.value[0] == 150);
        hand.b = true;
        frame({0, 0, -1}, false);
        hand.b = false;
        CHECK(user->menu == MainMenu);
        tap(Hud::tileKey(0));
        CHECK(!user->menu);
        tap(Hud::swap);
        CHECK(user->mode == Walk);
        hand.y = true;
        frame({0, 0, -1}, false);
        hand.y = false;
        CHECK(user->menu == MainMenu);
        tap(Hud::tileKey(1));
        tap(Hud::restore);
        tap(Hud::back);
        tap(Hud::tileKey(0));
        CHECK(user->prefs.value == Preferences{}.value);
    }
    auto g = std::make_unique<Game>(Strategy, 1993);
    auto& w = g->w;
    Input in;
    in.focus = true;
    g->stepFrame(1, in);
    CHECK(g->paused);
    g->press(14);
    CHECK(w.units[6].selected);
    g->press(16);
    g->clearSelection();
    g->press(17);
    CHECK(w.units[6].selected);
    CHECK(!w.build(Turret, w.units[0].p));
    CHECK(!w.build(Shield, {124, 0, -122}));
    CHECK(w.build(Works, {-36, 0, 72}));
    int factory = int(w.units.size()) - 1;
    CHECK(!w.train(Tank));
    for (int i = 0; i < 130; i++) w.tick(.05f);
    int beforeTraining = w.grid[0].credits;
    CHECK(w.units[factory].active);
    CHECK(w.train(Tank));
    int cash = w.grid[0].credits;
    CHECK(cash == beforeTraining - spec[Tank].cost);
    w.damage(1, 500, 1);
    for (int i = 0; i < 10; i++) w.tick(.05f);
    CHECK(w.grid[0].supply == 45);
    CHECK(w.units[factory].active);
    for (int i = 0; i < 180; i++) w.tick(.05f);
    CHECK(w.units[factory].queue.empty());
    g->enter(Tactics);
    CHECK(g->tactical.has_value());
    auto& e = *g->tactical;
    CHECK(e.base == 2);
    auto& f = e.team[0];
    int c = Encounter::slot(4, 12);
    e.play(w, c);
    CHECK(f.cell == c && f.ap == 5);
    e.action = Encounter::Smoke;
    e.play(w, c);
    CHECK(e.cells[c].smoke == 3);
    e.end(w);
    CHECK(e.turn == 2 && e.cells[c].smoke == 2);
    f.cell = Encounter::slot(7, 2);
    e.action = Encounter::Use;
    e.play(w, Encounter::slot(7, 1));
    CHECK(e.intel);
    for (int i = 0; i < 4; i++) {
        e.active = i;
        e.team[i].cell = Encounter::slot(i, 14);
        e.play(w, e.team[i].cell);
    }
    CHECK(e.result == 1 && w.eclipse() == 1);
    g->enter(Walk);
    g->pilot.dismount(w);
    g->enter(Flight);
    g->pilot.liftGate(w);
    in.ly = 1;
    in.trigger = true;
    for (int i = 1; i <= 210; i++) g->stepFrame(1 + i / 72., in);
    CHECK(g->pilot.ship.z < -10);
    CHECK(w.effects.size() < 100);
    g->enter(Walk);
    in.ly = 0;
    for (auto& a : w.units)
        if (a.k == Relic) {
            g->pilot.feet = a.p;
            g->pilot.walk(w, in, .01f);
        }
    CHECK(g->pilot.fragments == 3);
    g->enter(Strategy);
    auto path = std::filesystem::temp_directory_path() /
                ("maree-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sav");
    auto credits = w.grid[0].credits;
    g->openSheet(MainMenu);
    g->press(104);
    CHECK(g->menu == PlanetMenu);
    g->press(102);
    g->press(105);
    Archive::travel(*g);
    CHECK(g->sector == 1 && g->colonies.contains(0) && g->w.grid[0].credits == 950);
    auto otherSeed = w.seed;
    g->destination = 0;
    Archive::travel(*g);
    CHECK(w.grid[0].credits == credits - 100 && g->sector == 0 && otherSeed != w.seed);
    Archive::save(*g, path);
    auto h = std::make_unique<Game>(Walk, 1993);
    Archive::restore(*h, path);
    std::filesystem::remove(path);
    CHECK(h->colonies.contains(1));
    CHECK(h->pilot.fragments == 3 && h->w.grid[0].credits == w.grid[0].credits && h->tactical->result == 1);
    CHECK(h->w.units.size() == w.units.size() && h->pilot.ship.z == g->pilot.ship.z);
    for (int i = 0; i < 300; i++) {
        h->w.tick(.05f);
        w.tick(.05f);
    }
    CHECK(h->w.grid[0].credits == w.grid[0].credits);
    CHECK(h->w.units.size() == w.units.size());
    World lost;
    for (int i = 0; i < 6000 && lost.win < 0; i++) {
        lost.tick(.05f);
        lost.animate(.05);
    }
    CHECK(lost.win == 1);
    World win;
    for (int i = 0; i < 20; i++) {
        int j = win.spawn(i % 2 ? Tank : Howitzer, 0, {-45.f + i * 3, 0, 30});
        win.command(win.units[j], win.units[win.hq[1]].p, win.hq[1]);
    }
    for (int i = 0; i < 4000 && win.win < 0; i++) {
        win.tick(.05f);
        win.animate(.05);
    }
    CHECK(win.win == 0);
    std::cout << "OK 50 cartes, economie, reseau, selection, recrutement, tactique, marche, vol, reprise, victoire et "
                 "defaite\n";
}
