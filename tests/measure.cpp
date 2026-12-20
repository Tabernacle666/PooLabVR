#include "../maree/Stage.h"
#include "../maree/Save.h"
#include <iostream>
#include <chrono>
#include <numeric>
#include <stdexcept>
#include <ctime>
using namespace OASIS;
using namespace Maree;
using Clock = std::chrono::steady_clock;
#ifdef TORQUE_VK_PROBE
#include "../vulkan/Probe.h"
#endif
static void check(bool ok) {
    if (!ok) throw std::logic_error("Invariant Maree");
}
static double now() {
    return std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count();
}
#ifdef __linux__
static double cpu() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) throw std::runtime_error("clock_gettime");
    return t.tv_sec * 1000. + t.tv_nsec * .000001;
}
#endif
static void stats(std::string name, std::vector<double> v) {
    std::sort(v.begin(), v.end());
    std::cout << name << " mean=" << std::accumulate(v.begin(), v.end(), 0.) / v.size()
              << " p95=" << v[v.size() * 95 / 100] << " p99=" << v[v.size() * 99 / 100] << " max=" << v.back() << " ms\n";
}
int main() {
    Scene scene;
    auto game = std::make_shared<Game>(Strategy, 1993);
    auto& w = game->w;
    double t = now();
    stage(scene, game);
    auto catalog = MG2::BuildCatalog(scene.models);
    MG2::Residency r;
    r.Init(catalog.groups, catalog.clusters, catalog.vertices.size(), catalog.indices.size());
    auto cuts = MG2::BuildCuts(catalog, r);
#ifdef TORQUE_VK_PROBE
    Raster::Pack pack(catalog, cuts);
#endif
    auto pool = MG2::BuildPartitions(*scene.world, cuts, 65536);
    std::cout << "Preparation " << now() - t << " ms\n";
    check(cuts.models.size() == 32);
    for (auto& m : catalog.vertices)
        for (float f : m.normal) check(std::isfinite(f));
    std::array<std::vector<uint32_t>, 3> retired;
    int frame = 0;
    auto simulate = [&](Mode m, int count, bool tunnel = false) {
        if (m == Flight && game->mode != Flight) game->joinShip();
        game->enter(m);
        if (tunnel) game->pilot.liftGate(w);
        check(game->mode == m);
        game->paused = false;
        Input in;
        in.focus = true;
        std::vector<double> sim, hud, submit, total;
#ifdef __linux__
        std::vector<double> active;
        double longest{}, busyAtLongest{};
#endif
        for (int j = 0; j < count; j++) {
            in.ly = m == Flight ? .86f : .1f;
            in.rx = .04f;
#ifdef __linux__
            double beginCPU = cpu();
#endif
            double a = now();
            game->stepFrame(1. + frame / 72., in);
            double b = now();
            display(*game);
            double c = now();
            auto& old = retired[frame % 3];
            pool.Recycle(old);
            old.clear();
            pool.changed.clear();
            scene.world->populate(*scene.world, pool, cuts, old);
            double d = now();
            if (j > 60) {
                sim.push_back(b - a);
                hud.push_back(c - b);
                submit.push_back(d - c);
                total.push_back(d - a);
#ifdef __linux__
                active.push_back(cpu() - beginCPU);
                if (d - a > longest) {
                    longest = d - a;
                    busyAtLongest = active.back();
                }
#endif
            }
            frame++;
        }
        size_t items = 0, terrain = 0;
        for (auto& [key, page] : scene.world->pages) {
            check(page.objects.size() <= MG2::PageSlots);
            items += page.objects.size();
            for (auto& a : page.objects) {
                terrain += a.species == Terrain;
                check(pool.SortedIndex(a) != MG2::Invalid);
                if (m == Tactics) check(std::abs(a.x) < 21 && std::abs(a.z) < 21);
            }
        }
        check(items == pool.live && terrain == (game->outside() ? 1 : 0));
        std::cout << m << (tunnel ? " mine" : "") << " live " << pool.live << " actors " << w.units.size() << "\n";
#ifdef TORQUE_VK_PROBE
        for (float px : {1.1f, 1.5f, 2.f})
            Raster::sample(*game, *scene.world, cuts, pack, px);
#endif
        stats("Simulation", sim);
        stats("HUD", hud);
        stats("Pages", submit);
        stats("Elapsed", total);
#ifdef __linux__
        stats("CPU thread", active);
        std::cout << "CPU at peak elapsed = " << busyAtLongest << " ms\n";
#endif
    };
    simulate(Strategy, 5400);
    simulate(Walk, 1200);
    simulate(Flight, 1200);
    simulate(Flight, 1200, true);
    simulate(Tactics, 1200);
    simulate(Strategy, 120);
    simulate(Tactics, 120);
    game->enter(Strategy);
    for (int i = 0; i < 1000; i++) {
        auto& u = w.units[w.spawn(i % 3 ? Guard : Tank, i % 2, polar(2.4f * i, 70 * rnd(i)))];
        w.command(u, w.units[w.hq[1 - i % 2]].p, w.hq[1 - i % 2]);
    }
    simulate(Strategy, 720);
    for (uint32_t sector : {1u, 65537u, 0u}) {
        auto& old = retired[frame++ % 3];
        pool.Recycle(old);
        old.clear();
        pool.changed.clear();
        auto start = now();
        game->destination = sector;
        Archive::travel(*game);
        scene.world->populate(*scene.world, pool, cuts, old);
        std::cout << "Travel " << sector << " " << now() - start << " ms\n";
        size_t items = 0;
        for (auto& [key, page] : scene.world->pages) {
            items += page.objects.size();
            for (auto& a : page.objects) check(pool.SortedIndex(a) != MG2::Invalid);
        }
        check(pool.live == items);
    }
}
