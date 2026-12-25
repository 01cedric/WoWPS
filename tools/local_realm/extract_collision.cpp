// extract_collision - build this realm's line-of-sight collision pack from the
// player's own WoW 3.3.5a archives.
//
// P05 / the reference. This is the offline half of the VMAP equivalent the shared-combat
// source audit (the source audit section 4.3) named as the
// only structural gap left in P05's criterion. It reads the same MPQ archives the
// client reads, walks every map's ADT tiles, bakes every WMO and M2 collision
// triangle into world space and writes one `.wcol` tile plus a manifest, in the
// format include/game/local_collision.hpp defines. The console then loads that
// pack and answers line-of-sight from it; with no pack installed every test
// answers "visible", exactly as the implementation behaved.
//
// Reference: AzerothCore 9c416aaacb5537636abb13c80f55a88947838e33.
//   vmap4_extractor/vmapexport.cpp:205-233   the map / ADT walk.
//   vmap4_extractor/wdtfile.cpp:129          World\Maps\<m>\<m>_<x>_<y>.adt.
//   vmap4_extractor/wmo.cpp:396-416          the MOPY collision-triangle filter.
//   vmap4_extractor/wmo.cpp:560-573          fixCoords on the MODF position and
//                                            the 32 * 533.33333 world-spawn case.
//   vmap4_extractor/model.cpp:47-66, :133-135 the M2 bounding (collision) mesh
//                                            and fixCoordSystem.
//   vmap4_extractor/model.cpp:155-160        fixCoords on the MDDF position and
//                                            the Scale / 1024.
//   Collision/Maps/TileAssembler.cpp:46-51   ModelPosition::transform - scale,
//                                            then rotate, then translate.
//   Collision/Maps/TileAssembler.h:46-49     the Euler ZYX rotation the instance
//                                            transform is built from.
//
// Set MPQ_DIR to a local WotLK archive directory for the integration test.
//
// Usage:
//   extract_collision --mpq <WoW/Data directory> --out <collision directory>
//                     [--map <id>]... [--verbose]
//
// With no --map the whole of Map.dbc is walked.

#include "game/local_line_of_sight.hpp"
#include "game/local_map_collision.hpp"
#include "pipeline/adt_loader.hpp"
#include "pipeline/dbc_loader.hpp"
#include "pipeline/m2_loader.hpp"
#include "pipeline/mpq_asset_source.hpp"
#include "pipeline/wmo_loader.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
namespace fs = std::filesystem;
struct Options {
    std::string mpqDir, outDir;
    std::set<uint32_t> maps;
    bool verbose = false;
};

} // namespace

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (arg == "--mpq") options.mpqDir = next();
        else if (arg == "--out") options.outDir = next();
        else if (arg == "--map") options.maps.insert(uint32_t(std::stoul(next())));
        else if (arg == "--verbose") options.verbose = true;
        else { std::cerr << "Unknown argument " << arg << "\n"; return 2; }
    }
    if (options.mpqDir.empty() || options.outDir.empty()) {
        std::cerr << "Usage: extract_collision --mpq <WoW Data directory> --out <collision directory>"
                     " [--map <id>]... [--verbose]\n";
        return 2;
    }

    std::string error;
    auto archives = wowee::pipeline::MpqAssetSource::open(options.mpqDir, &error);
    if (!archives) {
        std::cerr << "Cannot open the archives in " << options.mpqDir << ": " << error << "\n";
        return 1;
    }
    std::cout << "opened " << archives->archiveCount() << " archives, expansion "
              << archives->expansion() << ", locale " << archives->locale() << "\n";

    // Map.dbc: column 0 is the id, column 1 the directory name.
    const auto mapBytes = archives->readFile("dbfilesclient\\map.dbc");
    wowee::pipeline::DBCFile mapDbc;
    if (mapBytes.empty() || !mapDbc.load(mapBytes)) { std::cerr << "Cannot read Map.dbc\n"; return 1; }
    std::map<uint32_t, std::string> mapNames;
    for (uint32_t row = 0; row < mapDbc.getRecordCount(); ++row) {
        const uint32_t id = mapDbc.getUInt32(row, 0);
        const std::string name = mapDbc.getString(row, 1);
        if (!name.empty() && (options.maps.empty() || options.maps.count(id))) mapNames[id] = name;
    }
    std::cout << "walking " << mapNames.size() << " maps\n";

    std::error_code ec;
    fs::create_directories(options.outDir, ec);

    // 4.1894 the tiles come from the runtime's own builder (local_map_collision.hpp), so the pack and the console's
    // on-device collision bake the same triangles: server-space vertices (the query space of LocalCollisionData),
    // the M2 bounding mesh in the M2's own space (Model::open's fixCoordSystem and ConvertToVMAPModel's swap cancel),
    // WMOGroup::ShouldSkip and the placement's doodad set. Before 4.1894 this tool kept the vmap internal space and a
    // lone fixCoordSystem, which no query matched.
    std::unordered_map<uint32_t, std::string> directories(mapNames.begin(), mapNames.end());
    wowee::game::LocalMapCollision builder(directories,
        [&](const std::string& path) { return archives->readFile(path); }, 2, 512);

    struct ManifestLine {
        uint32_t mapId, tileX, tileY, triangles, hash;
        float lo[3], hi[3];
        std::string file;
    };
    std::vector<ManifestLine> manifest;
    uint64_t totalTriangles = 0;

    for (const auto& [mapId, mapName] : mapNames) {
        unsigned tilesWritten = 0;
        for (uint32_t a = 0; a < 64; ++a) {
            for (uint32_t b = 0; b < 64; ++b) {
                const auto tile = builder.tile(mapId, a, b);
                if (!tile || tile->triangles.empty()) continue;
                const auto bytes = wowee::game::localCollisionEncodeTile(*tile);
                const auto file = wowee::game::LocalCollisionData::localCollisionTileFileName(mapId, tile->tileY, tile->tileX);
                std::ofstream out(fs::path(options.outDir) / file, std::ios::binary);
                out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
                if (!out) { std::cerr << "Cannot write " << file << "\n"; return 1; }
                ManifestLine line{mapId, tile->tileX, tile->tileY, uint32_t(tile->triangles.size()),
                                  wowee::game::localCollisionHash(2166136261U, bytes.data(), bytes.size()),
                                  {}, {}, file};
                for (unsigned i = 0; i < 3; ++i) {
                    line.lo[i] = tile->tree.bounds().lo[i];
                    line.hi[i] = tile->tree.bounds().hi[i];
                }
                manifest.push_back(std::move(line));
                totalTriangles += tile->triangles.size();
                ++tilesWritten;
                if (options.verbose)
                    std::cout << "  map " << mapId << " tile " << a << "," << b << ": "
                              << tile->triangles.size() << " triangles\n";
            }
        }
        std::cout << "map " << mapId << " (" << mapName << "): " << tilesWritten << " tiles\n";
    }

    std::sort(manifest.begin(), manifest.end(), [](const ManifestLine& a, const ManifestLine& b) {
        return std::tie(a.mapId, a.tileY, a.tileX) < std::tie(b.mapId, b.tileY, b.tileX);
    });
    std::vector<wowee::game::LocalCollisionData::Entry> entries;
    for (const auto& line : manifest) {
        wowee::game::LocalCollisionData::Entry e;
        e.mapId = line.mapId; e.tileX = line.tileX; e.tileY = line.tileY;
        e.triangles = line.triangles; e.hash = line.hash; e.file = line.file;
        for (unsigned i = 0; i < 3; ++i) { e.lo[i] = line.lo[i]; e.hi[i] = line.hi[i]; }
        entries.push_back(std::move(e));
    }
    std::ofstream out(fs::path(options.outDir) / "collision.manifest");
    out << "WCOLMANIFEST 1\n";
    out << "fingerprint " << wowee::game::LocalCollisionData::computeFingerprint(entries) << "\n";
    out.precision(9);
    for (const auto& line : manifest)
        out << "tile " << line.mapId << " " << line.tileY << " " << line.tileX << " "
            << line.triangles << " " << line.hash << " "
            << line.lo[0] << " " << line.lo[1] << " " << line.lo[2] << " "
            << line.hi[0] << " " << line.hi[1] << " " << line.hi[2] << " " << line.file << "\n";
    if (!out) { std::cerr << "Cannot write the collision manifest\n"; return 1; }
    std::cout << "wrote " << manifest.size() << " tiles, " << totalTriangles
              << " triangles, fingerprint " << wowee::game::LocalCollisionData::computeFingerprint(entries)
              << " into " << options.outDir << "\n";
    std::cout << "Install it as assets/local_realm/collision/ on every peer.\n";
    return 0;
}
