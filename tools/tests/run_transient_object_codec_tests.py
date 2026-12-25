#!/usr/bin/env python3
"""Compile the actual transient object codec without a full realm build."""
import os
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / "src/game/local_realm.cpp").read_text(encoding="utf-8")
header = (ROOT / "include/game/local_gameplay.hpp").read_text(encoding="utf-8")

def function(name):
    start = source.index(name)
    brace = source.index("{", start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]

view_start = header.index("struct LocalTransientObjectView {")
view = header[view_start:header.index("\n};", view_start) + 3]
io = source[source.index("struct Writer {"):source.index("void writeItemInstance(")]
constants = "\n".join(line for line in source.splitlines() if line.startswith("constexpr size_t HeaderSize =") or line.startswith("constexpr size_t TransientObjectWireBytes="))
program = """
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <vector>
""" + view + io + constants + function("bool validPosition(") + function("void writeTransientObjectView(") + function("bool readTransientObjectView(") + r"""
int main() {
    static_assert(TransientObjectWireBytes==41);
    for(const uint32_t flags:{0u,16u,32u,0xffffffffu}) {
        LocalTransientObjectView object;object.guid=0xf120000100000007ULL;
        object.entry=148838;object.mapId=object.instanceId=109;object.flags=flags;
        Writer wire;writeTransientObjectView(wire,object);
        assert(wire.bytes.size()==TransientObjectWireBytes);
        Reader reader(wire.bytes.data(),wire.bytes.size());LocalTransientObjectView decoded;
        assert(readTransientObjectView(reader,decoded)&&reader.done()&&decoded==object);
        for(size_t size=0;size<wire.bytes.size();++size) {
            Reader shortReader(wire.bytes.data(),size);LocalTransientObjectView rejected;
            assert(!readTransientObjectView(shortReader,rejected));
        }
        Writer page;for(size_t i=0;i<TransientObjectsPerPage;++i)writeTransientObjectView(page,object);
        assert(HeaderSize+23+page.bytes.size()<=MaxPacket);
        object.x=std::numeric_limits<float>::quiet_NaN();Writer invalid;writeTransientObjectView(invalid,object);
        Reader invalidReader(invalid.bytes.data(),invalid.bytes.size());
        assert(!readTransientObjectView(invalidReader,decoded));
    }
    std::cout<<"PASS actual transient codec: flags, all truncations, invalid position, 30-object MTU\n";
}
"""
with tempfile.TemporaryDirectory(prefix="wowps-transient-codec-") as temporary:
    test = Path(temporary) / "codec.cpp"
    test.write_text(program, encoding="utf-8")
    binary = Path(temporary) / "codec"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O0", "-g0", str(test), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
