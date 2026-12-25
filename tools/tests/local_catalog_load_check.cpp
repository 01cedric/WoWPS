// 4.1802 shipped-data load check. From 4.1716 to 4.1797 LocalWorldCatalog::load
// threw on the shipped vehicles.idx (scripted ability ids above the loader's cap
// of 12) and nothing noticed: the realm simply refused its own catalog. This
// check loads exactly what the realm loads at startup and exits non-zero on any
// load error, so a generator/loader mismatch fails loudly.
//
//   stage 1: LocalWorldCatalog::load(<world.json dir>/catalog) on its own, so a
//            catalog error is reported without the rest of the content chain;
//   stage 2: LocalGameplay::loadContent(world.json), the realm's own entry
//            point: world.json, the reviewed original content, the creature
//            talk companion, the catalog again, and the collision pack.
//
// Built with LOCAL_CATALOG_CHECK_CATALOG_ONLY, only stage 1 is compiled in
// (local_world_catalog.cpp alone: fast and light on memory).
//
// Usage: local_catalog_load_check [path/to/world.json]
//        (default: assets/local_realm/world.json)
#include "game/local_world_catalog.hpp"
#ifndef LOCAL_CATALOG_CHECK_CATALOG_ONLY
#include "game/local_gameplay.hpp"
#endif
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>

using namespace wowee::game;

int main(int argc, char** argv) {
    const std::filesystem::path world = argc > 1 ? argv[1] : "assets/local_realm/world.json";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(world, ec)) {
        std::fprintf(stderr, "FAIL missing world content: %s\n", world.string().c_str());
        return 2;
    }
    int failures = 0;
    const auto clock = [] { return std::chrono::steady_clock::now(); };
    const auto ms = [](auto a, auto b) { return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count(); };

    const auto catalog = world.parent_path() / "catalog";
    if (std::filesystem::is_directory(catalog, ec)) {
        const auto t0 = clock();
        try {
            LocalWorldCatalog c;
            std::string error;
            if (!c.load(catalog.string(), error)) {
                std::fprintf(stderr, "FAIL catalog %s: %s\n", catalog.string().c_str(), error.c_str());
                ++failures;
            } else {
                std::printf("PASS catalog %s (%lld ms, fingerprint %u)\n", catalog.string().c_str(), ms(t0, clock()), unsigned(c.fingerprint()));
            }
        } catch (const std::exception& e) {
            std::fprintf(stderr, "FAIL catalog %s: exception: %s\n", catalog.string().c_str(), e.what());
            ++failures;
        }
    } else {
        std::fprintf(stderr, "FAIL catalog directory missing: %s\n", catalog.string().c_str());
        ++failures;
    }

#ifndef LOCAL_CATALOG_CHECK_CATALOG_ONLY
    {
        const auto t0 = clock();
        try {
            LocalGameplay game;
            std::string error;
            if (!game.loadContent(world.string(), error)) {
                std::fprintf(stderr, "FAIL content %s: %s\n", world.string().c_str(), error.c_str());
                ++failures;
            } else {
                std::printf("PASS content %s (%lld ms)\n", world.string().c_str(), ms(t0, clock()));
            }
        } catch (const std::exception& e) {
            std::fprintf(stderr, "FAIL content %s: exception: %s\n", world.string().c_str(), e.what());
            ++failures;
        }
    }
#endif
    std::printf("%s (%d failure%s)\n", failures ? "FAILED" : "OK", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
