// Item textures composited onto a character: which file each region and cape
// uses, the tabard layers, and the model/texture pair an item display names.
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>
#include "pipeline/item_textures.hpp"
#include "pipeline/dbc_loader.hpp"
#include "pipeline/dbc_layout.hpp"

namespace wowee { namespace pipeline {
class AssetManager { public: std::set<std::string> files; bool fileExists(const std::string& p) const { return files.count(p) != 0; } };
#include "item_textures_source.inc"
}}
using namespace wowee::pipeline;

int main(int argc, char** argv) {
    assert(argc > 1);
    // Region folders in ItemDisplayInfo column order; out of range is empty.
    assert(std::string(itemComponentDir(0)) == "ArmUpperTexture" && std::string(itemComponentDir(7)) == "FootTexture");
    assert(std::string(itemComponentDir(3)) == "TorsoUpperTexture" && std::string(itemComponentDir(8)).empty() && std::string(itemComponentDir(-1)).empty());

    // Gendered first, then unisex, then the bare name; nothing found is empty.
    AssetManager assets;
    const std::string base = "Item\\TextureComponents\\TorsoUpperTexture\\Plate_A_01Silver_Chest_TU";
    assets.files = {base + "_U.blp", base + "_F.blp", base + ".blp"};
    assert(resolveItemRegionTexture(assets, 3, "Plate_A_01Silver_Chest_TU", true) == base + "_F.blp");
    assert(resolveItemRegionTexture(assets, 3, "Plate_A_01Silver_Chest_TU", false) == base + "_U.blp");
    assets.files = {base + ".blp"};
    assert(resolveItemRegionTexture(assets, 3, "Plate_A_01Silver_Chest_TU", false) == base + ".blp");
    assets.files.clear();
    assert(resolveItemRegionTexture(assets, 3, "Plate_A_01Silver_Chest_TU", false).empty());
    assert(resolveItemRegionTexture(assets, 9, "x", false).empty() && resolveItemRegionTexture(assets, 3, "", false).empty());

    // Capes: a named folder is taken as given; otherwise six candidates in order.
    auto c = capeTextureCandidates("Cape_Plate_A_01", true);
    assert(c.size() == 6 && c[0] == "Item\\ObjectComponents\\Cape\\Cape_Plate_A_01.blp" &&
           c[1] == "Item\\TextureComponents\\Cape\\Cape_Plate_A_01.blp" && c[2] == "Item\\ObjectComponents\\Cape\\Cape_Plate_A_01_F.blp" &&
           c[5] == "Item\\TextureComponents\\Cape\\Cape_Plate_A_01_U.blp");
    c = capeTextureCandidates("Item/ObjectComponents/Cape/Cape_X.BLP", false);
    assert(c.size() == 1 && c[0] == "Item\\ObjectComponents\\Cape\\Cape_X.BLP");
    assert(capeTextureCandidates("", false).empty());

    // Guild tabard: background, emblem and border over both torso halves, only where the art exists.
    assets.files = {"Textures\\GuildEmblems\\Background_05_TU_U.blp", "Textures\\GuildEmblems\\Emblem_12_03_TU_U.blp",
                    "Textures\\GuildEmblems\\Border_02_01_TU_U.blp", "Textures\\GuildEmblems\\Background_05_TL_U.blp"};
    std::vector<std::pair<int, std::string>> layers;
    appendGuildTabardLayers(assets, {12, 3, 2, 1, 5}, layers);
    assert(layers.size() == 4 && layers[0].first == 3 && layers[0].second == "Textures\\GuildEmblems\\Background_05_TU_U.blp" &&
           layers[2].second == "Textures\\GuildEmblems\\Border_02_01_TU_U.blp" && layers[3].first == 4);

    // ItemDisplayInfo from the client: left model first, .mdx -> .m2, the right
    // pair only where there is no left one.
    std::ifstream in(std::string(argv[1]) + "/ItemDisplayInfo.dbc", std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
    DBCFile dbc;
    assert(dbc.load(bytes));
    uint32_t withModel = 0, m2 = 0, rightOnly = 0;
    for (uint32_t i = 0; i < dbc.getRecordCount(); ++i) {
        const auto art = readItemDisplayArt(dbc, i);
        if (art.modelFile.empty()) continue;
        ++withModel;
        if (art.modelFile.size() > 3 && art.modelFile.compare(art.modelFile.size() - 3, 3, ".m2") == 0) ++m2;
        if (dbc.getString(i, 1).empty()) ++rightOnly;
    }
    assert(withModel > 10000 && m2 == withModel);
    std::printf("PASS item textures: region folders, _F/_U/bare order, 6 cape candidates, tabard layers; %u ItemDisplayInfo models all .m2 (%u from the right pair)\n", withModel, rightOnly);
    return 0;
}
