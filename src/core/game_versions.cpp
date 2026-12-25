#include "core/game_versions.hpp"
#include <array>
#include "core/casc_index.hpp"
#include <fstream>
#ifdef WOWEE_PS4
#include <dirent.h>
#include <sys/stat.h>
#else
#include <filesystem>
#endif

namespace wowee::core {

namespace {
using View = std::string_view;

bool localIndices(const std::string& path) {
    const auto latest=casc::newest(path);
    for (size_t i=0;i<latest.size();++i) {
        if (latest[i].empty()) continue;
        std::ifstream file(path+"/"+latest[i],std::ios::binary);
        if (casc::tableBytes(file,i)) return true;
    }
    return false;
}

bool isDir(const std::string& path) {
#ifdef WOWEE_PS4
    struct stat st{};
    return stat(path.c_str(),&st)==0 && S_ISDIR(st.st_mode);
#else
    std::error_code ec;
    return std::filesystem::is_directory(path,ec);
#endif
}

struct Profile { View id; const char* product; const char* folder; const char* build; const char* previous; };
constexpr Profile profiles[]={
    {"forever","wowf","_forever_","1.60.1.71619","1.60.1.70862"},
    {"classic","wow_classic_era","_classic_era_","1.15.9.71313","1.15.9.70576"}
};
const Profile* findProfile(View id) {
    for (const auto& p:profiles) if (p.id==id) return &p;
    return nullptr;
}

BuildState flavor(const std::string& path,const Profile& p) {
    std::ifstream f(path,std::ios::binary);
    if (!f) return BuildState::Missing;
    char buf[257]{};
    f.read(buf,sizeof(buf));
    if (f.bad() || !f.eof()) return BuildState::InvalidFlavor;
    View text(buf,static_cast<size_t>(f.gcount()));
    if (text.substr(0,3)=="\xef\xbb\xbf") text.remove_prefix(3);
    const auto eol=text.find('\n');
    if(eol==View::npos) return BuildState::InvalidFlavor;
    View header=text.substr(0,eol);
    if(!header.empty() && header.back()=='\r') header.remove_suffix(1);
    if(header!="Product Flavor!STRING:0") return BuildState::InvalidFlavor;
    text.remove_prefix(eol+1);
    while(!text.empty() && (text.back()=='\r' || text.back()=='\n')) text.remove_suffix(1);
    if(text.empty() || text.find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789")!=View::npos)
        return BuildState::InvalidFlavor;
    return text==p.product?BuildState::Matches:BuildState::WrongFlavor;
}

bool isVersion(View v) {
    unsigned dots=0,digits=0;
    for (char c:v) {
        if (c=='.' && digits>0) { ++dots; digits=0; }
        else if (c<'0'||c>'9'||++digits>9) return false;
    }
    return dots==3 && digits>0;
}

BuildState versionInfo(const std::string& path, const Profile& p) {
    std::ifstream file(path,std::ios::binary);
    if (!file) return BuildState::Missing;
    // Keep malformed or very large manifests out of the menu worker.
    std::string text(131073,'\0');
    file.read(text.data(),text.size());
    if (!file.eof() || file.bad() || file.gcount()<=0) return BuildState::Invalid;
    text.resize(static_cast<size_t>(file.gcount()));
    if (text.find('\0')!=std::string::npos) return BuildState::Invalid;
    View lines(text);
    if (lines.substr(0,3)=="\xef\xbb\xbf") lines.remove_prefix(3);
    auto next=[](View& input,char sep) {
        const auto pos=input.find(sep);
        auto part=input.substr(0,pos);
        input.remove_prefix(pos==View::npos?input.size():pos+1);
        return part;
    };
    int version=-1,active=-1,product=-1,columns=0;
    bool listed=false,conflict=false,versionOnly=false;
    View selected;
    while (!lines.empty()) {
        View line=next(lines,'\n');
        if (!line.empty() && line.back()=='\r') line.remove_suffix(1);
        if (line.empty()) continue;
        if (line.size()>16384) return BuildState::Invalid;
        View ver,state,sku;
        int col=0;
        for (;;) {
            bool more=line.find('|')!=View::npos;
            View field=next(line,'|');
            if (!columns) {
                View name=next(field,'!');
                if (name=="Product") { if(product>=0)return BuildState::Invalid; product=col; }
                if (name=="Version") { if(version>=0)return BuildState::Invalid; version=col; }
                if (name=="Active") { if(active>=0)return BuildState::Invalid; active=col; }
            } else {
                if (col==product) sku=field;
                if (col==version) ver=field;
                if (col==active) state=field;
            }
            if (++col>128) return BuildState::Invalid;
            if (!more) break;
        }
        if (!columns) {
            if (version<0 || active<0) return BuildState::Invalid;
            columns=col;
            continue;
        }
        if (col!=columns || (state!="0" && state!="1")) return BuildState::Invalid;
        if (product>=0 && sku!=p.product) continue;
        listed=true;
        if (state=="0") continue;
        if (!isVersion(ver)) return BuildState::Invalid;
        if (product<0 && (ver==p.build || ver==p.previous)) versionOnly=true;
        if (!selected.empty() && selected!=ver) conflict=true;
        selected=ver;
    }
    if (!columns) return BuildState::Invalid;
    if (!listed) return BuildState::NotListed;
    if (selected.empty()) return BuildState::Inactive;
    if (product<0) return versionOnly?BuildState::VersionOnly:BuildState::Different;
    if (conflict) return BuildState::Conflicting;
    if (selected==p.build) return BuildState::Matches;
    return selected==p.previous?BuildState::Previous:BuildState::Different;
}
} // namespace

const char* clientProduct(std::string_view id) {
    const auto* p=findProfile(id);
    return p?p->product:nullptr;
}

const char* expectedClientBuild(std::string_view id) {
    const auto* p=findProfile(id);
    return p?p->build:nullptr;
}

ClientProbe probeClient(std::string_view id, const std::string& dataDir) {
    const auto* p=findProfile(id);
    if (!p || dataDir.empty()) return {ClientStorage::Unknown};
    auto storage=probeClientStorage(dataDir);
    if (storage==ClientStorage::Missing) return {storage};
    auto dir=dataDir;
    while (!dir.empty() && (dir.back()=='/' || dir.back()=='\\')) dir.pop_back();
    auto last=dir.find_last_of("/\\");
    auto parent=last==std::string::npos?std::string{}:dir.substr(0,last+1);
    const auto sub=parent+p->folder+"/";
    auto product=flavor(sub+".flavor.info",*p);
    if (product==BuildState::Missing) product=flavor(parent+".flavor.info",*p);
    if (product==BuildState::WrongFlavor || product==BuildState::InvalidFlavor) return {storage,product};
    auto build=versionInfo(parent+".build.info",*p);
    if (build==BuildState::Missing) build=versionInfo(dir+"/.build.info",*p);
    if (build==BuildState::Missing || build==BuildState::NotListed) {
        const auto own=versionInfo(sub+".build.info",*p);
        if (own!=BuildState::Missing) build=own;
    }
    return {storage,build};
}

const char* clientProbeStatus(std::string_view id, ClientProbe p) {
    const bool classic=id=="classic";
    if (!classic && id!="forever") return "Unavailable in this build";
    switch (p.storage) {
    case ClientStorage::Checking: return "Checking local data...";
    case ClientStorage::Missing: return classic?"Missing gamefiles/classic/Data":"Missing gamefiles/forever/Data";
    case ClientStorage::MPQ: return classic?"MPQ detected   /   Not a modern Classic layout":"MPQ detected   /   Forever unavailable";
    case ClientStorage::Mixed: return "Mixed MPQ and CASC data   /   Separate editions";
    case ClientStorage::Unknown: return "Data layout not recognized   /   Unavailable";
    case ClientStorage::CASC: break;
    }
    switch (p.build) {
    case BuildState::Matches: return classic?"CASC   /   1.15.9.71313 listed   /   Not playable":"CASC   /   1.60.1.71619 listed   /   Not playable";
    case BuildState::VersionOnly: return "CASC   /   Version only, product unknown";
    case BuildState::NotListed: return "CASC   /   Product not listed";
    case BuildState::WrongFlavor: return "CASC   /   Wrong product in .flavor.info";
    case BuildState::InvalidFlavor: return "CASC   /   Invalid .flavor.info";
    case BuildState::Previous: return "CASC   /   Previous build listed";
    case BuildState::Conflicting: return "CASC   /   Multiple active builds for this product";
    case BuildState::Different: return "CASC   /   Different build listed   /   Unavailable";
    case BuildState::Inactive: return "CASC   /   No active build   /   Unavailable";
    case BuildState::Invalid: return "CASC   /   Invalid .build.info   /   Unavailable";
    default: return "CASC   /   Missing .build.info   /   Unavailable";
    }
}

ClientStorage probeClientStorage(const std::string& directory) {
    // Directory names alone can be leftovers of an older install. Check the
    // first block of candidate archives, once, outside the render loop.
    bool mpq=false, casc=false;
    unsigned inspected=0;
    auto inspect=[&](const std::string& name) {
        if(name.size()<5 || mpq || inspected>=64) return;
        const size_t n=name.size();
        if(name[n-4]!='.' || (name[n-3]|32)!='m' || (name[n-2]|32)!='p' || (name[n-1]|32)!='q')return;
        ++inspected;
        std::ifstream f(directory+"/"+name,std::ios::binary);
        std::array<char,32> h{};
        if(f.read(h.data(),h.size()) && h[0]=='M' && h[1]=='P' && h[2]=='Q'
           && (h[3]==0x1a || h[3]==0x1b)) mpq=true;
    };
#ifdef WOWEE_PS4
    auto* dir=opendir(directory.c_str());
    if(!dir)return ClientStorage::Missing;
    while(const auto* e=readdir(dir)) {
        inspect(e->d_name);
        if(mpq || inspected>=64)break;
    }
    closedir(dir);
#else
    std::error_code ec;
    std::filesystem::directory_iterator it(directory,ec),end;
    if(ec)return ClientStorage::Missing;
    for(;it!=end && !ec && !mpq && inspected<64;it.increment(ec))
        if(it->is_regular_file(ec))inspect(it->path().filename().string());
#endif
    std::ifstream data(directory+"/data/data.000",std::ios::binary);
#ifdef WOWEE_PS4
    struct stat st{};
    const bool hasIndices=stat((directory+"/indices").c_str(),&st)==0 && S_ISDIR(st.st_mode);
#else
    const bool hasIndices=std::filesystem::is_directory(directory+"/indices",ec);
#endif
    // The data segments can be multi-GB. Never load one into memory.
    char first=0;
    casc=bool(data.get(first)) && (hasIndices || localIndices(directory+"/data"));
    if(mpq && casc)return ClientStorage::Mixed;
    return mpq?ClientStorage::MPQ:casc?ClientStorage::CASC:ClientStorage::Unknown;
}

static std::string& chosenStorage() {
    static std::string v = "wotlk";
    return v;
}

bool isImplemented(std::string_view id) {
    for (const auto& v : kGameVersions)
        if (id == v.id) return v.implemented;
    return false;
}
const std::string& chosenGameVersion() { return chosenStorage(); }
void setChosenGameVersion(std::string_view id) { if (isImplemented(id)) chosenStorage() = std::string(id); }

std::string gameFilesDir(std::string_view id) {
#if defined(WOWEE_PS4)
    return "/data/wow_ps/gamefiles/" + std::string(id) + "/Data";
#else
    return "gamefiles/" + std::string(id) + "/Data";  // host builds use a relative path
#endif
}

std::string clientDataDir(std::string_view id) {
    auto dir=gameFilesDir(id);
    if (findProfile(id) && !isDir(dir)) {
        auto shared=gameFilesDir("shared");
        if (isDir(shared)) return shared;
    }
    return dir;
}

std::string dataRootFor(std::string_view id, const std::string& existingRoot) {
    if (id == "wotlk") return existingRoot;
    return clientDataDir(id);  // not "data/": collides with the package's "Data/" on the case-insensitive PS4 package paths
}

}  // namespace wowee::core
