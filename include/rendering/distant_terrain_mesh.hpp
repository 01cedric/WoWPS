#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "pipeline/wdl_loader.hpp"

namespace wowee::rendering {

// The far terrain mesh built from a WDL (pipeline/wdl_loader.hpp): every tile
// with data becomes a 9x9 grid (every other outer WDL sample, 8x8 quads,
// 128 triangles) in render space, laid out exactly as TerrainMeshGenerator
// lays out an ADT - render X from the tile's y and the grid row, render Y
// from its x and the column - so a WDL tile covers the same ground as the ADT
// it stands in for. It is lowered a little so that where it meets loaded
// terrain the real ground wins the depth test.
struct DistantTerrainVertex {
    float position[3];
    float normal[3];
};

struct DistantTerrainTile {
    int x = 0, y = 0;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};
};

struct DistantTerrainMesh {
    std::vector<DistantTerrainVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<DistantTerrainTile> tiles;
};

inline constexpr float kDistantTerrainTileSize = 1600.0f / 3.0f;
inline constexpr float kDistantTerrainLowering = 2.0f;
inline constexpr int kDistantTerrainGrid = 9;   // vertices per side

inline DistantTerrainMesh buildDistantTerrainMesh(const pipeline::WDLTerrain& wdl) {
    DistantTerrainMesh mesh;
    constexpr int G = kDistantTerrainGrid;
    constexpr int O = pipeline::WDLTerrain::kOuter;
    const float TS = kDistantTerrainTileSize;
    mesh.vertices.reserve(wdl.tileCount() * G * G);
    mesh.indices.reserve(wdl.tileCount() * (G - 1) * (G - 1) * 6);
    for (int ty = 0; ty < 64; ++ty) {
        for (int tx = 0; tx < 64; ++tx) {
            const auto* h = wdl.tile(tx, ty);
            if (!h) continue;
            const auto height = [&](int row, int col) {
                return static_cast<float>((*h)[static_cast<size_t>(row * O + col)]);
            };
            DistantTerrainTile tile;
            tile.x = tx; tile.y = ty;
            tile.boundsMin = glm::vec3(1e30f); tile.boundsMax = glm::vec3(-1e30f);
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
            for (int r = 0; r < G; ++r) {
                for (int c = 0; c < G; ++c) {
                    const int row = r * 2, col = c * 2;   // every other WDL sample
                    DistantTerrainVertex v{};
                    v.position[0] = (32.0f - static_cast<float>(ty) - static_cast<float>(row) / 16.0f) * TS;
                    v.position[1] = (32.0f - static_cast<float>(tx) - static_cast<float>(col) / 16.0f) * TS;
                    v.position[2] = height(row, col) - kDistantTerrainLowering;
                    // Central differences on the WDL grid (one sample = TS/16 yards),
                    // clamped at the tile edge. Render X falls with the row, Y with the column.
                    const float step = TS / 16.0f;
                    const int r0 = row > 0 ? row - 1 : row, r1 = row < O - 1 ? row + 1 : row;
                    const int c0 = col > 0 ? col - 1 : col, c1 = col < O - 1 ? col + 1 : col;
                    const float dzdx = (height(r0, col) - height(r1, col)) / (static_cast<float>(r1 - r0) * step);
                    const float dzdy = (height(row, c0) - height(row, c1)) / (static_cast<float>(c1 - c0) * step);
                    const glm::vec3 n = glm::normalize(glm::vec3(-dzdx, -dzdy, 1.0f));
                    v.normal[0] = n.x; v.normal[1] = n.y; v.normal[2] = n.z;
                    const glm::vec3 p(v.position[0], v.position[1], v.position[2]);
                    tile.boundsMin = glm::min(tile.boundsMin, p);
                    tile.boundsMax = glm::max(tile.boundsMax, p);
                    mesh.vertices.push_back(v);
                }
            }
            tile.firstIndex = static_cast<uint32_t>(mesh.indices.size());
            for (int r = 0; r < G - 1; ++r) {
                for (int c = 0; c < G - 1; ++c) {
                    const uint32_t a = base + static_cast<uint32_t>(r * G + c);
                    const uint32_t b = a + 1, d = a + G, e = d + 1;
                    mesh.indices.insert(mesh.indices.end(), {a, d, b, b, d, e});
                }
            }
            tile.indexCount = static_cast<uint32_t>(mesh.indices.size()) - tile.firstIndex;
            mesh.tiles.push_back(tile);
        }
    }
    return mesh;
}

// Whether a far tile is drawn: not while its ADT is resident (the real ground
// is there), and only within the view distance of the camera (2D distance to
// the tile rectangle).
inline bool distantTileVisible(const DistantTerrainTile& tile, const glm::vec3& camera, float viewDistance) {
    const float dx = std::max({tile.boundsMin.x - camera.x, 0.0f, camera.x - tile.boundsMax.x});
    const float dy = std::max({tile.boundsMin.y - camera.y, 0.0f, camera.y - tile.boundsMax.y});
    return dx * dx + dy * dy <= viewDistance * viewDistance;
}

} // namespace wowee::rendering
