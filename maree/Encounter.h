#pragma once
#include "World.h"

namespace OASIS::Maree {
struct Encounter {
    static constexpr int n = 15;
    static constexpr int slot(int x, int z) { return z * n + x; }
    enum Object { Deck, Crate, Glass, Valve, Panel, Terminal, Stair };
    enum Action { Move, Fire, Use, Watch, Smoke, Medic, Bounce };
    struct Cell {
        Object type{};
        int hp{}, smoke{}, fire{}, water{};
    };
    struct Pawn {
        int cell, hp = 100, ap = 6;
        bool watch{}, out{};
    };
    std::array<Cell, n * n> cells{};
    std::vector<Pawn> team;
    int active{}, turn = 1, base{}, result{};
    bool dark{}, intel{};
    Action action{};
    std::string status = "PRENDRE LE NOYAU / SORTIE SUD";
    V origin{};
    Kind building;
    uint32_t mission;
    static bool eligible(const Unit& a) {
        return a.side == 0 && a.progress >= 1 &&
               (a.k == Base || a.k == Reactor || a.k == Refinery || a.k == Barracks || a.k == Works || a.k == Hangar);
    }
    const char* objective() const {
        switch (building) {
        case Reactor:
            return "STABILISER LE FLUX";
        case Barracks:
            return "SAUVER LA GARDE";
        case Works:
            return "REPRENDRE LA FORGE";
        case Hangar:
            return "LIBERER LE DRONE";
        case Base:
            return "SAUVER LES CODES";
        default:
            return "REPRENDRE LE NOYAU";
        }
    }
    static int gap(int a, int b) { return std::abs(a % n - b % n) + std::abs(a / n - b / n); }
    static bool high(int c) { return c / n <= 3; }
    V at(int c) const { return origin + V{(c % n - 7) * 2.f, high(c) ? 2.f : 0.f, (c / n - 7) * 2.f}; }
    int pick(V p) const {
        p = p - origin;
        if (std::abs(p.x) >= 15 || std::abs(p.z) >= 15) return -1;
        return slot(int((p.x + 15) / 2), int((p.z + 15) / 2));
    }
    explicit Encounter(World& w, int id)
        : base(id), building(w.units[id].k), mission(w.seed + uint32_t(w.units[id].charge) * 131 + id * 37) {
        status = objective();
        int barrier = building == Refinery ? 6 : 5 + (building % 4);
        int aisle = building == Hangar ? 2 : building == Barracks ? 4 : 3;
        for (int x = 0; x < n; x++) {
            cells[slot(x, 3)] = {Stair};
            if (x != aisle && x != 14 - aisle) cells[slot(x, barrier)] = {Glass, 38};
        }

        for (int j = 0; j < 23; j++) {
            int c = slot(1 + int(13 * rnd(mission + id + 5 * j)), 4 + int(8 * rnd(mission + id + 3 * j)));
            if (c % n != aisle && c % n != 14 - aisle && c % n != 7 && c / n != barrier) cells[c] = {Crate, 70};
        }
        cells[slot(7, 1)] = {Terminal, 80};
        cells[slot(1, 10)] = {Panel, 50};
        cells[slot(12, 8)] = {Valve, 35};
        for (int x : {4, 6, 8, 10}) team.push_back({slot(x, 13)});
        for (int x : {2, 5, 9, 12}) team.push_back({slot(x, 2), 85});
    }
    int who(int c) const {
        for (int i = 0; i < int(team.size()); i++)
            if (team[i].cell == c && team[i].hp > 0 && !team[i].out) return i;
        return -1;
    }
    std::vector<int> path(int a, int b) const {
        std::array<int, n * n> via;
        via.fill(-1);
        via[a] = a;
        std::deque<int> q{a};
        while (!q.empty() && via[b] < 0) {
            int k = q.front();
            q.pop_front();
            for (int j : {k - 1, k + 1, k - n, k + n}) {
                if (j < 0 || j >= n * n || via[j] >= 0 || gap(k, j) != 1 || cells[j].hp > 0 || who(j) >= 0) continue;
                via[j] = k;
                q.push_back(j);
            }
        }
        std::vector<int> route;
        if (via[b] >= 0)
            for (int i = b; i != a; i = via[i]) route.push_back(i);
        std::reverse(route.begin(), route.end());
        return route;
    }
    std::vector<int> line(int a, int b) const {
        int dx = b % n - a % n, dz = b / n - a / n, l = std::max(std::abs(dx), std::abs(dz));
        std::vector<int> v;
        for (int i = 1; i <= l; ++i)
            v.push_back(slot(a % n + int(std::round(float(dx * i) / l)), a / n + int(std::round(float(dz * i) / l))));
        return v;
    }
    bool clear(int a, int b) const {
        for (int c : line(a, b))
            if (cells[c].smoke || (cells[c].hp && cells[c].type != Glass && c != b)) return false;
        return true;
    }
    void rupture(int c) {
        auto& cell = cells[c];
        if (cell.type == Valve) {
            for (int j = 0; j < n * n; j++)
                if (gap(c, j) < 4) {
                    cells[j].smoke = 2;
                    cells[j].water = 4;
                    cells[j].fire = 0;
                }
        }
        if (cell.type == Panel) dark = true;
        if (cell.type == Crate && !cell.water) cell.fire = 3;
        if (cell.type != Terminal) cell.type = Deck;
    }
    void strike(World& w, int id, int dest, int damage, int via = -1) {
        int a = team[id].cell;
        auto ray = [&](int b) {
            int end = a;
            for (int c : line(a, b)) {
                end = c;
                auto& t = cells[c];
                if (t.smoke) {
                    status = "FUMEE";
                    break;
                }
                if (t.hp) {
                    int hp = t.hp;
                    t.hp = std::max(0, t.hp - damage);
                    if (!t.hp) rupture(c);
                    damage -= hp;
                    if (damage <= 0) break;
                }
                int victim = who(c);
                if (victim >= 0) {
                    auto& v = team[victim];
                    v.hp -= damage;
                    if (v.hp <= 0) v.watch = false;
                    break;
                }
            }
            w.effects.push_back({at(a) + up * 1.2f, at(end) + up * 1.2f, w.visual, .48f, 0, id >= 4 ? 1 : 0});
            w.effects.push_back({at(end) + up, {}, w.visual, .5f, 1, 1});
            a = end;
        };
        if (via >= 0) {
            ray(via);
            if (a != via || damage <= 0) return;
        }
        ray(dest);
    }
    void outcome(World& w) {
        int alive = 0, out = 0;
        for (int i = 0; i < 4; i++) {
            alive += team[i].hp > 0 && !team[i].out;
            out += team[i].out;
        }
        if (!alive && !result) {
            result = out && intel ? 1 : -1;
            if (result > 0) {
                auto& b = w.units[base];
                b.charge++;
                b.hp = float(spec[building].hp);
                w.grid[0].credits += building == Refinery ? 450 : 150;
                if (building == Refinery || building == Reactor)
                    w.forced = std::max(w.forced, w.sky + (building == Reactor ? 180 : 80));
                if (building == Base) w.nextRaid += 75;
                if (building == Barracks || building == Works || building == Hangar) {
                    b.queue.push_back(building == Barracks ? Guard : building == Works ? Tank : Drone);
                    if (b.queue.size() == 1) b.finish = w.time;
                }
            }
        }
        if (result)
            status = result < 0             ? "EQUIPE PERDUE"
                     : building == Refinery ? "450 MIN / ECLIPSE"
                     : building == Reactor  ? "FLUX STABLE / 180 S"
                     : building == Base     ? "RAID RETARDE / 75 S"
                                            : "RENFORT EN PRODUCTION";
        else if (team[active].hp <= 0 || team[active].out)
            for (int i = 0; i < 4; i++)
                if (team[i].hp > 0 && !team[i].out) {
                    active = i;
                    break;
                }
    }
    struct Choice {
        int cell, score;
        bool fire;
    };
    static bool optimum(uint32_t code, int decision) {
        return (uint32_t(decision) * 37u + hash(code) % 100u) % 100u < 62u;
    }
    Choice choose(int j) const {
        int a = team[j].cell;
        std::vector<Choice> options;
        std::array<bool, n * n> seen{};
        std::deque<std::pair<int, int>> q{{a, 0}};
        seen[a] = true;
        while (!q.empty()) {
            auto [c, steps] = q.front();
            q.pop_front();
            int pressure = -1000, exposure = 0;
            for (int i = 0; i < 4; i++) {
                auto& target = team[i];
                if (target.out || target.hp <= 0) continue;
                int d = gap(c, target.cell);
                bool sight = true;
                int pane = -1;
                for (int cell : line(c, target.cell)) {
                    if (cells[cell].smoke || (cells[cell].hp && cells[cell].type != Glass)) {
                        sight = false;
                        break;
                    }
                    if (cells[cell].hp && pane < 0) pane = cell;
                    int pawn = who(cell);
                    if (pawn >= 0 && pawn != j && pawn != i) {
                        sight = false;
                        break;
                    }
                }
                if (sight && d < (dark ? 5 : 12)) {
                    exposure++;
                    if (!steps)
                        options.push_back({pane >= 0 ? pane : target.cell,
                                           pane >= 0 ? 52 - d : 108 - d + (100 - target.hp) / 4 + 35 * (target.hp <= 24),
                                           true});
                }
                pressure = std::max(pressure,
                                    -4 * d + int(sight) * 22 + (sight && pane < 0 ? 10 : 0) + (target.hp < 30 ? 7 : 0));
            }
            int cover = 0;
            for (int k : {c - 1, c + 1, c - n, c + n})
                if (k >= 0 && k < n * n && gap(c, k) == 1) {
                    if (cells[k].hp > 0) {
                        cover++;
                        continue;
                    }
                    if (steps < 3 && !seen[k] && who(k) < 0) {
                        q.emplace_back(k, steps + 1);
                        seen[k] = true;
                    }
                }
            if (steps) {
                int risk = 90 * (cells[c].fire > 0) + 25 * (cells[c].water > 0) + exposure * (team[j].hp < 40 ? 9 : 3);
                int protect = int(!intel && gap(c, slot(7, 1)) < 4) * 4;
                options.push_back({c, pressure + 4 * cover + protect - risk, false});
            }
        }
        if (options.empty()) return {a, 0, false};
        std::stable_sort(options.begin(), options.end(), [](auto x, auto y) { return x.score > y.score; });
        auto best = options.front();
        int index = (turn - 1) * 4 + j - 4;
        if (!optimum(mission, index)) {
            int skip = int(hash(mission + index) % 3);
            for (auto opt : options)
                if (opt.score < best.score && skip-- == 0) return opt;
            for (auto opt : options)
                if (opt.score < best.score) return opt;
        }
        return best;
    }
    void end(World& w) {
        if (result) return;
        for (int j = 4; j < int(team.size()); j++) {
            auto& e = team[j];
            if (e.hp <= 0) continue;
            for (int i = 0; i < 4 && e.hp > 0; i++) {
                auto& f = team[i];
                if (f.watch && f.hp > 0 && !f.out && clear(f.cell, e.cell)) {
                    strike(w, i, e.cell, 68);
                    f.watch = false;
                }
            }
            if (e.hp <= 0) continue;
            auto move = choose(j);
            if (move.fire)
                strike(w, j, move.cell, 24);
            else if (move.cell != e.cell) {
                w.effects.push_back({at(e.cell) + up * .25f, at(move.cell) + up * .25f, w.visual, .64f, 6, 1});
                e.cell = move.cell;
            }
        }
        for (auto& p : team) {
            auto& c = cells[p.cell];
            if (!p.out && p.hp > 0) p.hp -= c.fire ? 24 : c.water ? 7 : 0;
            p.ap = (c.water ? 4 : 6);
            p.watch = false;
        }
        for (auto& c : cells) {
            if (c.smoke) c.smoke--;
            if (c.water) c.water--;
            if (c.fire) c.fire--;
        }
        turn++;
        outcome(w);
    }
    void play(World& w, int c) {
        if (c < 0 || c >= n * n || result) return;
        int i = who(c);
        auto& f = team[active];
        auto& tile = cells[c];
        int d = gap(f.cell, c);
        if (i >= 0 && i < 4 && action == Move) {
            active = i;
            action = Move;
            return;
        }
        auto pay = [&](int cost) {
            if (f.ap < cost) {
                status = "PA INSUFFISANTS";
                return false;
            }
            f.ap -= cost;
            return true;
        };
        status = "ACTION IMPOSSIBLE";
        if (action == Move) {
            auto route = path(f.cell, c);
            if (!route.empty() && pay(int(route.size()))) {
                int last = f.cell;
                for (int loc : route) {
                    w.effects.push_back({at(last) + up * .16f, at(loc) + up * .16f, w.visual, .7f, 6, 0});
                    last = loc;
                }
                f.cell = c;
                status = "EN POSITION";
            }
        } else if (action == Fire && pay(2)) {
            strike(w, active, c, active == 1 ? 95 : 65);
            status = "TIR";
        } else if (action == Bounce) {
            int best = -1;
            for (int j = 0; j < n * n; j++)
                if ((j % n == 0 || j % n == n - 1 || j / n == 0 || j / n == n - 1) && clear(f.cell, j) && clear(j, c) &&
                    (best < 0 || gap(f.cell, j) + gap(j, c) < gap(f.cell, best) + gap(best, c)))
                    best = j;
            if (best >= 0 && pay(3)) {
                strike(w, active, c, 55, best);
                status = "RICOCHET";
            }
        } else if (action == Smoke && d <= 9 && pay(2)) {
            for (int j = 0; j < n * n; j++)
                if (gap(c, j) <= 2) cells[j].smoke = 3;
            status = "ECRAN DE FUMEE";
        } else if (action == Medic && d <= 2 && i >= 0 && i < 4 && pay(2)) {
            team[i].hp = std::min(100, team[i].hp + (active == 2 ? 65 : 30));
            status = "SOINS";
        } else if (action == Use && d <= 1) {
            if (f.cell / n == 14 && intel) {
                f.out = true;
                status = "EVACUE";
            } else if (tile.type == Terminal && pay(1)) {
                intel = true;
                w.effects.push_back({at(c), at(c) + up * 9, w.visual, 1.25f, 3, 0});
                status = "NOYAU / REJOINDRE LE BORD SUD";
            } else if ((tile.type == Valve || tile.type == Panel) && pay(1)) {
                tile.hp = 0;
                rupture(c);
                w.effects.push_back({at(c), {}, w.visual, .94f, 1, 0});
                status = "SABOTAGE";
            }
        } else if (action == Watch && pay(2)) {
            f.watch = true;
            status = "EN EMBUSCADE";
        }
        outcome(w);
    }
};
}
