#pragma once
#include "Foundry.h"
#include "Display.h"

namespace OASIS::Maree {
enum Tint : uint32_t {
    Natural,
    Azure,
    Enemy,
    Amber,
    Disabled,
    Ghost,
    Denied,
    ShieldFilm,
    SmokeFilm,
    GlassFilm,
    BluePrint,
    Plasma
};
struct Batch {
    std::vector<MG2::Instance> items;
    void put(Kind k, V p, float scale = 1, uint32_t tag = 0, float yaw = 0, float pitch = 0, float roll = 0) {
        if (scale < .0001f) return;
        items.push_back({p.x, p.z, scale, yaw, uint32_t(k), 0, 0, tag, p.y, pitch, roll});
    }
    void beam(V a, V b, uint32_t tag = Azure, float radius = .036f, Kind k = Beam) {
        auto d = b - a;
        float l = d.len();
        if (l < .0001f) return;
        unsigned s = unsigned(std::clamp(2047 * radius / (l * (k == Tube ? .045f : .012f)), 1.f, 2047.f));
        put(k, a, l, tag | 0x80000000u | (s << 8) | (s << 19), std::atan2(d.x, d.z),
            -std::asin(std::clamp(d.y / l, -1.f, 1.f)));
    }
    void wall(V p, float x, float y, float z, uint32_t tag = Natural, float yaw = 0) {
        float size = std::max({x, y, z});
        if (z >= size)
            put(Wall, p, z, tag | 0x80000000u | (unsigned(2047 * x / z) << 8) | (unsigned(2047 * y / z) << 19), yaw);
        else if (x >= size)
            put(Wall, p, x, tag | 0x80000000u | (unsigned(2047 * z / x) << 8) | (unsigned(2047 * y / x) << 19),
                yaw + pi / 2);
        else {
            unsigned a = unsigned(2047 * x / y), b = unsigned(2047 * z / y);
            put(Wall, p, y, tag | 0x80000000u | (a << 8) | (b << 19), 0, pi / 2);
        }
    }
    void frame(V p, Q q, Kind k, float size, uint32_t tag = Natural) {
        auto u = q.turn(up), r = q.turn({1, 0, 0}), z = q.turn({0, 0, 1});
        put(k, p, size, tag, std::atan2(-r.z, z.z), std::asin(std::clamp(u.z, -1.f, 1.f)), std::atan2(-u.x, u.y));
    }
    void landscape(World& w) {
        put(Terrain, {}, 1, 0x80000000u | (2047u << 8) | (unsigned(2047 * w.relief) << 19));
        for (int j = 0; j < 1600; j++) {
            unsigned i = w.seed + 7 * j;
            float d = 105 + 142 * rnd(i);
            V v = w.ground(polar(tau * rnd(i + 1), d));
            if (d < 124 && v.y > -.5f) continue;
            if (j % 4 == 0)
                put(Fan, v, 1 + 4 * rnd(i + 2), Natural, rnd(i + 3) * tau);
            else
                put(Rock, v - up * 2, 1 + smooth((d - 105) / 75) * (6 + 32 * rnd(i + 4)), Natural, tau * rnd(i + 5));
        }
        for (int i = 0; i < 17; i++) {
            float a = tau * i / 17 + .08f;
            float r = 148 + 18 * rnd(w.seed + i);
            for (int j = 0; j < 4; j++)
                put(Arch, w.ground(polar(a, r + 8 * j)), (21 + 34 * rnd(i + 79)) * (1 - .09f * j), Natural, a);
        }
        V beach = w.beach();
        for (int i = 0; i < 6; i++) {
            float z = beach.z - 7 - i * 3;
            put(Arch, w.ground({w.river(z) - 3, 0, z}), 14.f + i * 1.15f, Natural, .24f);
        }
        for (int i = 0; i < 90; i++) {
            float z = i * .9f - 41;
            if (std::abs(z) < 16) continue;
            float f = i % 2 ? 1.f : -1.f;
            V v = w.ground({w.river(z) + f * (12.6f + rnd(i) * 2.8f), 0, z});
            if (dist(beach, v) > 2.7f) put(Fan, v, .85f + rnd(i + 13) * 1.28f, Natural, tau * rnd(i));
            if (i % 4 == 0 && w.height(w.river(z), z) < -3) {
                V p = w.ground({w.river(z) - f * 3, 0, z});
                put(i % 8 ? Barracks : Works, p, .47f, Natural, tau * rnd(i));
            }
        }
        for (int i = 0; i < 24; i++) {
            float z = 34 + 13 * std::sin(i * .44f);
            put(Rock, w.ground({w.river(z) + float(i % 5) - 2, 0, z}), 1.2f, Natural, i * 1.62f);
        }
        for (int i = 0; i < 450; i++) {
            V p = w.ground(polar(tau * rnd(i * 2 + w.seed), 105 * std::sqrt(rnd(i * 2 + 1 + w.seed))));
            if (w.occupied[tile(p)] < 0 && p.y > -.3f) put(Fan, p, .13f + .37f * rnd(i + 86), Natural, i * 2.4f);
        }
    }
    void colony(Game& g) {
        auto& w = g.w;
        for (auto& u : w.units)
            if (u.alive()) {
                const auto& pose = g.motion.pose(u, g.camera, g.rig.turn(g.prev.look), g.scale, g.show, w.time + g.carry);
                V p = pose.p;
                uint32_t color = u.side == 0 ? Azure : u.side == 1 ? Enemy : Natural;
                float size = u.k == Ore ? .48f + .55f * u.hp / spec[Ore].hp : .1f + .9f * u.progress;
                if (u.k == Truck) p.y -= .15f * u.load / 100;
                put(u.k, p, size, u.progress < 1 ? BluePrint : u.active ? color : Disabled, u.yaw);
                if (u.k == Tank || u.k == Truck || u.k == Howitzer) {
                    for (float f : {-1.f, 1.f})
                        for (int i = -1; i <= 1; i++) {
                            V offset = view(u.yaw).turn({f * 1.31f, .67f, i * 1.44f});
                            put(Wheel, p + offset, 1, 0, u.yaw, pose.spin);
                        }
                    if (u.k == Truck && u.load > 0) put(Ore, p + up * 1.42f - polar(u.yaw, .7f), u.load * .0048f);
                }
                if (u.link >= 0) {
                    auto a = w.units[u.link].p + up * .84f, b = p + up * .84f;
                    beam(a, b, Natural, .12f, Tube);
                    if (u.active) put(Orb, mix(a, b, float(std::fmod(g.show * .55 + u.id * .27, 1.))), .18f, color);
                }
                if (u.k == Shield && u.active && u.charge > 0) put(Shell, p, 16, ShieldFilm);
                if (u.k == Refinery && u.progress >= 1) {
                    V a = p + V{-2, 3.7f, 0}, b = p + V{-6, 1, 0};
                    for (float z : {-.65f, .65f}) beam(a + V{0, 0, z}, b + V{0, 0, z}, Natural, .13f, Tube);
                    for (int j = 0; j < 15; j++) {
                        V q = mix(b, a, (j + .5f) / 15);
                        beam(q + V{0, 0, -.6f}, q + V{0, 0, .6f}, Natural, .145f, Tube);
                    }
                    V support = b + up * .08f;
                    beam(support, w.ground(b), Natural, .21f, Tube);
                    if (u.active)
                        for (int j = 0; j < 6; j++) {
                            float t = std::fmod(float(g.show) * .32f + j / 6.f, 1.f);
                            put(Ore, mix(b, a, t) + up * .14f, .21f, Amber, float(j));
                        }
                }
                if (u.k == Works && u.active) {
                    for (int i = 0; i < 4; i++) {
                        float a = std::fmod(float(g.show) * .5f + .25f * i, 1.f);
                        put(Shell, p + V{-1.3f + .65f * a, 6 + a * 4, -1}, .32f + a * .87f, SmokeFilm);
                    }
                }
                if (u.k == Relic) {
                    if (u.charge > 0)
                        beam(p, p + up * 45, Amber, .3f);
                    else
                        put(Ring, p + up * (7.5f + .35f * std::sin(float(g.show))), 2, Azure, float(g.show), pi * .47f);
                }
                if (g.mode == Strategy) {
                    if (u.selected || g.hover == u.id)
                        put(Ring, p + up * .26f, u.building() ? 3.9f : 2.7f, u.selected ? Azure : Amber);
                    if (u.selected && dist(p, u.goal) > 2) beam(p + up * .37f, u.goal + up * .37f, Azure, .04f);
                    if (u.side < 2 && u.hp < spec[u.k].hp) {
                        V left = p + up * (u.building() ? 6.6f : 3.6f) - V{1.5f, 0, 0};
                        beam(left, left + V{3 * u.hp / spec[u.k].hp, 0, 0}, color, .09f);
                    }
                }
            }
        for (auto& s : w.shots) {
            float t = sat(float((w.time + g.carry - s.launch) / std::max(s.impact - s.launch, .001)));
            auto path = [&](float a) {
                return mix(s.from, s.to, a) + up * ((s.k == Howitzer ? 64.f : 1.f) * a * (1 - a));
            };
            put(Orb, path(t), .28f, s.side ? Enemy : Amber);
            for (int i = 0; i < 9; i++)
                if (t > i * .036f)
                    beam(path(t - i * .036f), path(std::max(0.f, t - (i + 1) * .036f)), Amber, .11f - .011f * i);
        }
        if (g.mode == Strategy && !g.over() && inside(g.cursor)) {
            if (g.buildKind >= 0) {
                auto k = Kind(g.buildKind);
                put(k, w.site(tile(g.cursor)), 1, w.canBuild(k, g.cursor) ? Ghost : Denied);
            } else
                put(Ring, g.cursor + up * .22f, .036f * g.zoom, g.repair ? Amber : Azure);
        }
        if (g.mode == Strategy && g.drag && g.buildKind < 0 && inside(g.cursor)) {
            V a = g.start + up * .55f, b = g.cursor + up * .55f;
            V c{a.x, b.y, b.z}, d{b.x, a.y, a.z};
            beam(a, c);
            beam(c, b);
            beam(b, d);
            beam(d, a);
        }
        for (int j = 0; j < 93; j++) {
            float a = float(g.show) * .45f + j * 2.4f;
            float z = 31 + 7 * std::sin(a * .35f) + rnd(j) * 7;
            float h = std::fmod(float(g.show) * .08f + rnd(j + 42), 1.f);
            auto v = V{w.river(z) + std::cos(a) * 4, w.sea() - .66f + .52f * std::sin(a) + h * w.eclipse() * 48, z};
            put(j % 3 ? Orb : Fish, v, j % 3 ? .048f : .48f, Azure, a);
        }
        for (int j = 0; j < 128; j++) {
            float phase = float(std::fmod(g.show * .082 + j * .618, 1.));
            float r = 115 + 24 * rnd(j + 15);
            V p = polar(j * 2.4f + .05f * float(g.show), r);
            p.y = w.sea() + .46f + phase * w.eclipse() * 85;
            put(j % 3 ? Orb : Fish, p, .31f + rnd(j), j % 3 ? Azure : Natural, -j * 2.4f);
        }
    }
    void incident(Game& g) {
        auto& e = *g.tactical;
        wall(e.origin - up * .27f, 30, .5f, 30);
        wall(e.origin + V{0, .98f, -11}, 30, 2, 8);
        for (int j = 0; j <= 15; j++) {
            float x = 2.f * j - 15;
            beam(e.origin + V{x, .04f, -7}, e.origin + V{x, .04f, 15}, Disabled, .015f);
            beam(e.origin + V{x, 2.04f, -15}, e.origin + V{x, 2.04f, -7}, Disabled, .015f);
            float h = j < 4 ? 2.04f : .04f;
            beam(e.origin + V{-15, h, x}, e.origin + V{15, h, x}, j == 15 ? Azure : Disabled, .024f);
        }
        for (float f : {-1.f, 1.f})
            for (int i = 0; i < 4; i++) {
                V start = e.origin + V{15 * f, 1 + i * .64f, 15};
                beam(start, start - V{0, 0, 30}, Natural, .29f, Tube);
            }
        for (int c = 0; c < 225; c++) {
            auto& t = e.cells[c];
            V p = e.at(c);
            if (t.type == Encounter::Terminal) {
                put(Relic, p, .44f, Amber);
                put(Ring, p + up * .22f, .98f, Amber);
            }
            if (t.type == Encounter::Stair)
                for (int l = 0; l < 4; l++) wall(p + V{0, -.25f - l * .5f, 1.25f + .5f * l}, 1.95f, .49f, .5f);
            if (t.hp) switch (t.type) {
                case Encounter::Crate:
                    wall(p + up * .8f, 1.8f, 1.6f, 1.8f, Amber);
                    break;
                case Encounter::Glass:
                    wall(p + up * 1.6f, 1.99f, 3.2f, .09f, GlassFilm);
                    break;
                case Encounter::Valve:
                    put(Reactor, p, .38f, Enemy);
                    break;
                case Encounter::Panel:
                    put(Battery, p, .35f, Azure);
                    break;
                default:
                    break;
                }
            if (t.fire) put(Orb, p + up, .58f + .1f * std::sin(float(g.show) * 24 + c), Enemy);
            if (t.water) wall(p + up * .18f, 2, .32f, 2, GlassFilm);
            if (t.smoke) put(Shell, p + up * 1.6f, 1.48f, SmokeFilm);
        }
        for (int j = 0; j < int(e.team.size()); j++) {
            auto& a = e.team[j];
            if (a.out) continue;
            auto p = e.at(a.cell);
            put(a.hp <= 0 ? Wreck : j < 4 ? Guard : Crab, p, j < 4 ? 1 : .54f, j < 4 ? Azure : Enemy, j < 4 ? pi : 0);
            if (j == e.active || a.watch) put(Ring, p + up * .16f, .87f, a.watch ? Amber : Azure);
        }
        if (g.cell >= 0 && !g.over()) {
            put(Ring, e.at(g.cell) + up * .2f, .9f, Amber);
            int from = e.team[e.active].cell;
            if (e.action == Encounter::Move) {
                auto path = e.path(from, g.cell);
                for (int c : path)
                    wall(e.at(c) + up * .09f, 1.64f, .06f, 1.64f,
                         path.size() <= size_t(e.team[e.active].ap) ? Ghost : Denied);
            } else
                beam(e.at(from) + up, e.at(g.cell) + up, e.clear(from, g.cell) ? Azure : Enemy, .035f);
        }
    }
    void abyss(Game& g) {
        auto& p = g.pilot;
        frame(p.ship, p.attitude(), Ship, 1);
        float gauge[] = {p.hull / 100, p.energy / 100, p.velocity.len() / 92, p.heat / 100,
                         sat(-p.ship.z / Pilot::length)};
        for (int i = 0; i < 5; i++) {
            float t = -2.4f + 4.8f * gauge[i];
            V a{(i - 2) * .23f, -.41f, -.545f};
            beam(p.ship + p.attitude().turn(a),
                 p.ship + p.attitude().turn(a + V{.067f * std::sin(t), .067f * std::cos(t), 0}), Amber, .004f);
        }
        int station = int(-p.ship.z / Pilot::spacing);
        for (int j = std::max(-1, station - 6); j <= std::min(Pilot::stations, station + 6); j++) {
            float z = -Pilot::spacing * (j + .5f);
            for (int l = -2; l <= 2; l++) {
                float at = z + l * 10.8f;
                V o = p.tunnel(at), a = p.tunnel(at + 5.4f), b = p.tunnel(at - 5.4f);
                float r = j % 7 == 4 ? 19.f : 13.8f;
                for (float f : {-1.f, 1.f}) {
                    wall(o + V{f * r, 0, 0}, 2, 2 * r + 2, 10.81f);
                    wall(o + V{0, f * r, 0}, 2 * r + 2, 2, 10.81f);
                    for (int i = 0; i < 4; i++) {
                        V shift{f * (r - 1.35f), i * 3.f - 4.5f, 0};
                        V light = shift - V{f * .62f, 0, 0};
                        beam(a + shift, b + shift, Natural, .58f, Tube);
                        beam(a + light, b + light, i == 2 ? Amber : Azure, .045f);
                    }
                    put(Ore, o + V{f * (r - 2), 2 - r, 0}, 2.1f, Amber);
                    if (j % 7 == 4 && f > 0) put(Arch, o + V{0, 1 - r, 0}, r * .83f, 0);
                }
                put(Ring, o, r - 1.1f, Disabled, 0, pi / 2);
                if (l == 0) {
                    for (int m = 0; m < 16; m++) {
                        float angle = tau * m / 16;
                        V a{std::cos(angle), std::sin(angle), 0};
                        beam(o + a * (r - 1.2f), o + a * (r - .17f), j % 3 == 0 ? Amber : Azure, .1f);
                    }
                }
            }
            if (j >= 0 && j < Pilot::stations) {
                for (int i = j * 2; i < 2 * j + 2; i++)
                    if (p.mine[i].hp > 0) {
                        auto a = p.position(i, g.w.sky);
                        bool fan = p.mine[i].turbine;
                        put(fan ? Rotor : Drone, a, fan ? 6.f : .84f, Enemy, 0, 0, fan ? float(g.show) * 1.36f : 0);
                    }
            }
        }
        V gun = p.ship + p.attitude().turn({.33f, -.26f, -1.2f});
        put(Ring, gun + g.dir * 12, .18f, Azure, std::atan2(g.dir.x, g.dir.z), std::acos(std::clamp(g.dir.y, -1.f, 1.f)));
    }
    void fx(Game& g) {
        auto& w = g.w;
        static const auto directions = [] {
            std::array<V, 22> v;
            for (int i = 0; i < 22; i++) v[i] = polar(i * 2.4f, 2 + rnd(i) * 5) + up * (1 + rnd(i + 42) * 6);
            return v;
        }();
        for (auto& e : w.effects) {
            float t = e.age(w.visual);
            if (t >= 1) continue;
            if (e.type == 0 || e.type == 3) beam(e.a, e.b, e.side ? Enemy : Azure, .067f);
            if (e.type == 2 || e.type == 4) put(Ring, e.a + up * .3f, .1f + t * (e.type == 4 ? 16 : 4), Azure);
            if (e.type == 4) {
                V n = (e.b - e.a + up * 3).unit();
                put(Ring, e.a + n * std::sqrt(std::max(0.f, 256 - 64 * t * t)), .1f + 8 * t, Azure, 0,
                    std::atan2(n.z, std::hypot(n.x, n.y)), std::atan2(-n.x, n.y));
            }
            if (e.type == 1 || e.type == 5) {
                put(Shell, e.a + up * t * 2, .4f + t * 3, SmokeFilm);
                if (t < .66f) put(Orb, e.a, 1.57f * (1.01f - t), Amber);
                for (int i = 0; i < 22; i++) {
                    V v = directions[i];
                    V a = e.a + v * t - up * (t * t * 6);
                    beam(a, a + v * .12f, i % 2 ? Amber : Enemy, .04f);
                }
            }
        }
    }
};
inline void stage(Scene& scene, std::shared_ptr<Game> game) {
    scene.game = game;
    catalog(scene, game->w);
    Batch staticSet;
    staticSet.landscape(game->w);
    auto& population = *scene.world;
    auto& land = population.pages[{0, 0, -4, 0}];
    land.key = {0, 0, -4, 0};
    uint32_t id = population.handles.Admit(land.key);
    land.objects = std::move(staticSet.items);
    for (auto& obj : land.objects) obj.id = id++;
    population.maxScale = 95;
    population.populate = [game, batch = Batch{},
                           seed = game->w.seed](const MG2::Population& source, MG2::PartitionedPopulation& pool,
                                                const MG2::Cuts& cuts, std::vector<uint32_t>& retired) mutable {
        if (seed != game->w.seed) {
            auto& land = source.pages.at({0, 0, -4, 0});
            pool.Remove(land, retired);
            Batch next;
            next.landscape(game->w);
            land.objects = std::move(next.items);
            uint32_t id = source.handles.Admit(land.key);
            for (auto& a : land.objects) a.id = id++;
            pool.Add(land, cuts.models);
            seed = game->w.seed;
        }
        batch.items.clear();
        if (game->mode == Flight)
            batch.abyss(*game);
        else {
            batch.colony(*game);
            if (game->mode == Tactics) batch.incident(*game);
        }
        batch.fx(*game);
        size_t offset = 0;
        for (int n = 0;; n++) {
            GpuTileKey key{n, 0, -5, 0};
            if (offset == batch.items.size() && !source.pages.contains(key)) break;
            auto& page = source.pages[key];
            page.key = key;
            size_t count = std::min<size_t>(batch.items.size() - offset, MG2::PartitionedPopulation::BlockSize);
            uint32_t first = source.handles.Admit(key);
            auto src = std::span(batch.items).subspan(offset, count);
            for (unsigned j = 0; j < src.size(); j++) src[j].id = first + j;
            offset += count;
            if (count == page.objects.size() &&
                (!count || !std::memcmp(src.data(), page.objects.data(), src.size_bytes())))
                continue;
            if (count && count == page.objects.size()) {
                auto part = pool.sectors.at((first - 1) / MG2::PageSlots).front();
                auto& block = pool.partitions[part];
                V lo{1e30f, 1e30f, 1e30f}, hi = lo * (-1);
                for (size_t j = 0; j < count; j++) {
                    auto a = src[j];
                    a.partition = part;
                    pool.instances[block.range[0] + j] = a;
                    const auto& bounds = cuts.models[a.species].bounds;
                    float r = a.scale *
                                  std::max({std::abs(bounds.lo[0]), std::abs(bounds.hi[0]), std::abs(bounds.lo[1]),
                                            std::abs(bounds.hi[1]), std::abs(bounds.lo[2]), std::abs(bounds.hi[2])}) *
                                  1.733f +
                              .02f;
                    lo = {std::min(lo.x, a.x - r), std::min(lo.y, a.y - r), std::min(lo.z, a.z - r)};
                    hi = {std::max(hi.x, a.x + r), std::max(hi.y, a.y + r), std::max(hi.z, a.z + r)};
                }
                block.lo[0] = lo.x;
                block.lo[1] = lo.y;
                block.lo[2] = lo.z;
                block.hi[0] = hi.x;
                block.hi[1] = hi.y;
                block.hi[2] = hi.z;
                block.state[0] = 1;
                pool.changed.push_back(part);
                page.objects.assign(src.begin(), src.end());
                continue;
            }
            if (!page.objects.empty()) pool.Remove(page, retired);
            page.objects.assign(src.begin(), src.end());
            if (count)
                pool.Add(page, cuts.models);
            else {
                source.pages.erase(key);
                source.handles.Release(key);
            }
        }
    };
}
}
