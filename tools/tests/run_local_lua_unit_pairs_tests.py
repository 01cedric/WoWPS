#!/usr/bin/env python3
"""Execute actual Lua pair bodies with an authority-view shim, not a live Lua VM."""
import os,re,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[2]
source=(root/'src/addons/lua_unit_api.cpp').read_text()
bodies=[]
for name,kind in [('unitPairRelation','game::LocalPvpRelation'),('lua_UnitCanAttack','int'),
                  ('lua_UnitCanCooperate','int'),('lua_UnitCanAssist','int')]:
    found=list(re.finditer(r'^static '+re.escape(kind)+' '+name+r'\(lua_State\* L\) \{[\s\S]*?^\}',source,re.M))
    assert len(found)==1,('missing/ambiguous actual producer',name)
    bodies.append(found[0].group(0))
with tempfile.TemporaryDirectory(prefix='wowps-lua-unit-pairs-') as directory:
    temp=Path(directory);exe=temp/'pairs'
    (temp/'actual_pair_producers.inc').write_text('\n\n'.join(bodies))
    flags=['-fsanitize=address,undefined','-fno-omit-frame-pointer'] if os.getenv('SANITIZE','0')=='1' else []
    subprocess.run([os.getenv('CXX','c++'),'-std=c++20','-O0','-g',*flags,
                    '-I'+str(root/'include'),'-I'+str(temp),str(root/'tools/tests/local_lua_unit_pairs_test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
