#include "pipeline/mpq_asset_source.hpp"
#include "first_launch.hpp"
#include <StormLib.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <string>
using namespace wowee;
namespace fs=std::filesystem;
using Source=pipeline::MpqAssetSource;
void archive(const fs::path& path,const std::string& name,const std::string& value) {
    HANDLE mpq=nullptr,file=nullptr;
    assert(SFileCreateArchive(path.c_str(),0,16,&mpq));
    assert(SFileCreateFile(mpq,name.c_str(),0,value.size(),0,MPQ_FILE_COMPRESS,&file));
    assert(SFileWriteFile(file,value.data(),value.size(),MPQ_COMPRESSION_ZLIB));
    assert(SFileFinishFile(file));
    assert(SFileCloseArchive(mpq));
}
int main(int argc,char** argv) {
    assert(argc==2);
    const fs::path base=argv[1];
    auto root=base/"gamefiles/wotlk/Data";
    fs::create_directories(root/"deDE");
    std::string error;
    assert(!Source::open(root.string(),&error) && !error.empty());
    const std::string name="dbfilesclient\\spell.dbc";
    archive(root/"Common.MPQ",name,"base");
    archive(root/"LichKing.MPQ","world\\maps\\azeroth\\azeroth.wdt","map");
    archive(root/"deDE/locale-deDE.MPQ",name,"locale");
    archive(root/"patch.MPQ",name,"patch");
    archive(root/"deDE/patch-deDE.MPQ",name,"localized");
    archive(root/"patch-2.MPQ",name,"second");
    archive(root/"deDE/patch-deDE-2.MPQ",name,"last");
    std::ofstream(root/"._common.mpq")<<"ignore";
    auto plan=tools::planFirstLaunch(base.string(),root.string());
    assert(plan.hasArchives && plan.archives.size()==7 && plan.expansion=="wotlk");
    auto src=Source::open(root.string(),&error);
    assert(src && error.empty() && src->archiveCount()==7 && src->expansion()=="wotlk");
    assert(src->locale()=="deDE" && src->hasFile(name));
    const auto data=src->readFile(name);
    assert(std::string(data.begin(),data.end())=="last");
    assert(src->readFileBounded(name,3).empty());
    assert(src->readFileBounded(name,4)==data);
    assert(src->readFile("world\\maps\\azeroth\\azeroth.wdt").size()==3);
    assert(!src->hasFile("no-file") && src->readFile("no-file").empty());
    src.reset();
    puts("PASS first launch with seven synthetic MPQs, German locale, override order, bounded reads");
    std::ofstream(root/"LichKing.MPQ",std::ios::binary)<<"broken";
    auto damaged=Source::open(root.string(),&error);
    assert(!damaged && !error.empty());
    puts("PASS damaged WotLK base archive never treated as a working WotLK source");
}
