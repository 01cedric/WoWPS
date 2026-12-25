#pragma once
#include <array>
#include <fstream>
#include <string_view>
#ifdef WOWEE_PS4
#include <dirent.h>
#else
#include <filesystem>
#endif

namespace wowee::core::casc {
using View = std::string_view;
using IndexFiles=std::array<std::string,16>;
inline IndexFiles newest(const std::string& path) {
    std::array<std::string,16> latest{};
    auto consider = [&](const std::string& f) {
        if (f.size()!=14 || f[0]!='0') return;
        std::string normalized=f;
        for(auto& c:normalized) if (c>='A' && c<='Z') c+=32;
        if (normalized.compare(10,4,".idx")) return;
        for (size_t i=0;i<10;++i) {
            if (std::string_view("0123456789abcdef").find(normalized[i])==View::npos) return;
        }
        const auto bucket=View("0123456789abcdef").find(normalized[1]);
        auto& selected=latest[bucket];
        auto previous=selected;
        for (auto& c:previous) if (c>='A' && c<='Z') c+=32;
        if (normalized>previous || (normalized==previous && f<selected)) selected=f;
    };
#ifdef WOWEE_PS4
    auto* d=opendir(path.c_str());
    if (!d) return latest;
    for (unsigned i=0;i<4096;++i) {
        const auto* entry=readdir(d);
        if (!entry) break;
        consider(entry->d_name);
    }
    closedir(d);
#else
    std::error_code ec;
    std::filesystem::directory_iterator it(path,ec), end;
    for (unsigned i=0;i<4096 && !ec && it!=end;++i,it.increment(ec))
        if (it->is_regular_file(ec)) consider(it->path().filename().string());
#endif
    return latest;
}

inline unsigned le32(const unsigned char* h) {
    return unsigned(h[0]) | unsigned(h[1])<<8 | unsigned(h[2])<<16 | unsigned(h[3])<<24;
}
// Recognize the local v7 format only. Leave the stream at the first row.
inline unsigned tableBytes(std::ifstream& f,size_t bucket) {
    unsigned char h[40]{};
    if (!f.read(reinterpret_cast<char*>(h),sizeof(h))) return 0;
    const unsigned bytes=le32(h+32);
    if (le32(h)!=16 || h[8]!=7 || h[9] || h[10]!=bucket || h[11] ||
        h[12]!=4 || h[13]!=5 || h[14]!=9 || h[15]!=30 || !bytes || bytes%18) return 0;
    f.seekg(0,std::ios::end);
    if (!f || f.tellg()<std::streamoff(40)+bytes) return 0;
    f.seekg(40);
    return f?bytes:0;
}
} // namespace wowee::core::casc
