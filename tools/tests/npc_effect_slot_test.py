"""Compare the NPC importer's effect-slot policy with the authored generator input."""
import ast, os, subprocess, tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[2]
module=ast.parse((root/'tools/local_realm/generate_npc_spell_profiles.py').read_text())
expected=next(ast.literal_eval(node.value) for node in module.body if isinstance(node,ast.Assign)
              and any(getattr(target,'id',None)=='R7_INERT_EFFECTS' for target in node.targets))
with tempfile.TemporaryDirectory() as folder:
    path=Path(folder)
    src=path/'check.cpp'
    src.write_text('''#include "game/local_npc_effect_slots.hpp"
#include <cstdio>
int main() {
    for(unsigned id=0;id<100000;++id) for(unsigned k=0;k<4;++k)
        if(wowee::game::localNpcSceneSlot(id,k)) std::printf("%u %u\\n",id,k);
}
''')
    subprocess.run([os.getenv('CXX','c++'),'-std=c++20','-I'+str(root/'include'),str(src),'-o',str(path/'check')],check=True)
    actual={tuple(map(int,line.split())) for line in subprocess.check_output([str(path/'check')],text=True).splitlines()}
    assert expected==actual,(actual-expected,expected-actual)
    print('PASS generator and runtime agree on',len(actual),'NPC scene slots. No whole spell exemption.')
