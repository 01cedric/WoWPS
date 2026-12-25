#include "pipeline/casc_reader.hpp"
#include "core/casc_index.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>
#include <zlib.h>

namespace wowee::pipeline {
namespace {
using Result=LocalCasc::Result;
using Bytes=LocalCasc::Bytes;
using core::casc::le32;
constexpr size_t limit=LocalCasc::limit;
uint32_t be32(const uint8_t* p) {
    return uint32_t(p[0])<<24 | uint32_t(p[1])<<16 | uint32_t(p[2])<<8 | p[3];
}
Result appendZ(uint8_t* data,size_t length,size_t budget,Bytes& out) {
    z_stream z{};
    z.next_in=data;
    z.avail_in=static_cast<uInt>(length);
    if (inflateInit(&z)!=Z_OK) return Result::Limit;
    struct Cleanup { z_stream* z; ~Cleanup(){inflateEnd(z);} } guard{&z};
    std::array<uint8_t,16384> part;
    for (;;) {
        z.next_out=part.data();
        z.avail_out=static_cast<uInt>(part.size());
        const auto rc=inflate(&z,Z_NO_FLUSH);
        const auto n=part.size()-z.avail_out;
        if (n>limit-out.size()) return Result::Limit;
        if (n>budget) return Result::Corrupt;
        out.insert(out.end(),part.begin(),part.begin()+n);
        budget-=n;
        if (rc==Z_STREAM_END) return z.avail_in==0?Result::Ok:Result::Corrupt;
        if (rc!=Z_OK || (!n && !z.avail_in)) return Result::Corrupt;
    }
}
// BLTE starts after the 30-byte local envelope. Check all descriptors and
// modes before producing output. The caller publishes successful reads only.
Result decode(Bytes& block,Bytes& out) {
    if (block.size()<9 || std::memcmp(block.data(),"BLTE",4)) return Result::Corrupt;
    const size_t header=be32(block.data()+4);
    size_t count=1;
    if (header) {
        if (header<36 || header>=block.size() || block[8]!=15) return Result::Corrupt;
        count=be32(block.data()+8)&0xffffff;
        if (header!=12+count*24) return Result::Corrupt;
        if (count>65536) return Result::Limit;
    }
    const size_t first=header?header:8;
    size_t pos=first,expected=0;
    auto packed=[&](size_t i){return header?be32(block.data()+12+i*24):block.size()-8;};
    for (size_t i=0;i<count;++i) {
        const size_t n=packed(i);
        if (!n || n>block.size()-pos) return Result::Corrupt;
        if (block[pos]=='E') return Result::Encrypted;
        if (block[pos]!='N' && block[pos]!='Z') return Result::Unsupported;
        if (header) {
            const size_t raw=be32(block.data()+16+i*24);
            if (raw>limit-expected) return Result::Limit;
            if (block[pos]=='N' && raw!=n-1) return Result::Corrupt;
            expected+=raw;
        }
        pos+=n;
    }
    if (pos!=block.size()) return Result::Corrupt;
    out.reserve(expected);
    pos=first;
    for (size_t i=0;i<count;++i) {
        const size_t n=packed(i),before=out.size();
        const size_t raw=header?be32(block.data()+16+i*24):limit;
        if (block[pos]=='N') {
            out.insert(out.end(),block.begin()+pos+1,block.begin()+pos+n);
        } else {
            const auto status=appendZ(block.data()+pos+1,n-1,raw,out);
            if (status!=Result::Ok) return status;
        }
        if (header && out.size()-before!=raw) return Result::Corrupt;
        pos+=n;
    }
    return Result::Ok;
}
}

LocalCasc::Result LocalCasc::open(const std::string& directory) {
    // On failure a previous client's ID table must never remain visible.
    count_=0;
    tables_={};
    path_=directory+"/data";
    const auto files=core::casc::newest(path_);
    decltype(tables_) pending;
    size_t total=0;
    static_assert(sizeof(Row)==18);
    for (size_t i=0;i<files.size();++i) {
        if (files[i].empty()) continue;
        std::ifstream index(path_+"/"+files[i],std::ios::binary);
        const auto bytes=core::casc::tableBytes(index,i);
        if (!bytes) return Result::InvalidIndex;
        total+=bytes/sizeof(Row);
        if (total>4000000) return Result::Limit;
        auto& rows=pending[i];
        rows.resize(bytes/sizeof(Row));
        if (!index.read(reinterpret_cast<char*>(rows.data()),bytes)) return Result::InvalidIndex;
        auto byPrefix=[](const Row& a,const Row& b){return std::memcmp(a.data(),b.data(),9)<0;};
        if (!std::is_sorted(rows.begin(),rows.end(),byPrefix))
            std::sort(rows.begin(),rows.end(),byPrefix);
    }
    if (!total) return Result::NoIndex;
    tables_=std::move(pending);
    count_=total;
    return Result::Ok;
}

LocalCasc::Result LocalCasc::read(const Id& id,Bytes& output) const {
    output.clear();
    if (!count_) return Result::NoIndex;
    Result failure=Result::NotFound;
    unsigned candidates=0;
    for (const auto& rows:tables_) {
        auto it=std::lower_bound(rows.begin(),rows.end(),id,[](const Row& row,const Id& key){
            return std::memcmp(row.data(),key.data(),9)<0;
        });
        for (;it!=rows.end() && !std::memcmp(it->data(),id.data(),9);++it) {
            if (++candidates>64) return Result::Ambiguous;
            const auto* r=it->data();
            const uint64_t location=uint64_t(r[9])<<32 | be32(r+10);
            const uint64_t start=location&0x3fffffff;
            const uint32_t span=le32(r+14);
            if (span<39) { failure=Result::Corrupt; continue; }
            char name[24];
            std::snprintf(name,sizeof(name),"/data.%03u",unsigned(location>>30));
            std::ifstream f(path_+name,std::ios::binary|std::ios::ate);
            if (!f) { failure=Result::MissingSegment; continue; }
            uint8_t envelope[30];
            if (f.tellg()<std::streamoff(start+span) || !f.seekg(start) ||
                !f.read(reinterpret_cast<char*>(envelope),sizeof(envelope))) {
                failure=Result::Corrupt;
                continue;
            }
            if (!std::equal(it->begin(),it->begin()+9,std::make_reverse_iterator(envelope+16))) {
                failure=Result::Corrupt;
                continue;
            }
            if (!std::equal(id.begin(),id.end(),std::make_reverse_iterator(envelope+16))) continue;
            if (le32(envelope+16)!=span) return Result::Corrupt;
            if (span>limit) return Result::Limit;
            Bytes block(span-sizeof(envelope)),pending;
            if (!f.read(reinterpret_cast<char*>(block.data()),block.size())) return Result::Corrupt;
            auto status=decode(block,pending);
            if (status==Result::Ok) output.swap(pending);
            return status;
        }
    }
    return failure;
}
} // namespace wowee::pipeline
