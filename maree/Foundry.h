#pragma once
#include "Pilot.h"
#include "../Scene.h"

namespace OASIS::Maree {
enum Finish { Ivory, Iron, Copper, Gold, Signal, Ember, Opal, Basalt, Rubber, SeaGlass, BeamLight, Earth };
constexpr std::array<float, 4> pigment[]{{.85f, .76f, .57f, 0}, {.14f, .19f, .22f, 1}, {.56f, .2f, .052f, 2},
                                         {1, .52f, .06f, 3},    {.05f, .96f, 1, 4},    {1, .24f, .018f, 5},
                                         {.56f, .87f, .97f, 6}, {.09f, .09f, .12f, 7}, {.024f, .032f, .043f, 8},
                                         {.18f, .76f, 1, 9},    {1, 1, 1, 10},         {.16f, .12f, .11f, 11}};
struct Foundry {
    std::map<Finish, MG2::Mesh> parts;
    V offset{};
    Q rot{};
    void frame(V p = {}, Q q = {}) {
        offset = p;
        rot = q;
    }
    void face(Finish m, V a, V b, V c, V d) {
        auto& s = parts[m];
        V normal = rot.turn(cross(b - a, c - a).unit());
        uint32_t i = uint32_t(s.vertices.size());
        for (auto v : {a, b, c, d}) {
            v = offset + rot.turn(v);
            s.vertices.push_back({{v.x, v.y, v.z}, {normal.x, normal.y, normal.z}, {}});
        }
        s.indices.insert(s.indices.end(), {i, i + 1, i + 2, i + 2, i + 3, i});
    }
    void box(Finish m, V o, V size) {
        V x{size.x / 2, 0, 0}, y = up * (size.y / 2), z{0, 0, size.z / 2};
        for (float f : {-1.f, 1.f}) {
            V a = o + x * f, b = o + y * f, c = o + z * f;
            face(m, a - y - z * f, a + y - z * f, a + y + z * f, a - y + z * f);
            face(m, b - x - z * f, b - x + z * f, b + x + z * f, b + x - z * f);
            face(m, c - x - y * f, c + x - y * f, c + x + y * f, c - x + y * f);
        }
    }
    void pipe(Finish m, V a, V b, float r, float top = -1, int n = 14) {
        if (top < 0) top = r;
        auto v = (b - a).unit();
        auto x = cross(v, std::abs(v.y) > .96f ? V{1, 0, 0} : up).unit(), y = cross(v, x);
        V prev = x;
        for (int j = 1; j <= n; j++) {
            float t = tau * j / n;
            V next = j == n ? x : x * std::cos(t) + y * std::sin(t);
            face(m, a + prev * r, a + next * r, b + next * top, b + prev * top);
            auto cap = [&](V c, V d, V e) {
                auto& s = parts[m];
                auto i = uint32_t(s.vertices.size());
                auto normal = rot.turn(cross(d - c, e - c).unit());
                for (auto p : {c, d, e}) {
                    p = offset + rot.turn(p);
                    s.vertices.push_back({{p.x, p.y, p.z}, {normal.x, normal.y, normal.z}, {}});
                }
                s.indices.insert(s.indices.end(), {i, i + 1, i + 2});
            };
            cap(a, a + next * r, a + prev * r);
            cap(b, b + prev * top, b + next * top);
            prev = next;
        }
    }
    template <class F> void patch(Finish m, int nx, int ny, F point) {
        auto& s = parts[m];
        auto start = uint32_t(s.vertices.size());
        for (int j = 0; j <= ny; j++)
            for (int i = 0; i <= nx; i++) {
                float x = float(i) / nx, y = float(j) / ny;
                auto p = offset + rot.turn(point(x, y));
                auto n = rot.turn(
                    cross(point(x + .0005f, y) - point(x - .0005f, y), point(x, y + .0005f) - point(x, y - .0005f))
                        .unit());
                s.vertices.push_back({{p.x, p.y, p.z}, {n.x, n.y, n.z}, {x, y}});
                if (i < nx && j < ny) {
                    uint32_t a = start + j * (nx + 1) + i, b = a + nx + 1;
                    s.indices.insert(s.indices.end(), {a, a + 1, b, b, a + 1, b + 1});
                }
            }
    }
    void globe(Finish m, V o, V size, int n = 20) {
        patch(m, n, n / 2, [&](float x, float y) {
            float a = x * tau, b = (y - .5f) * 3.138f;
            return o + V{std::sin(a) * std::cos(b) * size.x, std::sin(b) * size.y, std::cos(a) * std::cos(b) * size.z};
        });
    }
    void ring(Finish m, V o, float radius, float tube, int n = 48) {
        patch(m, n, 10, [&](float x, float y) {
            return o + polar(tau * x, radius + tube * std::cos(y * tau)) + up * (tube * std::sin(y * tau));
        });
    }
    void machine(Kind k) {
        box(Iron, {0, .22f, 0}, {5.1f, .7f, 5.1f});
        box(Copper, {0, .64f, 0}, {4.95f, .18f, 4.95f});
        for (int i = 0; i < 4; i++) {
            frame({}, view(i * pi / 2));
            box(Rubber, {0, .44f, 2.52f}, {3.7f, .35f, .24f});
            for (int j = -4; j <= 4; j++) box(j == 0 ? Signal : Gold, {j * .39f, .48f, 2.65f}, {.17f, .21f, .04f});
            pipe(Iron, {2.13f, .71f, 2.13f}, {2.13f, 1.3f, 2.13f}, .24f);
            pipe(Signal, {2.13f, 1.3f, 2.13f}, {2.13f, 1.45f, 2.13f}, .19f);
        }
        frame();
        if (k == Base || k == Barracks || k == Hangar || k == Works) {
            float h = k == Base ? 3.7f : k == Works ? 2.9f : 2;
            box(Ivory, {0, .7f + h / 2, 0}, {4.3f, h, 4.15f});
            box(Iron, {0, h + .6f, 0}, {4.48f, .21f, 4.35f});
            for (int i = -2; i <= 2; i++) {
                box(Copper, {i * .78f, 1 + h * .5f, -2.11f}, {.14f, h, .2f});
                for (float f : {-1.f, 1.f}) {
                    box(Iron, {2.17f * f, h, i * .7f}, {.13f, .59f, .55f});
                    box(Signal, {2.25f * f, h, i * .7f}, {.03f, .36f, .39f});
                }
            }
            box(Iron, {0, 1.51f, 2.13f}, {3.2f, 1.8f, .19f});
            for (int i = 0; i < 8; i++) box(i == 7 ? Signal : Rubber, {0, .85f + i * .2f, 2.24f}, {2.88f, .1f, .05f});
            if (k == Base) {
                pipe(Ivory, {0, 4, 0}, {0, 5.6f, 0}, 1.5f, 1.9f, 8);
                ring(Signal, {0, 5.23f, 0}, 1.8f, .11f);
                pipe(Copper, {0, 5.6f, 0}, {0, 8, 0}, .21f, .05f);
                globe(Ember, {0, 8, 0}, {.13f, .13f, .13f});
                for (int j = 0; j < 6; j++) box(Iron, {-1.8f, 4.45f, j * .35f - .9f}, {.55f, .11f, .18f});
            } else if (k == Hangar) {
                ring(Signal, {0, h + .76f, 0}, 1.65f, .07f);
                for (int j : {-1, 1}) box(Ivory, {j * .55f, h + .75f, 0}, {.23f, .06f, 1.75f});
                box(Ivory, {0, h + .75f, 0}, {1.1f, .06f, .2f});
            } else if (k == Works) {
                for (float x : {-1.3f, 1.3f}) {
                    pipe(Iron, {x, 3, -1}, {x, 6, -1}, .45f, .35f);
                    for (int j = 0; j < 4; j++) ring(j % 2 ? Copper : Ember, {x, 4 + j * .52f, -1}, .44f, .07f);
                }
            } else
                for (int i = -3; i <= 3; i++) {
                    frame({0, h + .7f, i * .58f}, view(0, pi / 2));
                    ring(i == 0 ? Signal : Ivory, {}, 1.78f, .24f);
                }
        } else if (k == Turret) {
            pipe(Iron, {0, .6f, 0}, {0, 3.25f, 0}, 1.85f, .94f, 8);
            ring(Gold, {0, 2.5f, 0}, 1.2f, .13f);
            box(Ivory, {0, 3.5f, 0}, {2.3f, 1.5f, 2});
            for (float x : {-.61f, .61f}) {
                pipe(Iron, {x, 3.8f, .8f}, {x, 3.8f, 3.4f}, .24f, .15f);
                pipe(Ember, {x, 3.8f, 3.3f}, {x, 3.8f, 3.52f}, .18f);
            }
            box(Signal, {0, 3.4f, 1.02f}, {.47f, .3f, .07f});
        } else if (k == Shield || k == Reactor) {
            pipe(Iron, {0, .65f, 0}, {0, 4, 0}, 1.78f, .84f);
            for (int j = 0; j < 8; j++) ring(j % 2 ? Copper : Signal, {0, 1 + j * .38f, 0}, 1.75f - j * .11f, .115f);
            if (k == Shield) {
                globe(Opal, {0, 4.5f, 0}, {1.35f, 1.35f, 1.35f});
                for (int i = 0; i < 5; i++)
                    pipe(Ivory, polar(i * tau / 5, 1.8f) + up, polar(i * tau / 5, 1.6f) + up * 5.5f, .19f, .06f);
            } else {
                pipe(Ivory, {0, 3.95f, 0}, {0, 5.7f, 0}, 1.1f, 2.04f);
                ring(Ember, {0, 5.72f, 0}, 1.58f, .25f);
            }
        } else {
            for (int j = 0; j < 4; j++) {
                V o = polar(pi * .25f + j * pi * .5f, 1.42f);
                float h = k == Battery ? 3.4f : 4 + j * .75f;
                pipe(k == Battery ? Iron : Ivory, o + up * .6f, o + up * h, .81f);
                for (int a = 0; a < 5; a++) ring(a == 4 ? Signal : Copper, o + up * (h - 2 + a * .45f), .83f, .07f);
                pipe(Copper, o + up * h, o + up * (h + .6f), .25f);
                pipe(Copper, o + up * (h + .6f), up * (h + .6f), .16f);
            }
        }
    }
    void vehicle(Kind k) {
        if (k == Guard) {
            box(Ivory, {0, 1.12f, 0}, {.58f, .67f, .4f});
            box(Copper, {0, 1.14f, -.25f}, {.5f, .61f, .25f});
            globe(Ivory, {0, 1.62f, 0}, {.3f, .31f, .3f});
            globe(Signal, {0, 1.63f, .17f}, {.265f, .155f, .19f});
            pipe(Iron, {.24f, 1.2f, .15f}, {.24f, 1.2f, .98f}, .1f);
            ring(Copper, up * 1.44f, .296f, .043f, 24);
            pipe(Iron, {-.21f, 1.26f, -.31f}, {-.21f, 1.98f, -.31f}, .023f, .012f);
            pipe(Signal, {.24f, 1.2f, .93f}, {.24f, 1.2f, 1.04f}, .076f, .052f);
            for (int i = 0; i < 6; i++) box(i % 2 ? Copper : Iron, {0, .96f + i * .068f, .208f}, {.49f, .049f, .04f});
            for (float x : {-1.f, 1.f}) {
                globe(Iron, {x * .34f, 1.34f, 0}, {.175f, .177f, .215f}, 12);
                globe(Copper, {x * .17f, .48f, x * .072f + .09f}, {.146f, .17f, .11f}, 12);
                box(Ivory, {x * .198f, .31f, x * .1f}, {.206f, .29f, .23f});
                box(Gold, {x * .235f, .83f, .11f}, {.154f, .19f, .25f});
                pipe(Rubber, {x * .14f, .85f, 0}, {x * .2f, .13f, x * .13f}, .13f);
                box(Iron, {x * .2f, .1f, x * .13f}, {.25f, .2f, .43f});
                pipe(Ivory, {x * .34f, 1.33f, 0}, {x * .28f, 1.15f, .39f}, .12f);
            }
        } else if (k == Drone || k == Crab) {
            globe(Iron, {0, .9f, 0}, {.94f, .64f, 1.06f});
            globe(k == Drone ? Signal : Ember, {0, 1, .88f}, {.56f, .27f, .23f});
            if (k == Crab) {
                for (int i = -3; i <= 3; i++) {
                    float t = i * .23f;
                    pipe(Copper, {-.78f, 1.1f, t}, {0, 1.56f - .41f * t * t, t}, .092f, .127f);
                    pipe(Ivory, {0, 1.56f - .41f * t * t, t}, {.78f, 1.1f, t}, .127f, .092f);
                }
                for (float f : {-1.f, 1.f}) {
                    for (int j = 0; j < 3; j++)
                        globe(Ember, {f * (.21f + j * .17f), 1.31f, .81f - j * .08f}, {.084f, .084f, .12f}, 12);
                    pipe(Iron, {f * .5f, .8f, .6f}, {f * .94f, .83f, 1.38f}, .13f, .23f);
                    for (float s : {-1.f, 1.f})
                        pipe(Gold, {f * .94f, .83f + s * .1f, 1.38f}, {f * .66f, .83f + s * .32f, 1.89f}, .175f, .01f);
                }
            }
            for (int j = 0; j < 6; j++) {
                V p = polar(tau * (j + .5f) / 6);
                pipe(Ivory, up * .9f, p * 1.44f + up * 1.4f, .21f, .15f);
                if (k == Crab)
                    pipe(Copper, p * 1.44f + up * 1.4f, p * 1.9f, .19f, .022f);
                else
                    ring(Signal, p * 1.44f + up * 1.4f, .53f, .11f);
            }
        } else {
            box(Iron, {0, .84f, 0}, {2.6f, .7f, 4.2f});
            box(Ivory, {0, 1.25f, 0}, {2.82f, .4f, 4.35f});
            for (float x : {-1.f, 1.f}) box(Signal, {x, 1.24f, 2.2f}, {.55f, .22f, .09f});
            if (k == Truck) {
                box(Gold, {0, 2, 1.45f}, {2.26f, 1.2f, 1.4f});
                box(Iron, {0, 2.22f, 1.53f}, {2.31f, .61f, 1.42f});
                for (float x : {-1.f, 1.f}) box(Copper, {1.33f * x, 1.9f, -.78f}, {.18f, 1.14f, 2.92f});
                box(Gold, {0, 1.98f, -2.18f}, {2.65f, 1, .15f});
            } else {
                pipe(Iron, up * 1.4f, up * 2.23f, 1.42f, 1.07f, 8);
                V a{0, 1.88f, .64f}, b = k == Tank ? V{0, 2, 3.6f} : V{0, 4, 2};
                pipe(Ivory, a, b, .27f, .19f);
                pipe(Ember, b, b + (b - a) * .12f, .23f);
                ring(Signal, up * 2.2f, .79f, .08f);
            }
        }
    }
    void create(Kind k, const World& w) {
        if (k < Truck)
            machine(k);
        else if (k <= Drone || k == Crab)
            vehicle(k);
        else if (k == Terrain) {
            auto coordinate = [](float t) {
                float cell = (t - .5f) * 760;
                return std::copysign(1.5f * std::abs(cell) + 3.f * std::max(0.f, std::abs(cell) - 100), cell);
            };
            patch(Earth, 760, 760, [&](float a, float b) { return w.ground({coordinate(a), 0, -coordinate(b)}); });
        } else if (k == Ore || k == Relic) {
            for (int j = 0; j < (k == Ore ? 17 : 9); j++) {
                V p = polar(j * 2.4f, .27f * std::sqrt(float(j)));
                float h = k == Ore ? 1.4f + 2 * rnd(j) : 5 + 3 * rnd(j);
                pipe(k == Ore ? (j % 4 ? Gold : Ember) : Opal, p, p * 1.73f + up * h, .42f, .065f, 5);
            }
        } else if (k == Fan) {
            for (int j = 0; j < 9; j++) {
                frame({}, view(j * 2.4f, 0, .22f * std::sin(float(j))));
                patch(j % 2 ? Opal : SeaGlass, 18, 24, [&](float u, float v) {
                    float t = (u - .5f) * 1.8f, s = .86f + .08f * std::cos(32 * t);
                    return V{v * v * 1.46f * std::sin(t), v * (1.4f + .19f * j) * std::cos(.75f * t),
                             v * v * s * (.5f + j * .13f)};
                });
                for (int i = -4; i <= 4; i++) {
                    V a{};
                    float t = i * .21f;
                    for (int l = 1; l <= 7; l++) {
                        float v = l / 7.f;
                        V b{v * v * 1.46f * std::sin(t), v * (1.4f + .19f * j) * std::cos(.75f * t),
                            v * v * (.86f + .08f * std::cos(32 * t)) * (.5f + j * .13f)};
                        pipe(i ? Copper : Ember, a, b, .014f, .012f, 5);
                        a = b;
                    }
                }
            }
        } else if (k == Rock || k == Wreck) {
            for (int j = 0; j < 7; j++) {
                frame(polar(j * 2.4f, rnd(j)), view(float(j), .4f * rnd(j), .2f));
                pipe(k == Rock ? Basalt : Iron, V{}, up * (.34f + rnd(j)), .7f, .43f, 6);
            }
        } else if (k == Arch) {
            for (int j = 0; j < 40; j++) {
                float a = j * pi / 40, b = (j + 1) * pi / 40;
                auto curve = [](float t) { return V{std::cos(t), 1.3f * std::sin(t) - .1f, .09f * std::sin(3 * t)}; };
                pipe(j % 9 ? Ivory : Copper, curve(a), curve(b), .14f, .12f, 8);
                pipe(Ivory, curve(a), curve(a) + V{-.14f * std::cos(a), -.23f, .2f}, .073f, .008f, 6);
                pipe(Ember, curve(a) + V{0, 0, .125f}, curve(b) + V{0, 0, .125f}, .014f, .011f, 6);
            }
        } else if (k == Wheel) {
            pipe(Rubber, {-.23f, 0, 0}, {.23f, 0, 0}, .67f, .67f, 24);
            for (float f : {1.f, -1.f}) {
                pipe(Copper, {f * .23f, 0, 0}, {f * .28f, 0, 0}, .39f);
                for (int i = 0; i < 6; i++) {
                    V a{f * .28f, .24f * std::sin(tau * i / 6), .24f * std::cos(tau * i / 6)};
                    pipe(Ivory, a, a + V{.04f * f, 0, 0}, .055f, .055f, 6);
                }
            }
        } else if (k == Ring)
            ring(BeamLight, {}, 1, .022f);
        else if (k == Orb)
            globe(BeamLight, {}, {1, 1, 1});
        else if (k == Shell)
            globe(SeaGlass, {}, {1, 1, 1}, 48);
        else if (k == Beam || k == Tube)
            pipe(k == Beam ? BeamLight : Copper, {}, {0, 0, 1}, k == Beam ? .012f : .045f, -1, 8);
        else if (k == Wall)
            box(Iron, {}, {1, 1, 1});
        else if (k == Fish) {
            globe(Opal, {}, {.22f, .22f, .7f});
            pipe(Ember, {0, 0, -.52f}, {0, 0, -.82f}, .07f, .34f, 3);
        } else if (k == Rotor) {
            frame({}, view(0, pi / 2));
            ring(Ivory, {}, 1, .055f);
            ring(Ember, {}, .86f, .02f);
            pipe(Copper, up * (-.19f), up * .19f, .19f);
            for (int i = 0; i < 14; i++) {
                frame({}, view(0, pi / 2) * view(tau * i / 14) * axis({0, 0, 1}, .48f));
                box(Iron, {0, 0, .53f}, {.21f, .052f, .72f});
            }
        } else if (k == Ship) {
            box(Iron, {0, -.86f, .26f}, {1.46f, .42f, 2.98f});
            globe(Ivory, {0, -.38f, 1.13f}, {.91f, .87f, 1.26f}, 36);
            pipe(Iron, {0, -.41f, 1.93f}, {0, -.41f, 2.43f}, .74f, .58f, 32);
            pipe(Copper, {0, -.41f, 2.38f}, {0, -.41f, 2.53f}, .61f, .54f, 32);
            pipe(Rubber, {0, -.41f, 2.52f}, {0, -.41f, 2.55f}, .44f, .44f, 32);
            pipe(Signal, {0, -.41f, 2.54f}, {0, -.41f, 2.58f}, .23f, .19f, 32);
            for (int j = 0; j < 16; j++) {
                float a = tau * j / 16;
                V v = {std::cos(a), std::sin(a), 0};
                V o = {0, -.41f, 2.57f};
                pipe(Iron, o + v * .26f, o + v * .41f, .035f, .053f, 8);
                pipe(Gold, o + v * .48f, o + v * .48f + V{0, 0, .038f}, .024f, .031f, 6);
            }
            for (float f : {-1.f, 1.f}) {
                V wing = {f * 2.05f, -.53f, 1.48f};
                V top = {f * 1.21f, .92f, 2.23f};
                pipe(Ivory, wing, top, .245f, .063f, 6);
                pipe(Copper, wing + V{0, 0, .59f}, top + V{0, 0, .22f}, .154f, .045f, 6);
                pipe(Signal, top, top + V{0, 0, .22f}, .055f, .043f);
                for (int j = 0; j < 4; j++)
                    box(j == 0 ? Gold : Iron, {f * .63f, -.07f, 1.14f + j * .18f}, {.17f, .57f, .09f});
                pipe(Ivory, {f * .46f, -.71f, -.74f}, wing, .27f, .14f, 8);
                pipe(Copper, {f * .55f, -.55f, .96f}, wing, .42f, .23f, 8);
                pipe(Iron, wing - V{0, 0, 1.23f}, wing + V{0, 0, .8f}, .26f, .43f, 24);
                pipe(Ember, wing + V{0, 0, .81f}, wing + V{0, 0, .95f}, .34f, .26f, 24);
                for (int j = 0; j < 6; j++) {
                    V rib = wing + V{0, 0, -.82f + j * .24f};
                    pipe(j % 2 ? Ivory : Copper, rib, rib + V{0, 0, .08f}, .35f + .018f * j, .35f + .018f * j, 24);
                }
                for (float z : {-.63f, 1.28f}) {
                    pipe(Copper, {f * .56f, -.84f, z}, {f * .92f, -1.52f, z}, .074f, .048f);
                    box(Rubber, {f * .92f, -1.53f, z}, {.28f, .14f, .58f});
                }
                pipe(Signal, {f * .56f, -.63f, -1.16f}, {f * .56f, -.64f, -1.38f}, .12f, .064f);
            }
            for (float f : {1.f, -1.f}) {
                pipe(Iron, {f * .64f, -.6f, -.85f}, {f * .42f, .62f, -.66f}, .039f);
                pipe(Copper, {f * .42f, .62f, -.66f}, {f * .62f, .55f, .4f}, .041f);
                pipe(Iron, {f * .51f, -.36f, -.82f}, {f * .38f, -.19f, -1.55f}, .08f);
                for (int j = 0; j < 9; j++)
                    box(j % 2 ? Ember : Signal, {f * (.28f + j * .025f), -.29f, -.59f}, {.013f, .021f, .02f});
            }
            box(Iron, {0, -.48f, -.72f}, {1.27f, .35f, .22f});
            for (int j = -2; j <= 2; j++) {
                pipe(Copper, {j * .23f, -.41f, -.65f}, {j * .23f, -.41f, -.57f}, .104f);
                pipe(Rubber, {j * .23f, -.41f, -.57f}, {j * .23f, -.41f, -.56f}, .092f);
                for (int i = 0; i < 12; i++) {
                    float t = tau * i / 12;
                    box(Ivory, {j * .23f + .072f * std::sin(t), -.41f + .072f * std::cos(t), -.55f},
                        {.007f, .007f, .01f});
                }
            }
        }
    }
};
inline void catalog(Scene& scene, const World& w) {
    scene.models.resize(Tube + 1);
    for (int k = 0; k <= Tube; k++) {
        Foundry f;
        f.create(Kind(k), w);
        for (auto& [m, mesh] : f.parts) {
            mesh.color = pigment[m];
            scene.models[k].push_back(std::move(mesh));
        }
    }
}
}
