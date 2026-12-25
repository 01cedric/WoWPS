#include "core/game_versions.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <cstdio>

int main(int argc,char** argv){
    using namespace wowee::core;
    namespace fs=std::filesystem;
    assert(argc==2);
    const auto data=fs::path(argv[1])/"Data";
    auto check=[&](ClientStorage expected){
        assert(probeClientStorage(data.string())==expected);
        assert(!isImplemented("forever"));
        setChosenGameVersion("forever");
        assert(chosenGameVersion()=="wotlk");
    };
    check(ClientStorage::Missing);
    fs::create_directories(data);
    std::ofstream(data/"patch.MpQ",std::ios::binary)<<"MPQ";
    check(ClientStorage::Unknown);
    fs::create_directories(data/"data");
    std::ofstream(data/"data/data.000",std::ios::binary)<<"fixture";
    check(ClientStorage::Unknown);
    fs::create_directories(data/"indices");
    check(ClientStorage::CASC);
    std::ofstream(data/"patch.MpQ",std::ios::binary)<<"MPQ\x1a"<<std::string(28,'0');
    check(ClientStorage::Mixed);
    fs::remove(data/"data/data.000");
    check(ClientStorage::MPQ);
    assert(dataRootFor("forever","existing")=="gamefiles/forever/Data");
    assert(dataRootFor("wotlk","existing")=="existing");
    assert(!isImplemented("classic") && !isImplemented("vanilla"));
    assert(dataRootFor("classic","existing")=="gamefiles/classic/Data");
    assert(dataRootFor("vanilla","existing")=="gamefiles/vanilla/Data");
    setChosenGameVersion("classic");
    assert(chosenGameVersion()=="wotlk");
    assert(!expectedClientBuild("vanilla") && !expectedClientBuild("wotlk"));
    assert(probeClient("classic",data.string()).storage==ClientStorage::MPQ);
    fs::remove(data/"patch.MpQ");
    fs::remove_all(data/"indices");
    std::ofstream(data/"data/data.000",std::ios::binary)<<"sample";
    const fs::path file=data/"data/0A00000001.idx";
    std::string header(58,'\0');
    header[0]=16; header[8]=7; header[10]=10;
    header[12]=4; header[13]=5; header[14]=9; header[15]=30; header[32]=18;
    auto emit=[&](std::string h){std::ofstream(file,std::ios::binary)<<h;};
    for (size_t i=0;i<header.size();++i) {
        emit(header.substr(0,i)); check(ClientStorage::Unknown);
    }
    for (int i:{0,8,9,10,11,12,13,14,15,32,35}) {
        auto broken=header; broken[i]^=1;
        emit(broken); check(ClientStorage::Unknown);
    }
    emit(header); check(ClientStorage::CASC);
    std::ofstream(data/"data/0a00000002.idx",std::ios::binary)<<"short";
    check(ClientStorage::Unknown);
    fs::remove(data/"data/0a00000002.idx");
    auto build=[&](std::string_view id){
        auto probe=probeClient(id,data.string()+"/");
        assert(probe.storage==ClientStorage::CASC);
        assert(clientProbeStatus(id,probe));
        return probe.build;
    };
    assert(build("classic")==BuildState::Missing);
    const auto info=data.parent_path()/".build.info";
    auto write=[&](const std::string& s){std::ofstream(info,std::ios::binary)<<s;};
    const std::string columns="\xef\xbb\xbfVersion!STRING:0|Product!STRING:0|Active!DEC:1\r\n";
    assert(std::string(clientProduct("classic"))=="wow_classic_era");
    assert(std::string(clientProduct("forever"))=="wowf");
    assert(!clientProduct("vanilla") && !clientProduct("wotlk"));
    write(columns+"1.15.9.71313|wow_classic_era|0\r\n1.60.1.71619|other|1");
    assert(build("classic")==BuildState::Inactive && build("forever")==BuildState::NotListed);
    write(columns+"1.15.9.71313|wowf|1\r\n1.60.1.71619|wow_classic_era|1");
    assert(build("classic")==BuildState::Different && build("forever")==BuildState::Different);
    write(columns+"1.15.9.70576|wow_classic_era|1\r\n1.60.1.70862|wowf|1\r\n");
    assert(build("classic")==BuildState::Previous && build("forever")==BuildState::Previous);
    const std::string current=columns+"1.15.9.71313|wow_classic_era|1\r\n1.60.1.71619|wowf|1\r\n";
    write(current);
    assert(build("classic")==BuildState::Matches && build("forever")==BuildState::Matches);
    const auto sub=data.parent_path()/"_forever_";
    fs::create_directory(sub);
    const auto marker=sub/".flavor.info";
    std::ofstream(marker)<<"Product Flavor!STRING:0\nwow_classic_era\n";
    assert(build("forever")==BuildState::WrongFlavor && build("classic")==BuildState::Matches);
    for (const auto& bad:{std::string("x"),std::string(257,'x'),std::string("Product Flavor!STRING:0\nwowf\nx")}) {
        std::ofstream(marker)<<bad;
        assert(build("forever")==BuildState::InvalidFlavor);
    }
    std::ofstream(marker)<<"\xef\xbb\xbfProduct Flavor!STRING:0\r\nwowf\r\n";
    assert(build("forever")==BuildState::Matches);
    write(current+"1.60.1.70862|wowf|1");
    assert(build("forever")==BuildState::Conflicting);
    write(columns+"1.15.9.71313|wow_classic_era|1");
    assert(build("forever")==BuildState::NotListed);
    std::ofstream(sub/".build.info")<<columns<<"1.60.1.71619|wowf|1";
    assert(build("forever")==BuildState::Matches);
    write(columns+"1.60.1.71619|wowf|0");
    assert(build("forever")==BuildState::Inactive);
    fs::remove(sub/".build.info");
    write("Active|Version\n1|1.12.1.5875");
    assert(build("classic")==BuildState::Different);
    write("Active|Version\n1|1.15.9.713130");
    assert(build("classic")==BuildState::Different);
    write("Active|Version\n1|1.60.1.71619");
    assert(build("forever")==BuildState::VersionOnly);
    write("Active|Product|Version|Product\n1|wowf|1.60.1.71619|wowf");
    assert(build("forever")==BuildState::Invalid);
    for (const auto& malformed:{"","A|Version\n1|1.15.9.70576","Active|Version|Version",
            "Active|Version\n1|1.15.9.70576\n1|bad","Version|Active\n1.15.9.70576|x",
            "Active|Version\n1|1..9.70576","Active|Version\n1|1.15.9.70576|other"}) {
        write(malformed);assert(build("classic")==BuildState::Invalid);
    }
    write(columns+std::string(1,'\0'));
    assert(build("classic")==BuildState::Invalid);
    write(std::string(131073,'!'));
    assert(build("classic")==BuildState::Invalid);
    write("Active|Version\n1|1.15.9.70576");
    fs::rename(info,data/".build.info");
    assert(build("classic")==BuildState::VersionOnly && build("forever")==BuildState::Different);
    const auto cwd=fs::current_path();
    fs::current_path(data.parent_path());
    fs::create_directories("gamefiles/shared/Data");
    assert(dataRootFor("forever","existing")=="gamefiles/shared/Data");
    assert(dataRootFor("classic","existing")=="gamefiles/shared/Data");
    assert(dataRootFor("wotlk","existing")=="existing");
    assert(dataRootFor("vanilla","existing")=="gamefiles/vanilla/Data");
    fs::create_directories("gamefiles/forever/Data");
    assert(dataRootFor("forever","existing")=="gamefiles/forever/Data");
    fs::current_path(cwd);
    puts("PASS shared CASC paths, product and build isolation, per-client metadata, conflicts");
    assert(chosenGameVersion()=="wotlk");
    puts("PASS local v7 index bounds, generations, active builds, mixed roots, Classic and Vanilla");
    puts("PASS Forever preflight, mixed and incomplete data, WotLK isolation");
}
