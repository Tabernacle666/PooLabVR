#pragma once
#include "Game.h"

namespace OASIS::Maree {
inline void display(Game& g) {
    auto& c = g.console;
    auto& w = g.w;
    auto& p = g.pilot;
    using C = Console;
    auto& rows = c.data;
    rows[0] = {g.rig.turn({1, 0, 0}), g.scale};
    rows[1] = {g.rig.turn(up), float(g.show)};
    rows[2] = {g.rig.turn({0, 0, -1}), g.menu ? 4.f : float(g.mode)};
    rows[3] = {g.camera, w.sea()};
    rows[4] = {g.cursor - g.camera, w.eclipse()};
    rows[5] = {g.laser - g.camera, g.over() ? 0.f : 1.f};
    rows[6] = {g.dir, 0};
    rows[8] = {{}, g.mode == Tactics && g.tactical->dark ? 1.f : 0.f};
    rows[11] = {{}, float(g.mode)};
    rows[12] = {};
    if (!g.menu && g.mode == Walk) {
        int relic = w.nearest(g.camera, 500, [](auto& a) { return a.k == Relic && a.charge < 1; });
        if (relic >= 0) rows[12] = {w.units[relic].p + up * 8 - g.camera, 1};
        return;
    }
    c.pixels.fill(C::Dark);
    int hit = g.key();
    auto put = [&](int i, std::string label, bool on = false, C::Ink ink = C::Lit) {
        c.key(162 + i % 5 * 128, 77 + i / 5 * 41, 124, 38, label, hit == i, on, ink);
    };
    if (g.menu) {
        std::string list[] = {"STRATEGIE",
                              "MARCHE",
                              "VOL",
                              "TACTIQUE",
                              "PLANETE",
                              "RECENTRER",
                              p.assist ? "FREIN AUTO" : "INERTIE",
                              p.level ? "HORIZON" : "ROULIS LIBRE",
                              "QUITTER"};
        if (g.atlas) {
            list[0] = "ORIGINE";
            list[2] = "+100";
            list[6] = "-100";
            list[8] = "RETOUR";
            list[4] = num(g.sector & 65535u) + " / " + num(g.sector >> 16) + "  MIN " + num(g.cargo);
            for (int j : {1, 3, 5, 7}) {
                list[j] = j == 1 ? "NORD" : j == 3 ? "OUEST" : j == 5 ? "EST" : "SUD";
                list[j] += g.colonies.contains(g.neighbor(j)) ? "  COLONIE" : "  INCONNU";
            }
        }
        for (int i = 0; i < 9; i++)
            c.key(i % 3 * 266 + 1, i / 3 * 80 + 1, 263, 77, list[i], hit == 100 + i, g.atlas ? i == 4 : g.mode == i);
    } else if (g.mode == Tactics) {
        auto& b = *g.tactical;
        for (int i = 0; i < 225; i++) {
            int id = b.who(i);
            auto& cell = b.cells[i];
            c.rect(5 + 10 * (i % 15), 4 + 10 * (i / 15), 9, 9,
                   id >= 0                            ? (id < 4 ? C::Cyan : C::Red)
                   : cell.type == Encounter::Terminal ? C::Gold
                   : cell.hp                          ? C::Line
                                                      : C::Shade);
        }
        c.text(8, 168, "TOUR " + num(b.turn), C::Gold);
        c.text(8, 193, b.dark ? "HORS LIGNE" : "EN LIGNE", C::Cyan);
        c.text(8, 214, "Y MENU");
        c.text(166, 7, "INCIDENT  /  " + b.status, C::Gold);
        auto& a = b.team[b.active];
        c.text(166, 31, "PV " + num(a.hp) + "   PA " + num(a.ap) + "   BALISE OR   EXTRACTION SUD", C::Cyan);
        int cost = g.cell < 0 ? 0 : int(b.path(a.cell, g.cell).size());
        c.text(166, 55, "TRAJET " + num(cost) + " PA     A COUVERT DERRIERE LES CAISSES");
        const char* names[] = {"CHEF",     "TIREUR",  "MEDECIN", "TECH",     "FIN TOUR", "MARCHE",  "TIR 2", "USAGE 1",
                               "VEILLE 2", "FUMEE 2", "SOINS 2", "REBOND 3", "PIVOT G",  "PIVOT D", "MENU"};
        for (int i = 0; i < 15; i++) put(i, names[i], i == b.active || i == 5 + b.action);
        for (int i = 0; i < 4; i++) {
            auto& f = b.team[i];
            if (b.result)
                put(15 + i, "REJOUER");
            else
                c.text(171 + i * 128, 214,
                       f.out       ? "SORTI"
                       : f.hp <= 0 ? "PERDU"
                                   : num(f.hp) + " / " + num(f.ap),
                       C::Cyan);
        }
        put(19, "MENU");
    } else if (g.mode == Flight) {
        c.text(16, 12,
               "ABYSSE  /  PUITS " + num(1 + std::max(0, int(-p.ship.z / Pilot::spacing))) + "  /  " +
                   num(-p.ship.z / 1000) + " KM",
               C::Gold, 3);
        c.text(16, 50,
               "COQUE " + num(p.hull) + "   ENERGIE " + num(p.energy) + "   VITESSE " + num(p.velocity.len() * 3.6) +
                   " KM/H",
               C::Cyan);
        c.text(16, 82, "CHALEUR " + num(p.heat) + "   NEUTRALISES " + num(p.kills) + "   Y MENU");
        c.text(16, 115,
               p.ship.z < -Pilot::length + 40 ? "ARRIVEE / PUITS TRAVERSE" : "BRISER LES ROTORS / ELIMINER LES DRONES",
               C::Gold);
        for (int j = 0; j < 4; j++) {
            const char* label[] = {p.assist ? "FREIN AUTO" : "INERTIE", p.level ? "HORIZON" : "LIBRE", "STOP", "MENU"};
            c.key(j * 200 + 1, 165, 196, 70, label[j], hit == 60 + j);
        }
    } else {
        auto& grid = w.grid[0];
        int n = 0, queued = 0;
        std::string queue;
        c.rect(3, 3, 154, 154, C::Shade);
        for (int i = 0; i < 5; i++) {
            c.rect(4 + i * 38, 4, 1, 152, C::Line);
            c.rect(4, 4 + i * 38, 152, 1, C::Line);
        }
        auto radar = [&](V p, int size, uint32_t color) {
            c.rect(80 + int(p.x * 76 / extent) - size / 2, 80 + int(p.z * 76 / extent) - size / 2, size, size, color);
        };
        for (auto& a : w.units)
            if (a.alive()) {
                n += a.selected;
                radar(a.p,
                      a.k == Base    ? 9
                      : a.building() ? 5
                                     : 3,
                      a.k == Ore    ? C::Gold
                      : a.selected  ? C::Lit
                      : a.side == 0 ? C::Cyan
                      : a.side == 1 ? C::Red
                                    : C::Line);
                if (a.side == 0 && !a.queue.empty()) {
                    queued += int(a.queue.size());
                    if (queue.empty())
                        queue =
                            spec[a.queue.front()].name + std::string(" ") + num(std::max(0., a.finish - w.time)) + "S";
                }
            }
        radar(g.pivot, 7, C::Lit);
        radar(g.pivot, 5, C::Dark);
        c.text(8, 167, "SEL " + num(n), C::Cyan);
        c.text(8, 189, "FILE " + num(queued), C::Gold);
        c.text(8, 211, queue);
        c.text(168, 6,
               "MIN " + num(grid.credits) + "  MW " + num(grid.load) + "/" + num(grid.supply) + "  ACCU " +
                   num(grid.reserve) + "  T " + num(w.time),
               C::Gold);
        std::string s;
        if (w.win >= 0)
            s = w.win ? "QG PERDU   A REJOUER" : "VICTOIRE   A REJOUER";
        else if (w.expiry > w.visual)
            s = w.message;
        else if (g.buildKind >= 0)
            s = "POSER " + std::string(spec[g.buildKind].name) + "   B ANNULER";
        else if (g.repair)
            s = "VISER UN ALLIE BLESSE";
        else if (w.live(g.hover)) {
            auto& a = w.units[g.hover];
            s = spec[a.k].name + std::string("  PV ") + num(a.hp) + (a.active ? "" : "  HORS LIGNE");
            if (a.k == Truck) s += "  CHARGE " + num(a.load);
            if (a.k == Shield) s += "  CHAMP " + num(a.charge);
        } else
            s = "DETRUIRE LE QG ROUGE  /  Y ECHELLES";
        c.text(168, 31, s.substr(0, 52), C::Cyan);
        c.text(168, 55, g.paused ? "PAUSE   X LANCER    A ARMEE    B ANNULER" : "GACHETTE ORDRE   GRIP TABLE   X PAUSE");
        for (int i = 0; i < 13; i++) {
            auto& item = spec[i + 1];
            put(i, item.name, g.buildKind == i + 1, grid.credits >= item.cost ? C::Lit : C::Red);
            c.text(i % 5 * 128 + 167, 79 + i / 5 * 41, num(item.cost), C::Gold, 1);
        }
        put(13, "REPARER", g.repair);
        put(14, "ARMEE");
        put(15, "TENIR");
        put(16, "MEMO " + num(g.group));
        put(17, "GROUPE " + num(g.group));
        put(18, g.paused ? "LANCER" : "PAUSE", g.paused);
        put(19, "MENU");
    }
    if (g.over()) {
        int x = int(g.hudX), y = int(g.hudY);
        c.rect(x - 8, y - 1, 17, 3, C::Gold);
        c.rect(x - 1, y - 8, 3, 17, C::Gold);
    }
}
}
