#pragma once
#include "Pilot.h"
#include <filesystem>
#include <fstream>

namespace OASIS::Maree {
enum Sheet { Playing, MainMenu, PlanetMenu, ComfortMenu, SeatMenu, GraphicsMenu, PerfMenu, TimingMenu, ArcadeMenu };
inline bool tuning(Sheet s) { return s == GraphicsMenu || s == PerfMenu || s == TimingMenu; }
enum Knob { Shadow=7, Reflection, Water, Glass, Resolution, Geometry, Counter, TerrainHz, Actors, Decor, Readouts, ShadowsHz };
struct Setting {
    const char* name;
    int low, initial, high;
};
struct Preferences {
    static constexpr Setting controls[] = {
        {"Z DISTANCE", 82, 100, 150}, {"X LATERAL", -22, 0, 22}, {"Y HAUTEUR", -23, 0, 26}, {"OPACITE", 42, 78, 96},
        {"Z RECUL", -22, 0, 22},      {"X LATERAL", -20, 0, 20}, {"Y HAUTEUR", -24, 0, 24}, {"OMBRES", 0, 1, 4},
        {"REFLETS", 0, 1, 4},         {"EAU", 0, 1, 4},          {"VERRE", 2, 6, 10},
        {"RESOLUTION", 60, 100, 100}, {"MG2 ERREUR", 6, 11, 30}, {"MESURES", 0, 0, 2}, {"MT2 SOL", 24, 36, 72},
        {"UNITES MAX", 24, 72, 72}, {"FAUNE", 24, 36, 72}, {"HUD", 12, 36, 72}, {"OMBRES", 12, 24, 72}};
    static constexpr int count = sizeof(controls) / sizeof(controls[0]);
    std::array<int, count> value{};
    Preferences() {
        for (int i = 0; i < count; i++) value[i] = controls[i].initial;
    }
    static int start(Sheet sheet) { return sheet == ComfortMenu ? 0 : sheet == SeatMenu ? 4 :
        sheet == PerfMenu ? Resolution : sheet == TimingMenu ? Actors : Shadow; }
    static int rows(Sheet sheet) { return sheet == SeatMenu ? 3 : 4; }
    void reset(Sheet sheet) {
        for (int i = start(sheet); i < start(sheet) + rows(sheet); i++) value[i] = controls[i].initial;
    }
    V viewer() const { return V{float(value[5]), float(value[6]), float(value[4])} * .01f; }
    V panel(bool menu) const { return V{float(value[1]), float(value[2]) - (menu ? 0.f : 44.f), float(value[0])} * .01f; }
    void read(const std::filesystem::path& path) {
        std::ifstream file(path);
        std::string version;
        if (!(file >> version) || version != "QUEST-2") return;
        auto next = value;
        for (int i = 0; i < count; i++)
            if (!(file >> next[i]) || next[i] < controls[i].low || next[i] > controls[i].high) return;
        value = next;
    }
    void write(const std::filesystem::path& path) const {
        auto temp = path;
        temp += ".tmp";
        std::ofstream file(temp, std::ios::trunc);
        file << "QUEST-2";
        for (int n : value) file << ' ' << n;
        file << '\n';
        file.close();
        if (!file) throw std::runtime_error("Maree / preferences");
        std::filesystem::rename(temp, path);
    }
};
struct Box {
    int x, y, w, h;
    bool has(float u, float v) const { return u >= x && u < x + w && v >= y && v < y + h; }
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
};
struct CommandState {
    int hit, build, group;
    unsigned affordable;
    bool repair, paused;
    bool operator==(const CommandState&) const = default;
};
struct MapBackground {
    uint32_t seed{};
    float water{}, radius{};
    V center{};
    std::array<uint32_t, 156 * 156> terrain;
    void update(const World& w, V origin, float range) {
        float sea = w.sea();
        if (range == radius && w.seed == seed && water == sea && dist(center, origin) < 1) return;
        seed = w.seed;
        water = sea;
        radius = range;
        center = origin;
        for (int y = 0; y < 156; y += 2)
            for (int x = 0; x < 156; x += 2) {
                V v = origin + V{float(x - 78), 0, float(y - 78)} * (radius / 78.f);
                float h = w.altitude(tile(v));
                uint32_t color = !inside(v)  ? 0xc8061721u
                                 : h < water ? 0xd0072536u
                                 : h > 28    ? 0xd3376868u
                                 : h > 5     ? 0xd2235253u
                                             : 0xd3153b42u;
                int i = y * 156 + x;
                terrain[i] = terrain[i + 1] = terrain[i + 156] = terrain[i + 157] = color;
            }
    }
};
struct Hud {
    static constexpr int width = 1080, height = 252;
    static constexpr float density = 700;
    static constexpr Box map{0, 0, 164, 164}, hamburger{170, 0, 72, 79}, swap{170, 85, 72, 79};
    static constexpr Box info{0, 170, 242, 82}, commands{520, 0, 560, 252}, flight{520, 72, 560, 180};
    static constexpr Box tour{390,6,310,44}, arcade{710,6,218,44};
    static constexpr Box window{140, 0, 800, 252};
    static constexpr Box back{777, 7, 148, 38}, restore{610, 7, 156, 38}, other{412, 7, 189, 38};
    static constexpr int trackMin = 334, trackMax = 746;
    static constexpr Box slider(int i) { return {152, 51 + 44 * i, 776, 42}; }
    static constexpr Box action(int i) { return {522 + i % 5 * 112, 82 + i / 5 * 43, 108, 40}; }
    static constexpr Box instrument(int i) { return {524 + i * 185, 191, 181, 55}; }
    static constexpr Box atlas(int i) { return {143 + i % 3 * 265, 3 + i / 3 * 83, 259, 78}; }
    static constexpr Box tileKey(int i) { return {150 + i % 4 * 196, 58 + i / 4 * 90, 190, 83}; }
    static constexpr int shortcuts[] = {100, 101, 102, 105, 103, 104, 106, 108};
    struct Plane {
        V center;
        float pixels;
        V project(V origin, V direction) const {
            if (direction.z >= -.01f) return {-1, -1, -1};
            float t = (-center.z - origin.z) / direction.z;
            auto p = origin + direction * t;
            return {width * .5f + (p.x - center.x) * pixels, height * .5f - (p.y - center.y) * pixels, t};
        }
    };
    static Plane plane(const Preferences& prefs, Sheet menu, bool cue) {
        if (cue) return {{0, 0, 1}, 1150};
        if (menu == ComfortMenu || menu == SeatMenu) return {{0, 0, 1}, 680};
        return {prefs.panel(menu != Playing), density};
    }
    static int pick(Sheet menu, Mode mode, float x, float y) {
        if (menu) {
            if (!window.has(x, y)) return -1;
            if (menu == PlanetMenu) {
                for (int i = 0; i < 9; i++)
                    if (atlas(i).has(x, y)) return 100 + i;
            } else if (menu == ArcadeMenu) {
                if (back.has(x,y)) return 111;
                for(int i=0;i<5;i++) if(tileKey(i).has(x,y)) return 150+i;
            } else if (menu == MainMenu) {
                if(tour.has(x,y)) return 140;
                if(arcade.has(x,y)) return 141;
                for (int i = 0; i < 8; i++)
                    if (tileKey(i).has(x, y)) return shortcuts[i];
            } else {
                if (back.has(x, y)) return 111;
                if (restore.has(x, y)) return 112;
                if (other.has(x, y)) return 113;
                for (int i = 0; i < Preferences::rows(menu); i++)
                    if (slider(i).has(x, y)) return 120 + i;
            }
            return 99;
        }
        if (hamburger.has(x, y)) return 91;
        if (swap.has(x, y)) return 92;
        if (map.has(x, y)) return mode == Strategy ? 90 : 99;
        if (info.has(x, y)) return 99;
        if (mode == Flight) {
            for (int i = 0; i < 3; i++)
                if (instrument(i).has(x, y)) return 60 + i;
            return flight.has(x, y) ? 99 : -1;
        }
        if (mode == Walk || !commands.has(x, y)) return -1;
        for (int i = 0; i < 20; i++)
            if (action(i).has(x, y)) return i;
        return 99;
    }
};
}
