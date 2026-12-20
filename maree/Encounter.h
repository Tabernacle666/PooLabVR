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
    V origin;
    static int gap(int a, int b) { return std::abs(a % n - b % n) + std::abs(a / n - b / n); }
    static bool high(int c) { return c / n <= 3; }
    V at(int c) const { return origin + V{(c % n - 7) * 2.f, high(c) ? 2.f : 0.f, (c / n - 7) * 2.f}; }
    int pick(V p) const {
        p = p - origin;
        if (std::abs(p.x) >= 15 || std::abs(p.z) >= 15) return -1;
        return slot(int((p.x + 15) / 2), int((p.z + 15) / 2));
    }
    explicit Encounter(World& w, int id) : base(id), origin(w.units[id].p + up * 8) {
        for (int x = 0; x < n; x++) {
            cells[slot(x, 3)] = {Stair};
            if (x != 3 && x != 11) cells[slot(x, 6)] = {Glass, 38};
        }
        uint32_t mission = w.seed + uint32_t(w.units[id].charge) * 131;
        for (int j = 0; j < 23; j++) {
            int c = slot(1 + int(13 * rnd(mission + id + 5 * j)), 4 + int(8 * rnd(mission + id + 3 * j)));
            if (c % n != 3 && c % n != 11 && c % n != 7 && c / n != 6) cells[c] = {Crate, 70};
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
                w.grid[0].credits += 450;
                w.forced = w.sky + 80;
                w.units[base].charge += 1;
            }
        }
        if (result)
            status = result > 0 ? "EXTRACTION / 450 / ECLIPSE" : "EQUIPE PERDUE";
        else if (team[active].hp <= 0 || team[active].out)
            for (int i = 0; i < 4; i++)
                if (team[i].hp > 0 && !team[i].out) {
                    active = i;
                    break;
                }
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
            int target = -1;
            for (int i = 0; i < 4; i++)
                if (team[i].hp > 0 && !team[i].out &&
                    (target < 0 || gap(e.cell, team[i].cell) < gap(e.cell, team[target].cell)))
                    target = i;
            if (target < 0) break;
            int goal = team[target].cell;
            if (gap(e.cell, goal) < (dark ? 5 : 12) && clear(e.cell, goal))
                strike(w, j, goal, 24);
            else {
                std::vector<int> best;
                for (int c : {goal + 1, goal - 1, goal + n, goal - n})
                    if (c >= 0 && c < n * n && gap(c, goal) == 1) {
                        auto p = path(e.cell, c);
                        if (!p.empty() && (best.empty() || best.size() > p.size())) best = std::move(p);
                    }
                if (!best.empty())
                    e.cell = best[std::min<size_t>(2, best.size() - 1)];
                else
                    strike(w, j, goal, 35);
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
                status = "NOYAU / REJOINDRE LE BORD SUD";
            } else if ((tile.type == Valve || tile.type == Panel) && pay(1)) {
                tile.hp = 0;
                rupture(c);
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
