#pragma once
#include "Game.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace OASIS::Maree {
class Archive {
    std::istream* input{};
    std::ostream* output{};
    static void require(bool ok) {
        if (!ok) throw std::runtime_error("Maree / sauvegarde invalide");
    }
    template <class T> void field(T& value) {
        if constexpr (std::is_enum_v<T>) {
            int n = int(value);
            field(n);
            require(n >= 0 && n <= Tube);
            value = T(n);
        } else if constexpr (std::is_same_v<T, V>)
            fields(value.x, value.y, value.z);
        else if (input) {
            require(bool(*input >> value));
            if constexpr (std::is_floating_point_v<T>) require(std::isfinite(value) && std::abs(value) < 1.e12);
        } else
            *output << value << ' ';
    }
    template <class... T> void fields(T&... args) {
        (field(args), ...);
        if (output) *output << '\n';
    }
    template <class S, class Fn> void sequence(S& items, size_t maxSize, Fn visit) {
        size_t count = items.size();
        fields(count);
        require(count <= maxSize);
        if (input) items.resize(count);
        for (auto& item : items) visit(item);
    }
    void transfer(Game& game) {
        auto& w = game.w;
        unsigned version = 2, seed = w.seed;
        fields(version, seed);
        require((version == 1 || version == 2) && seed == w.seed);
        fields(w.time, w.sky, w.forced, w.raid, w.nextRaid, w.nextIndustry, w.win, w.hq[0], w.hq[1]);
        fields(game.pivot, game.angle, game.zoom, game.group, game.tacticalZoom, game.carry);
        require(game.zoom >= 3 && game.zoom <= 2800 && game.tacticalZoom >= 8 && game.tacticalZoom <= 60 &&
                game.carry >= 0 && game.carry < .05);
        for (auto& g : w.grid) fields(g.credits, g.load, g.supply, g.reserve);
        if (input) std::fill(w.occupied.begin(), w.occupied.end(), -1);
        int id = 0;
        sequence(w.units, 1000000, [&](Unit& a) {
            fields(a.id, a.k, a.side, a.p, a.hp, a.from, a.goal, a.leg, a.yaw, a.travel, a.load, a.charge, a.progress,
                   a.start, a.arrival, a.ready, a.think, a.finish, a.target, a.order, a.link, a.group, a.active,
                   a.selected, a.moving, a.attackMove, a.hold);
            require(a.id == id++ && a.k <= Crab && a.side >= 0 && a.side <= 2 && a.link < int(w.units.size()) &&
                    inside(a.p));
            if (input && a.alive() && (a.building() || a.k == Ore || a.k == Relic)) w.occupied[tile(a.p)] = a.id;
            sequence(a.queue, 100000, [&](Kind& k) {
                fields(k);
                require(k >= Truck && k <= Drone);
            });
        });
        for (int i : w.hq) require(i >= 0 && i < int(w.units.size()) && w.units[i].k == Base);
        sequence(w.shots, 1000000, [&](Shot& s) { fields(s.from, s.to, s.side, s.damage, s.launch, s.impact, s.k); });
        auto& p = game.pilot;
        fields(p.feet, p.ship, p.velocity, p.pitch, p.yaw, p.roll, p.walkYaw, p.energy, p.hull, p.heat, p.oxygen,
               p.assist, p.level, p.fragments, p.kills, p.nextShot, p.nextHit);
        require(p.ship.len() < Pilot::length + 100 && inside(p.feet));
        for (auto& m : p.mine) field(m.hp);
        bool has = game.tactical.has_value();
        fields(has);
        if (has) {
            int base = game.tactical ? game.tactical->base : 0;
            fields(base);
            require(base >= 0 && base < int(w.units.size()) && Encounter::eligible(w.units[base]));
            if (input) game.tactical.emplace(w, base);
            auto& e = *game.tactical;
            fields(e.turn, e.active, e.result, e.intel, e.dark, e.action);
            require(e.active >= 0 && e.active < 4 && e.action <= Encounter::Bounce);
            for (auto& c : e.cells) fields(c.type, c.hp, c.smoke, c.water, c.fire);
            for (auto& a : e.team) {
                fields(a.cell, a.hp, a.ap, a.out, a.watch);
                require(a.cell >= 0 && a.cell < 225);
            }
            if (input) e.status = e.intel ? "EXTRACTION AU SUD" : e.objective();
        } else if (input)
            game.tactical.reset();
        if (version == 2) {
            fields(p.below, p.surface, p.depth);
        } else {
            p.depth = p.ship;
            p.ship = Pilot::landingSite(w, {-24, 0, 48});
            p.yaw = 0;
            p.stop();
            w.archipelago();
        }
        if (input) {
            if (p.below) {
                p.depth = p.ship;
                p.ship = p.surface;
                p.below = false;
            }
            if (p.ship.y > Pilot::floorAt(w, p.ship) + .01f || !Pilot::clearPad(w, p.ship)) p.park(w);
            p.stop();
        }
        unsigned endMark = 1993;
        fields(endMark);
        require(endMark == 1993);
        if (input) w.invalidate();
    }

    static void init(Game& g, uint32_t sector) {
        auto root = g.w.geology;
        g.mode = Strategy;
        g.sector = g.destination = sector;
        g.w.reset(root ^ hash(sector));
        g.pilot = Pilot(g.w);
        g.tactical.reset();
        g.pivot = {-36, 0, 61};
        g.angle = 0;
        g.zoom = 42;
        g.carry = 0;
        g.motion.samples.clear();
        g.paused = true;
    }
    void campaign(Game& g) {
        unsigned root = g.w.geology;
        auto sector = g.sector;
        fields(root, sector);
        require(root == g.w.geology);
        if (input) init(g, sector);
        transfer(g);
        size_t count = g.colonies.size();
        fields(count);
        if (input) {
            g.colonies.clear();
            while (count--) {
                unsigned key;
                std::string data;
                require(bool(*input >> key >> std::quoted(data)));
                require(key != sector && g.colonies.try_emplace(key, std::move(data)).second);
            }
        } else
            for (auto& [key, value] : g.colonies) *output << key << " " << std::quoted(value) << '\n';
    }

  public:
    static void travel(Game& g) {
        if (g.sector == g.destination) return;
        int cargo = std::clamp(g.cargo, 0, g.w.grid[0].credits);
        g.w.grid[0].credits -= cargo;
        std::ostringstream data;
        Archive writer;
        writer.output = &data;
        data << std::setprecision(17);
        writer.transfer(g);
        g.colonies[g.sector] = std::move(data).str();
        init(g, g.destination);
        if (auto it = g.colonies.find(g.sector); it != g.colonies.end()) {
            std::istringstream state(it->second);
            Archive reader;
            reader.input = &state;
            reader.transfer(g);
            g.colonies.erase(it);
        }
        g.w.grid[0].credits += cargo;
        g.cargo = 0;
        g.enter(Strategy);
        g.w.note("CONCESSION " + num(g.sector & 65535u) + " / " + num(g.sector >> 16));
    }
    static void restore(Game& g, const std::filesystem::path& path) {
        if (!std::filesystem::exists(path)) return;
        std::ifstream stream(path);
        Archive a;
        a.input = &stream;
        auto mode = g.mode;
        a.campaign(g);
        if (mode == Tactics)
            g.enter(Tactics);
        else
            g.mode = mode;
        g.w.note("COLONIE RESTAUREE");
    }
    static void save(Game& g, const std::filesystem::path& path) {
        auto temp = path;
        temp += ".tmp";
        std::ofstream stream(temp, std::ios::trunc);
        stream << std::setprecision(17);
        Archive a;
        a.output = &stream;
        a.campaign(g);
        stream.close();
        require(bool(stream));
        std::filesystem::rename(temp, path);
    }
};
}
