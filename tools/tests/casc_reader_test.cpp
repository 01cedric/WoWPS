#include "pipeline/casc_reader.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <zlib.h>
using Store=wowee::pipeline::LocalCasc;
using Result=Store::Result;
using Bytes=Store::Bytes;
using Id=Store::Id;
namespace fs=std::filesystem;

void put(Bytes& b,size_t at,size_t n,uint64_t x,bool little=false) {
    for(size_t i=0;i<n;i++) b.at(at+(little?i:n-1-i))=uint8_t(x>>(8*i));
}
void write(const fs::path& path,const Bytes& bytes) {
    std::ofstream f(path,std::ios::binary);
    assert(f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size()));
}
Bytes plain(const std::string& s) {
    Bytes b{'N'};
    b.insert(b.end(),s.begin(),s.end());
    return b;
}
Bytes zipped(const std::string& s) {
    uLongf n=compressBound(s.size());
    Bytes b(n+1,'Z');
    assert(compress(b.data()+1,&n,reinterpret_cast<const uint8_t*>(s.data()),s.size())==Z_OK);
    b.resize(n+1);
    return b;
}
using Part=std::pair<Bytes,size_t>;
Bytes block(std::vector<Part> chunks,bool table=true) {
    const size_t h=table?12+24*chunks.size():0;
    Bytes b{'B','L','T','E',0,0,0,0};
    if(table) {
        b.resize(h);put(b,4,4,h);b[8]=15;put(b,9,3,chunks.size());
    }
    size_t pos=12;
    for(auto& [bytes,n]:chunks) {
        if(table) {put(b,pos,4,bytes.size());put(b,pos+4,4,n);pos+=24;}
        b.insert(b.end(),bytes.begin(),bytes.end());
    }
    return b;
}

struct Fixture {
    Bytes idx=Bytes(40),seg=Bytes(23);
    Fixture(){idx[0]=16;idx[8]=7;idx[10]=10;idx[12]=4;idx[13]=5;idx[14]=9;idx[15]=30;}
    void add(Id id,const Bytes& b) {
        auto p=idx.size(),q=seg.size(),n=b.size()+30;
        idx.resize(p+18);seg.resize(q+30);
        put(idx,32,4,idx.size()-40,true);
        std::copy_n(id.begin(),9,idx.begin()+p);
        put(idx,p+9,5,(uint64_t(301)<<30)+q);
        put(idx,p+14,4,n,true);
        std::reverse_copy(id.begin(),id.end(),seg.begin()+q);
        put(seg,q+16,4,n,true);
        seg.insert(seg.end(),b.begin(),b.end());
    }
};
int main(int argc,char** argv) {
    assert(argc==2);
    const auto root=fs::path(argv[1])/"Data",dir=root/"data";
    fs::create_directories(dir);
    const auto idx=dir/"0A00000002.IDX",seg=dir/"data.301";
    Store store;
    Bytes out{1,2};
    Id a{3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18},b=a,c=a;
    b[15]=19;c[0]=1;
    assert(store.open(root.string())==Result::NoIndex);
    auto check=[&](Id id,Result r,std::string expected=""){
        out={4,5,6};
        assert(store.read(id,out)==r && std::string(out.begin(),out.end())==expected);
    };
    check(a,Result::NoIndex);
    auto mount=[&](const Fixture& f){
        write(idx,f.idx);write(seg,f.seg);
        assert(store.open(root.string())==Result::Ok);
    };
    auto one=[&](const Bytes& data){Fixture f;f.add(a,data);return f;};
    auto single=block({{plain("abc"),3}},false);
    auto multi=block({{plain("hello "),6},{zipped("world"),5}});
    Fixture good;
    good.add(b,single);good.add(a,multi);good.add(c,block({{zipped("z"),1}},false));
    write(dir/"0a00000001.idx",Bytes{1,2,3});
    mount(good);
    assert(store.size()==3);
    check(a,Result::Ok,"hello world");check(b,Result::Ok,"abc");check(c,Result::Ok,"z");
    Id d=a;d[14]=7;check(d,Result::NotFound);
    fs::remove(seg);check(a,Result::MissingSegment);
    write(dir/"0a00000003.idx",{});
    assert(store.open(root.string())==Result::InvalidIndex && !store.size());
    check(a,Result::NoIndex);fs::remove(dir/"0a00000003.idx");
    puts("PASS CASC v7 generations, 40-bit location, 16-byte ID, prefix collision, missing segment, N/Z and N+Z");
    for(size_t i=0;i<multi.size();i++) {
        mount(one(Bytes(multi.begin(),multi.begin()+i)));
        check(a,Result::Corrupt);
    }
    for(size_t i:std::vector<size_t>{0,4,8,11,15,19,39,43,multi.size()-1}) {
        auto bad=multi;bad[i]^=1;mount(one(bad));check(a,Result::Corrupt);
    }
    auto bad=one(single);bad.seg.pop_back();mount(bad);check(a,Result::Corrupt);
    bad=one(single);bad.seg[23+16]^=2;mount(bad);check(a,Result::Corrupt);
    bad=one(single);bad.seg[23+15]^=2;mount(bad);check(a,Result::Corrupt);
    auto trail=zipped("zip");trail.push_back(1);
    mount(one(block({{trail,3}},false)));check(a,Result::Corrupt);
    mount(one(block({{zipped("abc"),2}})));check(a,Result::Corrupt);
    mount(one(block({{zipped("abc"),Store::limit+1}})));check(a,Result::Limit);
    mount(one(block({{plain("prior"),5},{{'E'},1}})));check(a,Result::Encrypted);
    mount(one(block({{{'X'},1}},false)));check(a,Result::Unsupported);
    std::string large(70000,'a');
    mount(one(block({{zipped(large),large.size()}})));check(a,Result::Ok,large);
    Fixture many;
    for (int i=0;i<65;i++) many.add(b,single);
    mount(many);check(a,Result::Ambiguous);
    puts("PASS truncation at every byte, bounds, frame sizes, corrupt zlib, modes, output isolation, caps");
}
