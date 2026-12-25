"""Actual GCC cache admission and fresh-main/link checks; not gameplay proof."""
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

spec=importlib.util.spec_from_file_location('gcc_cache',Path(__file__).with_name('runtime_object_cache.py'))
cache=importlib.util.module_from_spec(spec);spec.loader.exec_module(cache)

@unittest.skipUnless(os.name=='posix' and shutil.which('g++'),'Requires GCC Linux host')
class GccCacheTests(unittest.TestCase):
    def test_real_gcc_helpers_g1_hits_and_fresh_main(self):
        with tempfile.TemporaryDirectory() as scratch:
            root=Path(scratch);(root/'include').mkdir();(root/'tools/tests').mkdir(parents=True)
            source=root/'runtime.cpp';source.write_text('int value(){return 7;}\n')
            main=root/'tools/tests/main.cpp';main.write_text('int value();int main(){return value()!=7;}\n')
            output=root/'test';flags=['-std=c++20','-O0','-g','-g1','-D_DEFAULT_SOURCE',
                '-ffunction-sections','-fdata-sections','-fsanitize=address,undefined',
                '-fno-omit-frame-pointer','-pthread','-I'+str(root/'include')]
            with patch.dict(os.environ,{'WOWPS_TEST_LINE_TABLES':'1'}):
                objcache=cache.ObjectCache('g++',flags,root=root)
                self.assertEqual(objcache.flags,flags)
                self.assertGreaterEqual(len(objcache.config['driver_dependencies']),4)
                obj=objcache.object(source);stamp=obj.stat().st_mtime_ns
                self.assertEqual(objcache.object(source),obj);self.assertEqual(obj.stat().st_mtime_ns,stamp)
                commands=[];original=cache.subprocess.run
                def recorded(command,**kwargs):
                    commands.append(command);return original(command,**kwargs)
                with patch.object(cache,'ROOT',root),patch.object(cache,'RUNTIME',frozenset((source,))):
                    with patch.object(cache.subprocess,'run',side_effect=recorded):
                        args=[*flags,str(main),str(source),'-Wl,--gc-sections','-o',str(output)]
                        self.assertEqual(cache.compile_command('g++',args,enabled=True),0)
                        self.assertEqual(subprocess.call([str(output)]),0)
                        main.write_text('int value();int main(){return value()==7?9:1;}\n')
                        self.assertEqual(cache.compile_command('g++',args,enabled=True),0)
                        self.assertEqual(subprocess.call([str(output)]),9)
                self.assertEqual(sum('-c' in cmd and str(main) in cmd for cmd in commands),2)
                self.assertFalse(any('-gline-tables-only' in cmd for cmd in commands))
                source.write_text('int value(){return 8;}\n')
                self.assertNotEqual(objcache.object(source),obj)

if __name__=='__main__':unittest.main()
