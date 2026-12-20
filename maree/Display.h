#pragma once
#include "Menus.h"

namespace OASIS::Maree {
inline void paintMap(Game& g) {
    using C = Console;
    auto& c = g.console;
    auto& w = g.w;
    auto& p = g.pilot;
    c.fill(Hud::map, g.key() == 90 ? C::Cyan : C::Line);
    c.rect(1, 1, 162, 162, C::Dark);
    if (g.mode == Tactics) {
        auto& b = *g.tactical;
        for (int i = 0; i < 225; i++) {
            int id = b.who(i);
            auto& a = b.cells[i];
            c.rect(7 + i % 15 * 10, 7 + i / 15 * 10, 9, 9,
                   id >= 0                         ? (id < 4 ? C::Cyan : C::Red)
                   : a.type == Encounter::Terminal ? C::Gold
                   : a.hp                          ? C::Line
                                                   : C::Shade);
        }
        return;
    }
    if (g.mode == Flight && p.below) {
        int section = 1 + std::clamp(int(-p.ship.z / Pilot::spacing), 0, Pilot::stations - 1);
        c.center(82, 23, "PUITS", C::Cyan);
        c.center(82, 60, num(section), C::Gold, 4);
        c.center(82, 97, num(-p.ship.z / 1000) + " KM");
        c.rect(12, 121, 140, 8, C::Line);
        c.rect(12, 121, int(140 * sat(-p.ship.z / Pilot::length)), 8, C::Cyan);
        c.center(82, 145, "B SURFACE");
        return;
    }
    bool local = g.mode == Walk;
    V origin = local ? p.feet : V{};
    float radius = local ? 156.f : extent, unit = radius / 78;
    g.mapImage.update(w, origin, radius);
    for (int y = 0; y < 156; y++)
        std::copy_n(g.mapImage.terrain.data() + y * 156, 156, c.pixels.data() + (y + 4) * C::width + 4);
    for (int j = -1; j <= 1; j++) {
        c.rect(82 + j * 39, 4, 1, 156, C::Line);
        c.rect(4, 82 + j * 39, 156, 1, C::Line);
    }
    auto marker = [&](V v, int size, uint32_t rgb, bool clamp = false) {
        auto delta = (v - origin).flat() * (1 / unit);
        float d = std::max(std::abs(delta.x), std::abs(delta.z));
        if (d > 73 && clamp) delta = delta * (73 / d);
        int x = 82 + int(std::round(delta.x)), y = 82 + int(std::round(delta.z));
        if (d <= 76 || clamp) c.rect(x - size / 2, y - size / 2, size, size, rgb);
        return std::pair{x, y};
    };
    for (auto& a : w.units)
        if (a.alive() && a.k == Ore) marker(a.p, local ? 3 : 2, C::Gold);
    for (auto& a : w.units)
        if (a.alive() && a.k != Ore) {
            if (a.k == Relic)
                marker(a.p, 5, a.charge > 0 ? C::Cyan : C::Hover);
            else if (a.side < 2)
                marker(a.p, a.k == Base ? 8 : a.building() ? 5 : 3, a.selected ? C::Lit : a.side ? C::Red : C::Cyan);
        }
    V focus = g.mode == Strategy ? g.pivot : local ? p.feet : p.ship;
    auto [x, y] = marker(focus, 5, C::Lit, true);
    auto f = g.rig.turn(g.prev.look).flat().unit();
    c.line(x, y, std::clamp(x + int(f.x * 11), 2, 161), std::clamp(y + int(f.z * 11), 2, 161), 2, C::Lit);
    if (g.mode != Flight) {
        auto [sx, sy] = marker(p.ship, 2, C::Gold, true);
        for (int i : {-1, 1})
            for (int j : {-1, 1}) c.line(sx + i * 6, sy, sx, sy + j * 6, 2, C::Gold);
    } else
        marker(Pilot::gate(w), 7, C::Gold, true);
    c.text(7, 7, "N", C::Lit);
}
inline void paintHud(Game& g) {
    using C = Console;
    auto& c = g.console;
    auto& w = g.w;
    auto& p = g.pilot;
    int hit = g.key();
    paintMap(g);
    paintSwitches(g);
    c.fill(Hud::info, C::Dark);
    c.rect(0, 170, 242, 2, C::Line);
    auto info = [&](int row, const std::string& text, uint32_t color = C::Lit) {
        c.center(121, 186 + row * 24, text.substr(0, 19), color);
    };
    auto caption = [&](int row, const std::string& text, uint32_t ink) {
        c.text(530, 7 + row * 25, text.substr(0, 45), ink);
    };
    auto put = [&](int i, const std::string& name, bool on = false, uint32_t ink = C::Lit) {
        c.key(Hud::action(i), name, hit == i, on, ink);
    };
    if (g.mode == Walk) {
        int relic = w.nearest(p.feet, 4000, [](auto& a) { return a.k == Relic && a.charge < 1; });
        if (relic >= 0) c.data[12] = {w.units[relic].p + up * 8 - g.camera, 1};
        info(0, "NAVETTE " + num(dist(p.feet, p.ship)) + " M", C::Gold);
        if (p.nearShip())
            info(1, "B / EMBARQUER", C::Cyan);
        else if (relic >= 0 && dist(p.feet, w.units[relic].p) < 8)
            info(1, w.relay(w.units[relic]) ? "GACHETTE / RELAIS" : "GACHETTE / TEMPLE", C::Cyan);
        else if (w.expiry > w.visual)
            info(1, w.message, C::Cyan);
        else
            info(1, "LOSANGE OR / CARTE");
        info(2, p.oxygen < 85 ? "OXYGENE " + num(p.oxygen) + " %" : "TEMPLES " + num(p.fragments) + " / 3",
             p.oxygen < 40 ? C::Red : C::Lit);
        return;
    }
    if (g.mode == Flight) {
        c.fill(Hud::flight, C::Dark);
        info(0, "COQUE " + num(p.hull) + " %", C::Cyan);
        info(1, "ENERGIE " + num(p.energy) + " %");
        info(2, "CHALEUR " + num(p.heat), p.heat > 75 ? C::Red : C::Gold);
        c.text(530, 85,
               num(p.velocity.len() * 3.6) + " KM/H  /  " +
                   (p.below ? "ABYSSE" : "ALT " + num(p.ship.y - Pilot::floorAt(w, p.ship)) + " M"),
               C::Gold, 3);
        c.text(530, 121,
               "NEUTRALISES " + num(p.kills) +
                   (p.below ? "  /  DETRUIRE LES ROTORS" : "  /  PUITS " + num(dist(p.ship, Pilot::gate(w))) + " M"),
               C::Cyan);
        auto msg = p.below               ? (p.ship.z < -Pilot::length + 40 ? "ARRIVEE / B SURFACE" : "B / RETOUR SURFACE")
                   : p.landing           ? "APPROCHE AUTO / B ANNULER"
                   : p.atGate(w)         ? "B / PLONGER DANS LE PUITS"
                   : w.visual < w.expiry ? w.message
                                         : "B POSER / GACHETTE TIR OU EXTRACTION";
        c.text(530, 155, std::string(msg).substr(0, 45));
        const char* label[] = {p.assist ? "FREIN AUTO" : "INERTIE", p.level ? "HORIZON" : "LIBRE", "STOP"};
        for (int i = 0; i < 3; i++) c.key(Hud::instrument(i), label[i], hit == 60 + i);
        return;
    }
    if (g.mode == Tactics || !g.commands)
        c.fill(Hud::commands, C::Dark);
    else
        c.rect(Hud::commands.x, 0, Hud::commands.w, Hud::action(0).y, C::Dark);
    c.rect(520, 0, 560, 2, C::Line);
    if (g.mode == Tactics) {
        auto& b = *g.tactical;
        info(0, "TOUR " + num(b.turn), C::Gold);
        info(1, b.dark ? "HORS LIGNE" : "EN LIGNE", C::Cyan);
        info(2, "IA 62%");
        auto& a = b.team[b.active];
        caption(0, std::string(spec[b.building].name) + " / " + b.status, C::Gold);
        int cost = g.cell < 0 || g.over() ? 0 : int(b.path(a.cell, g.cell).size());
        caption(1, "PV " + num(a.hp) + "   PA " + num(a.ap) + "   TRAJET " + num(cost) + " PA", C::Cyan);
        caption(2,
                b.intel       ? "EVACUER PAR LE SUD"
                : b.turn == 1 ? "LES FAUCHEURS DRAINENT LE FLUX"
                              : b.objective(),
                C::Lit);
        const char* actions[] = {"CHEF",    "TIREUR",   "MEDECIN", "TECH",     "FIN TOUR",
                                 "MARCHE",  "TIR 2",    "USAGE 1", "VEILLE 2", "FUMEE 2",
                                 "SOINS 2", "REBOND 3", "PIVOT G", "PIVOT D",  "OBJECTIF"};
        for (int i = 0; i < 15; i++) put(i, actions[i], i == b.active || i == 5 + b.action);
        for (int i = 0; i < 4; i++) {
            auto& f = b.team[i];
            if (b.result)
                put(15 + i, "REJOUER");
            else
                c.center(Hud::action(15 + i).cx(), Hud::action(15 + i).cy(),
                         f.out       ? "SORTI"
                         : f.hp <= 0 ? "PERDU"
                                     : num(f.hp) + "/" + num(f.ap),
                         C::Cyan);
        }
        put(19, "CENTRE");
        return;
    }
    auto& grid = w.grid[0];
    int selected = 0, queued = 0;
    std::string queue;
    for (auto& a : w.units)
        if (a.alive() && a.side == 0) {
            selected += a.selected;
            queued += int(a.queue.size());
            if (queue.empty() && !a.queue.empty())
                queue = std::string(spec[a.queue.front()].name) + " " + num(std::max(0., a.finish - w.time)) + " S";
        }
    info(0, "SEL " + num(selected) + " / FILE " + num(queued), C::Cyan);
    info(1, queue.empty() ? "2640 M" : queue, C::Lit);
    info(2, g.paused ? "X / LANCER" : "X / PAUSE", C::Gold);
    caption(0,
            "MIN " + num(grid.credits) + "  MW " + num(grid.load) + "/" + num(grid.supply) + "  ACCU " +
                num(grid.reserve) + "  T " + num(w.time),
            C::Gold);
    std::string s = "DETRUIRE LE QG ROUGE";
    if (w.win >= 0)
        s = w.win ? "QG PERDU / A REJOUER" : "VICTOIRE / A REJOUER";
    else if (hit >= 0 && hit < 13) {
        auto& item = spec[hit + 1];
        s = std::string(item.name) + " / " + num(item.cost) + " MIN";
        if (item.watts) s += "   " + std::string(item.watts > 0 ? "+" : "") + num(item.watts) + " MW";
    } else if (w.expiry > w.visual)
        s = w.message;
    else if (g.buildKind >= 0)
        s = "POSER " + std::string(spec[g.buildKind].name) + " / B ANNULER";
    else if (g.repair)
        s = "VISER UN ALLIE BLESSE";
    else if (w.live(g.hover) && !g.over()) {
        auto& a = w.units[g.hover];
        s = spec[a.k].name + std::string("  PV ") + num(a.hp) + (a.active ? "" : "  HORS LIGNE");
        if (w.relay(a)) s = a.charge > 0 ? "RELAIS / 25 MW / CONSTRUCTION" : "RELAIS / ACTIVER A PIED";
        if (Encounter::eligible(a)) s += "   Y TACTIQUE";
        if (a.k == Truck) s += "  CHARGE " + num(a.load);
        if (a.k == Shield) s += "  CHAMP " + num(a.charge);
    }
    caption(1, s, C::Cyan);
    caption(2, g.paused ? "PAUSE   X LANCER   A ARMEE   B ANNULER" : "GACHETTE ORDRE   GRIP TABLE   X PAUSE", C::Lit);
    CommandState state{hit >= 0 && hit < 20 ? hit : -1, g.buildKind, g.group, 0, g.repair, g.paused};
    for (int i = 0; i < 13; i++)
        if (grid.credits >= spec[i + 1].cost) state.affordable |= 1u << i;
    if (g.commands && *g.commands == state) return;
    g.commands = state;
    for (int i = 0; i < 13; i++) {
        auto& item = spec[i + 1];
        auto box = Hud::action(i);
        bool active = g.buildKind == i + 1;
        c.key(box, "", hit == i, active);
        c.center(box.cx(), box.y + 12, i == 1 ? "RAFFIN." : item.name,
                 grid.credits < item.cost ? C::Red
                 : active                 ? C::Gold
                                          : C::Lit);
        c.center(box.cx(), box.y + 29, num(item.cost), C::Gold, 1);
    }
    put(13, "REPARER", g.repair);
    put(14, "ARMEE");
    put(15, "TENIR");
    put(16, "MEMO " + num(g.group));
    put(17, "GROUPE");
    put(18, g.paused ? "LANCER" : "PAUSE", g.paused);
    put(19, "QG");
}
inline void display(Game& g, bool throttle = false) {
    using C = Console;
    auto& c = g.console;
    auto& rows = c.data;
    auto& w = g.w;
    const auto& settings = g.prefs.value;
    rows[0] = {g.rig.turn({1, 0, 0}), g.scale};
    rows[1] = {g.rig.turn(up), float(g.show)};
    rows[2] = {g.rig.turn({0, 0, -1}), g.menu ? 4.f : float(g.mode)};
    rows[3] = {g.camera, w.sea()};
    rows[4] = {g.cursor - g.camera, w.eclipse()};
    rows[5] = {g.laser - g.camera, g.over() ? 0.f : 1.f};
    rows[6] = {g.dir, 0};
    auto plane = Hud::plane(g.prefs, g.preview ? Playing : g.menu, g.seat.cue > 0);
    rows[7] = {plane.center, plane.pixels};
    rows[8] = {{}, g.mode == Tactics && g.tactical->dark ? 1.f : 0.f};
    rows[9] = {g.rig.turn(g.seat.offset), float(g.seat.cue)};
    rows[10] = {};
    rows[11] = {{g.pilot.below ? 1.f : 0.f, 0, 0}, float(g.mode)};
    rows[12] = {};
    auto head = g.rig * g.seat.relative;
    rows[13] = {head.turn({1, 0, 0}), g.key() >= 0 ? g.hudX : -100.f};
    rows[14] = {head.turn(up), g.hudY};
    rows[15] = {head.turn({0, 0, -1}), 0};
    rows[16] = {{float(g.setting(Shadow)), float(g.setting(Reflection)), float(g.setting(Water))}, float(g.setting(Glass))};
    rows[17] = {g.menu == ComfortMenu && !g.preview ? g.prefs.panel(false) : V{}, settings[3] * .01f};
    rows[18] = {{float(C::width), float(C::height), float(16 * C::rows)}, Hud::density};
    if (g.mode == Tactics) {
        auto& e = *g.tactical;
        rows[10] = {e.at(22), e.intel ? 1.f : 0.f};
        for (auto& fx : w.effects)
            if (fx.type == 1) {
                rows[8].v = fx.a;
                rows[11].v.y = 1 - fx.age(w.visual);
            }
    }
    int page = g.seat.cue                            ? 20
               : g.preview && tuning(g.menu) ? 21
               : g.menu && !g.preview                ? 10 + int(g.menu)
                                                     : int(g.mode);
    // Only throttle the pixel canvas. Camera, hand, pointer and settings update every frame.
    const int rate = g.setting(Readouts);
    if (throttle && !g.menu && g.painted == page && g.hudHit == g.key() && g.hudCue == g.seat.cue &&
        g.hudRate == rate && g.last < g.nextHud - .00001 && g.last > 0) return;
    g.nextHud = (rate == g.hudRate ? std::clamp(g.nextHud, g.last - .5 / rate, g.last) : g.last) + 1. / rate;
    g.hudHit = g.key();
    g.hudRate = rate;
    g.hudCue = g.seat.cue;
    ++g.hudRevision;
    if (g.painted != page) {
        c.pixels.fill(0);
        g.commands.reset();
        g.painted = page;
    }
    if (g.seat.cue) {
        auto ink = g.seat.cue == 4 ? C::Gold : C::Cyan;
        std::string label = g.seat.cue == 4 ? "SNAP" : num(g.seat.cue);
        c.fill(Hud::window, C::Dark);
        c.center(540, 85, label, ink, 18);
        c.center(540, 196, "CENTRE DU REGARD", C::Lit, 4);
        c.rect(140, 0, 800, 6, ink);
        c.rect(140, 246, 800, 6, ink);
        return;
    }
    if (g.preview && tuning(g.menu)) {
        c.rect(0, 210, 216, 42, C::Dark);
        c.center(108, 231, g.baseline ? "X / ORIGINE" : "A / REGLAGES", C::Gold);
    } else if (g.menu && !g.preview) {
        paintMenu(g);
        return;
    } else paintHud(g);
    if (g.setting(Counter) && g.meter.fps) {
        auto& m = g.meter;
        auto ms = [](int n) { return n < 0 ? std::string("--") : num(n / 10) + "." + num(n % 10); };
        bool detail = g.setting(Counter) == 2;
        c.rect(252, detail ? 168 : 220, 258, detail ? 84 : 32, C::Dark);
        c.center(381, 236, num(m.fps) + " IPS  P95 " + ms(m.frame95), C::Gold);
        if (detail) {
            c.center(381, 185, "CPU " + ms(m.cpu10) + " GPU " + ms(m.gpu10), C::Cyan);
            c.center(381, 211, num(m.kiloTris) + " K TRI   " + num(g.setting(Resolution)) + " %", C::Lit);
        }
    }
}
}
