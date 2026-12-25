// 4.1866 WorldStateZoneSounds.dbc: the music a world state switches in, read from the user's client tables.
// Skips (exit 0 with a note) when the DBC directory is not present.
#include "game/zone_manager.hpp"
#include "pipeline/dbc_loader.hpp"
#include "synthetic_dbc.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <unordered_map>

using wowee::game::ZoneManager;
using wowee::pipeline::DBCFile;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
std::unique_ptr<DBCFile> load(const std::string& dir, const char* name) {
    std::ifstream in(dir + "/" + name, std::ios::binary);
    if (!in) return nullptr;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto dbc = std::make_unique<DBCFile>();
    if (!dbc->load(bytes)) return nullptr;
    return dbc;
}
}  // namespace

static void checkSynthetic() {
    std::vector<testdbc::Field> day(30);
    day[0]=int64_t(40);day[3]=std::string("day");day[23]=std::string("Fixture");
    auto night=day;night[0]=int64_t(41);night[3]=std::string("night");
    auto sounds=testdbc::make(30,{day,night});
    auto music=testdbc::make(8,{{31,0,0,0,0,0,40,41}});
    auto ambience=testdbc::make(3,{{21,41,40}});
    auto states=testdbc::make(7,{{11,1,7,0,0,31,21},{11,2,7,0,0,99,0}});
    ZoneManager zones;
    zones.enrichWorldStateSoundsFromTables(states.get(),music.get(),ambience.get(),sounds.get());
    const auto* row=zones.getWorldStateSound(7,{{11,1}});
    check(row && row->music[0]==std::vector<std::string>{"Fixture\\day"} &&
          row->music[1]==std::vector<std::string>{"Fixture\\night"},"synthetic day and night music paths");
    check(row && row->ambience[0]==row->music[1] && row->ambience[1]==row->music[0],"synthetic ambience switch");
    check(!zones.getWorldStateSound(7,{{11,2}}) && !zones.getWorldStateSound(8,{{11,1}}),"unresolved music and unrelated zones leave current selection intact");
    zones.enrichWorldStateSoundsFromTables(nullptr,nullptr,nullptr,nullptr);
    check(!zones.getWorldStateSound(7,{{11,1}}),"clearing zone tables discards previous overrides");
}

int main(int argc, char** argv) {
    checkSynthetic();
    const char* env = std::getenv("WOWPS_DBC_DIR");
    const std::string dir = argc > 1 ? argv[1] : env ? env : "Data/dbc";
    auto area = load(dir, "AreaTable.dbc");
    auto music = load(dir, "ZoneMusic.dbc");
    auto sounds = load(dir, "SoundEntries.dbc");
    auto ambience = load(dir, "SoundAmbience.dbc");
    auto ws = load(dir, "WorldStateZoneSounds.dbc");
    if (!area || !music || !sounds || !ambience || !ws) {
        std::printf("SKIP no client DBCs in %s\n", dir.c_str());
        return failures ? 1 : 0;
    }
    ZoneManager zm;
    zm.enrichFromTables(area.get(), music.get(), sounds.get());
    zm.enrichWorldStateSoundsFromTables(ws.get(), music.get(), ambience.get(), sounds.get());

    std::unordered_map<uint32_t, uint32_t> states;
    check(zm.getWorldStateSound(4080, states) == nullptr, "no world states: the area keeps its own music");

    // Isle of Quel'Danas (4080): world state 3426 values 0, 1, 2 pick ZoneMusic 394, 395, 396.
    states[3426] = 1;
    const auto* row = zm.getWorldStateSound(4080, states);
    check(row && row->value == 1 && !row->music[0].empty(), "Isle of Quel'Danas phase 1 switches its music");
    states[3426] = 2;
    const auto* row2 = zm.getWorldStateSound(4080, states);
    check(row2 && row2->value == 2 && row2 != row, "phase 2 picks the next row");
    states[3426] = 7;
    check(zm.getWorldStateSound(4080, states) == nullptr, "a value no row names keeps the area's own music");

    // Wintergrasp (4197): world state 3710 = 1 switches music and ambience.
    states.clear();
    states[3710] = 1;
    const auto* wg = zm.getWorldStateSound(4197, states);
    check(wg && !wg->music[0].empty(), "Wintergrasp battle music while 3710 holds 1");
    check(wg && !(wg->ambience[0].empty() && wg->ambience[1].empty()), "Wintergrasp battle ambience");
    states[3710] = 0;
    check(zm.getWorldStateSound(4197, states) == nullptr, "no battle: Wintergrasp keeps its own music");

    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
