#include "../maree/Save.h"
#include "../maree/Display.h"
#include <iostream>
using namespace OASIS::Maree;
static void verify(bool b, int n) {
    if (!b) throw std::logic_error("test " + std::to_string(n));
}
#define CHECK(x) verify((x), __LINE__)
int main() {
    for (unsigned seed = 0; seed < 50; seed++) {
        World w(seed);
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
        auto button = [](float x, float y) {
            return V{(x - Console::left) / Console::density, (-y - Console::top) / Console::density, -1};
        };
        frame(button(222, 98), true);
        CHECK(user->buildKind == Reactor);
        V pad{-36, 0, 72};
        auto drop = point(user->w.ground(pad));
        frame(drop, true);
        frame(drop, false);
        CHECK(user->w.units.back().k == Reactor);
        CHECK(dist(user->w.units.back().p, pad) < .1f);
        hand.y = true;
        frame({0, 0, -1}, false);
        hand.y = false;
        CHECK(user->menu);
        frame(button(400, 40), true);
        frame(button(400, 40), false);
        CHECK(user->mode == Walk);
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
    g->enter(Flight);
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
    g->menu = true;
    g->press(104);
    CHECK(g->atlas);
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
