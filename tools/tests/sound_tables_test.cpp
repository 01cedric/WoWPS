// 4.1868 SoundTables: footsteps by terrain, UISoundLookups, liquid ambience and world sound
// emitters, read from the user's client tables. Skips (exit 0 with a note) when absent.
#include "audio/sound_tables.hpp"
#include "pipeline/dbc_loader.hpp"
#include "synthetic_dbc.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

using wowee::audio::SoundTables;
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
bool nameIs(const SoundTables& t, uint32_t id, const char* fileStem) {
    const auto* e = t.entry(id);
    if (!e || e->paths.empty()) return false;
    return e->paths.front().find(fileStem) != std::string::npos;
}
}  // namespace

static void checkSynthetic() {
    std::vector<testdbc::Field> entry(30);
    entry[0]=int64_t(51);entry[3]=std::string("step.wav");entry[23]=std::string("Fixture");entry[24]=0.75f;
    auto sounds=testdbc::make(30,{entry});
    auto lookup=testdbc::make(5,{{1,2,3,51,52}});
    auto terrain=testdbc::make(6,{{7,0,0,0,3}});
    auto kinds=testdbc::make(1,{{3}});
    auto ui=testdbc::make(3,{{8,51,std::string("confirm")}});
    auto wet=testdbc::make(5,{{15,0,0,2,53}});
    auto speed=testdbc::make(4,{{1,2,4,54}});
    auto weather=testdbc::make(2,{{7,55}});
    auto emit=testdbc::make(10,{{1,20.f,30.f,10.f,0,0,0,51,99,std::string("spot")}});
    SoundTables t;
    t.loadSoundEntries(sounds.get());
    t.loadFootsteps(lookup.get(),terrain.get(),kinds.get());
    t.loadUiLookups(ui.get());
    t.loadLiquids(wet.get(),speed.get());
    t.loadWeather(weather.get());
    t.loadEmitters(emit.get());
    const auto* path=t.entry(51);
    check(path && path->paths.size()==1 && path->paths.front()=="Fixture\\step.wav" && path->volume==.75f,"synthetic sound entry and volume");
    check(t.footstepSound(2,7,false)==51 && t.footstepSound(2,7,true)==52,"synthetic footstep and splash");
    check(t.uiLookup("CONFIRM")==51 && !t.uiLookup("other"),"synthetic interface lookup");
    check(t.liquidSound(15)==53 && t.waterTypeSound(2,4)==54,"synthetic liquid and current");
    check(t.weatherSound(7)==55 && !t.weatherSound(0),"synthetic weather");
    check(t.emittersOnMap(99).size()==1 && t.emittersOnMap(99)[0]->soundId==51 && t.emittersOnMap(2).empty(),"synthetic map emitter");
}

int main(int argc, char** argv) {
    checkSynthetic();
    const char* env = std::getenv("WOWPS_DBC_DIR");
    const std::string dir = argc > 1 ? argv[1] : env ? env : "Data/dbc";
    auto se = load(dir, "SoundEntries.dbc");
    auto ftl = load(dir, "FootstepTerrainLookup.dbc");
    auto tt = load(dir, "TerrainType.dbc");
    auto tts = load(dir, "TerrainTypeSounds.dbc");
    auto cr = load(dir, "ChrRaces.dbc");
    auto cdi = load(dir, "CreatureDisplayInfo.dbc");
    auto cmd = load(dir, "CreatureModelData.dbc");
    auto csd = load(dir, "CreatureSoundData.dbc");
    auto ui = load(dir, "UISoundLookups.dbc");
    auto lt = load(dir, "LiquidType.dbc");
    auto swt = load(dir, "SoundWaterType.dbc");
    auto em = load(dir, "SoundEmitters.dbc");
    if (!se || !ftl || !tt || !tts || !cr || !cdi || !cmd || !csd || !ui || !lt || !swt || !em) {
        std::printf("SKIP no client DBCs in %s\n", dir.c_str());
        return failures ? 1 : 0;
    }
    SoundTables t;
    t.loadSoundEntries(se.get());
    t.loadFootsteps(ftl.get(), tt.get(), tts.get());
    t.loadCreatureSounds(cr.get(), cdi.get(), cmd.get(), csd.get());
    t.loadUiLookups(ui.get());
    t.loadLiquids(lt.get(), swt.get());
    t.loadEmitters(em.get());

    // Footsteps: human (race 1) and dwarf (race 3) models step with footstep ids 7 and 8.
    const uint32_t human = t.footstepIdForRace(1, false), dwarf = t.footstepIdForRace(3, true);
    check(human == 7, "human male model -> CreatureSoundData footstep id 7");
    check(dwarf == 8, "dwarf female model -> footstep id 8");
    check(t.terrainSound(2) == 3 && t.terrainSound(10) == 0, "TerrainType Stone -> sound 3, None -> none");
    check(nameIs(t, t.footstepSound(human, 2, false), "mFootMediumLargeStone"), "human on Stone steps on medium-large stone");
    check(nameIs(t, t.footstepSound(dwarf, 3, false), "mFootSmallSnow"), "dwarf on Snow steps on small snow");
    check(nameIs(t, t.footstepSound(human, 9, false), "Grass"), "DustyGrass shares the grass row");
    check(t.footstepSound(human, 11, false) == 0, "Water has no step row (its splash comes from the liquid)");
    check(t.footstepSound(human, 0, true) != 0 && t.footstepSound(human, 0, true) != t.footstepSound(human, 0, false),
          "shallow water picks the splash column");

    // UISoundLookups.
    check(t.uiLookup("mainmenuopen") == 850 && t.uiLookup("LEVELUP") == 888, "UISoundLookups names resolve case-insensitively");
    check(t.uiLookup("nosuchname") == 0, "an unknown name resolves to nothing");

    // Liquids: LiquidType.SoundID, and SoundWaterType for the bare MCLQ kinds.
    check(t.liquidSound(1) == 1111 && t.liquidSound(5) == 1112 && t.liquidSound(9) == 1113, "water still/slow/fast");
    check(t.liquidSound(2) == 1114 && t.liquidSound(3) == 3072 && t.liquidSound(4) == 3880, "ocean, magma, slime");
    check(t.waterTypeSound(2, 4) == 3052, "SoundWaterType magma at speed 4 flows");
    check(t.liquidSound(0) == 1111, "an MCLQ water chunk (kind 0) uses SoundWaterType");

    // Emitters.
    const auto northrend = t.emittersOnMap(571);
    check(northrend.size() == 334, "334 fixed emitters in Northrend");
    check(!northrend.empty() && t.entry(northrend.front()->soundId) != nullptr, "an emitter's sound has files");
    check(t.emittersOnMap(9999).empty(), "an unknown map has none");

    // 4.1894 Weather.dbc: the WeatherState AzerothCore sends is the row id; AmbienceID its bed.
    if (auto weather = load(dir, "Weather.dbc")) {
        t.loadWeather(weather.get());
        check(t.weatherSound(3) == 8533 && t.weatherSound(5) == 8535, "light and heavy rain have their beds");
        check(t.weatherSound(8) == 8538 && t.weatherSound(42) == 8557, "heavy snow and heavy sandstorm");
        check(t.weatherSound(0) == 0 && t.weatherSound(1) == 0, "fine weather and fog play nothing");
        check(t.entry(t.weatherSound(4)) != nullptr, "the medium rain bed has files");
    } else {
        check(false, "Weather.dbc present beside the other tables");
    }

    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
