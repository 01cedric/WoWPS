"""Real tiny compiler/objects plus strict cache-state regressions; no gameplay claims."""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

spec=importlib.util.spec_from_file_location('host_cache',Path(__file__).with_name('runtime_object_cache.py'))
cache=importlib.util.module_from_spec(spec);spec.loader.exec_module(cache)

class DebugFlagTests(unittest.TestCase):
    def test_exact_debug_flag_and_verified_clang_only(self):
        flags=['-std=c++20','-O1','-g','-g3','-ggdb','-fsanitize=address,undefined','-fno-omit-frame-pointer']
        self.assertEqual(cache.compiler_debug_flags(flags,clang_verified=True),flags)
        self.assertEqual(cache.compiler_debug_flags(flags,clang_verified=False,enabled=True),flags)
        wanted=list(flags);wanted[2]='-gline-tables-only'
        self.assertEqual(cache.compiler_debug_flags(flags,clang_verified=True,enabled=True),wanted)
        self.assertEqual(flags[2],'-g','caller inputs remain unchanged')

    def test_unsupported_invocations_pass_through_without_debug_rewrite(self):
        args=['-std=c++20','-O0','-g','-Wall','input.cpp','-o','output']
        with patch.dict(os.environ,{'WOWPS_TEST_LINE_TABLES':'1'}):
            with patch.object(cache,'parse_command',return_value=None),patch.object(cache.subprocess,'call',return_value=0) as call:
                self.assertEqual(cache.compile_command('g++',args,enabled=True),0)
                call.assert_called_once_with(['g++',*args])

@unittest.skipUnless(os.name=='posix' and shutil.which('clang++-18'),'Linux clang host cache')
class CacheTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);(self.root/'include').mkdir();(self.root/'tools/tests').mkdir(parents=True)
        self.header=self.root/'include/value.hpp';self.header.write_text('#define VALUE 7\n')
        self.source=self.root/'runtime.cpp';self.source.write_text('#include "value.hpp"\nint value(){return VALUE;}\n')
        self.main=self.root/'tools/tests/main.cpp';self.main.write_text('int value(); int main(){return value()!=7;}\n')
        self.flags=['-std=c++20','-O0','-g','-I'+str(self.root/'include'),'-pthread']
        self.compiler=shutil.which('clang++-18')

    def object_cache(self,flags=None,compiler=None):
        return cache.ObjectCache(compiler or self.compiler,flags or self.flags,root=self.root)

    def test_line_tables_real_driver_cache_main_link_and_secret_partition(self):
        output=self.root/'line-tables-test'
        args=[*self.flags,str(self.main),str(self.source),'-o',str(output)]
        full=self.object_cache().fingerprint(self.source)[1]
        commands=[];original_run=cache.subprocess.run;original_call=cache.subprocess.call
        def run(command,**kwargs):
            if '-c' in command:commands.append(command)
            return original_run(command,**kwargs)
        def call(command,**kwargs):
            commands.append(command);return original_call(command,**kwargs)
        with patch.dict(os.environ,{'WOWPS_TEST_LINE_TABLES':'1','WOWPS_TEST_SECRET':'private-line-table-value'}):
            lean=self.object_cache();self.assertIn('-gline-tables-only',lean.flags);self.assertNotIn('-g',lean.flags)
            metadata,key=lean.fingerprint(self.source)
            self.assertNotEqual(key,full);self.assertNotIn('private-line-table-value',json.dumps(metadata))
            with patch.object(cache,'ROOT',self.root),patch.object(cache,'RUNTIME',frozenset((self.source,))):
                with patch.object(cache.subprocess,'run',side_effect=run),patch.object(cache.subprocess,'call',side_effect=call):
                    self.assertEqual(cache.compile_command(self.compiler,args,enabled=True),0)
            self.assertEqual(original_call([str(output)]),0)
        self.assertEqual(len([c for c in commands if '-c' in c]),2,'runtime and fresh main compiled')
        self.assertEqual(len([c for c in commands if '-c' not in c]),1,'fresh link ran')
        for command in commands:
            self.assertIn('-gline-tables-only',command);self.assertNotIn('-g',command)
        if shutil.which('g++'):
            with patch.dict(os.environ,{'WOWPS_TEST_LINE_TABLES':'1'}),patch.object(cache,'ROOT',self.root),patch.object(cache,'RUNTIME',frozenset((self.source,))):
                with patch.object(cache.subprocess,'call',wraps=original_call) as fallback:
                    self.assertEqual(cache.compile_command('g++',args,enabled=True),0)
                self.assertIn('-g',fallback.call_args.args[0]);self.assertNotIn('-gline-tables-only',fallback.call_args.args[0])
        self.assertEqual(self.flags[2],'-g')

    def test_sanitizer_link_workaround_keeps_fresh_main_and_link(self):
        output=self.root/'sanitizer-test'
        flags=[*self.flags,'-g1','-fsanitize=address,undefined','-fno-omit-frame-pointer','-B/usr/lib/llvm-18/bin']
        linking=['-fno-sanitize-link-runtime','-lasan','-lubsan','-fuse-ld=lld','-Wl,--gc-sections']
        args=[*flags,*linking,str(self.main),str(self.source),'-o',str(output)]
        commands=[];original_run=cache.subprocess.run;original_call=cache.subprocess.call
        def run(command,**kwargs):
            if '-c' in command:commands.append(command)
            return original_run(command,**kwargs)
        def call(command,**kwargs):
            commands.append(command);return original_call(command,**kwargs)
        with patch.object(cache,'ROOT',self.root),patch.object(cache,'RUNTIME',frozenset((self.source,))):
            parsed=cache.parse_command(args);self.assertIsNotNone(parsed)
            self.assertIn('-B/usr/lib/llvm-18/bin',parsed[0])
            self.assertFalse(set(linking)&set(parsed[0]))
            with patch.object(cache.subprocess,'run',side_effect=run),patch.object(cache.subprocess,'call',side_effect=call):
                self.assertEqual(cache.compile_command(self.compiler,args,enabled=True),0)
                self.assertEqual(cache.compile_command(self.compiler,args,enabled=True),0)
        self.assertEqual(original_call([str(output)],env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'}),0)
        compilations=[command for command in commands if '-c' in command]
        links=[command for command in commands if '-c' not in command]
        self.assertEqual(len(compilations),3,'one runtime object and two fresh mains')
        self.assertEqual(len(links),2,'both links are fresh')
        for command in compilations:self.assertFalse(set(linking)&set(command))
        for command in links:self.assertTrue(set(linking)<=set(command))
        with patch.object(cache,'ROOT',self.root),patch.object(cache,'RUNTIME',frozenset((self.source,))):
            self.assertIsNone(cache.parse_command([*args,'-fuse-ld=unknown']))

    def test_hit_source_header_flags_and_environment(self):
        c=self.object_cache();first=c.object(self.source);before=first.stat().st_mtime_ns
        self.assertEqual(c.object(self.source),first);self.assertEqual(first.stat().st_mtime_ns,before)
        self.source.write_text(self.source.read_text()+'// source change\n')
        self.assertNotEqual(c.object(self.source),first)
        self.header.write_text('#define VALUE 8\n');header=c.object(self.source)
        self.assertNotEqual(header,first)
        self.assertNotEqual(self.object_cache([*self.flags,'-fno-omit-frame-pointer']).object(self.source),header)
        with patch.dict(os.environ,{'WOWPS_CACHE_TEST_ENV':'changed'}):
            self.assertNotEqual(self.object_cache().object(self.source),header)

    def test_corrupt_object_and_manifest_recompile(self):
        c=self.object_cache();obj=c.object(self.source)
        def valid_rebuild():
            rebuilt=c.object(self.source);self.assertTrue(rebuilt.read_bytes().startswith(b'\x7fELF'))
            record=json.loads((rebuilt.parent/'manifest.json').read_text())
            self.assertEqual(record['object_sha256'],cache.digest(rebuilt.read_bytes()))
            executable=self.root/'rebuilt-test'
            subprocess.run([self.compiler,str(self.main),str(rebuilt),'-o',str(executable)],check=True)
            self.assertEqual(subprocess.call([str(executable)]),0)
        # -g records the randomized staged object path, so cold objects need
        # not be byte-identical. Verify the rebuilt hash AND actual behavior.
        obj.write_bytes(b'broken');valid_rebuild()
        (obj.parent/'manifest.json').write_text('{broken')
        valid_rebuild()

    def test_known_wsl_socket_identity_only_is_normalized(self):
        with patch.dict(os.environ,{'WSL_INTEROP':'/run/WSL/123_interop'}):
            first=self.object_cache().object(self.source)
        with patch.dict(os.environ,{'WSL_INTEROP':'/run/WSL/987_interop'}):
            self.assertEqual(self.object_cache().object(self.source),first)
        for value in ('/custom/123_interop','/run/WSL/not-a-pid_interop',''):
            with patch.dict(os.environ,{'WSL_INTEROP':value}):
                self.assertNotEqual(self.object_cache().fingerprint(self.source)[1],first.parent.name)
        environment=dict(os.environ);environment.pop('WSL_INTEROP',None)
        with patch.dict(os.environ,environment,clear=True):
            self.assertNotEqual(self.object_cache().fingerprint(self.source)[1],first.parent.name)
        with patch.dict(os.environ,{'WSL_INTEROP':'/run/WSL/987_interop','WOWPS_CACHE_TEST_ENV':'different'}):
            self.assertNotEqual(self.object_cache().fingerprint(self.source)[1],first.parent.name)

    def child_command(self,output,compiler=None):
        code='''import importlib.util,sys
from pathlib import Path
spec=importlib.util.spec_from_file_location('cache',sys.argv[1])
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
r=Path(sys.argv[2]);m.ROOT=r;m.RUNTIME=frozenset((r/'runtime.cpp',))
args=['-std=c++20','-O0','-g','-I'+str(r/'include'),'-pthread',str(r/'runtime.cpp'),str(r/'tools/tests/main.cpp'),'-o',sys.argv[4]]
raise SystemExit(m.compile_command(sys.argv[3],args,enabled=True))
'''
        return [sys.executable,'-c',code,str(Path(cache.__file__)),str(self.root),compiler or self.compiler,str(output)]

    def test_concurrent_requests_serialize_one_cold_producer_and_fresh_mains(self):
        outputs=[self.root/('concurrent-'+str(i)) for i in range(2)]
        processes=[subprocess.Popen(self.child_command(p),stdout=subprocess.PIPE,stderr=subprocess.STDOUT) for p in outputs]
        texts=[]
        try:
            for process in processes:
                data,_=process.communicate(timeout=30);texts.append(data.decode())
                self.assertEqual(process.returncode,0,texts[-1])
        finally:
            for process in processes:
                if process.poll() is None:process.kill();process.wait()
        self.assertEqual(sum(t.count('verified cold object') for t in texts),1)
        self.assertEqual(sum(t.count('verified hit') for t in texts),1)
        self.assertEqual(sum(t.count('fresh test main') for t in texts),2)
        for output in outputs:self.assertEqual(subprocess.call([str(output)]),0)

    def test_owned_timeout_leaves_no_published_object_or_escaped_child(self):
        from release_process_runner import run_suite
        driver=self.root/'fake-clang'
        driver_script=self.root/'fake-clang-script.py'
        driver_script.write_text('''#!/usr/bin/env python3
import os,pathlib,signal,subprocess,sys,time
root=pathlib.Path(__file__).parent
if '--version' in sys.argv:print('fixture clang');raise SystemExit(0)
if '-dumpmachine' in sys.argv:print('fixture-linux');raise SystemExit(0)
if '-E' in sys.argv:
    pathlib.Path(sys.argv[sys.argv.index('-MF')+1]).write_text('wowps_cache_input: '+sys.argv[-1]+'\\n')
    sys.stdout.buffer.write(pathlib.Path(sys.argv[-1]).read_bytes());raise SystemExit(0)
if '-c' in sys.argv:
    child="import pathlib,signal,sys,time;signal.signal(signal.SIGTERM,signal.SIG_IGN);p=pathlib.Path(sys.argv[1]);(p/'ready').write_text('ready');time.sleep(3);(p/'escaped').write_text('BAD')"
    subprocess.Popen([sys.executable,'-c',child,str(root)])
    time.sleep(30)
raise SystemExit(3)
''')
        # Real ELF launcher: dependency admission must succeed before the
        # deliberate compiler-child timeout is reached. A script is not ELF.
        launcher=self.root/'fake-clang-launcher.cpp'
        launcher.write_text('#include <unistd.h>\n#include <vector>\nint main(int argc,char** argv){'
            'std::vector<char*> args{const_cast<char*>('+json.dumps(sys.executable)+'),'
            'const_cast<char*>('+json.dumps(str(driver_script))+')};'
            'for(int i=1;i<argc;++i)args.push_back(argv[i]);args.push_back(nullptr);'
            'execv(args[0],args.data());return 127;}\n')
        subprocess.run([self.compiler,'-std=c++20',str(launcher),'-o',str(driver)],check=True)
        with tempfile.TemporaryFile(mode='w+') as log:
            with self.assertRaises(subprocess.TimeoutExpired):
                run_suite(self.child_command(self.root/'never-linked',str(driver)),cwd=self.root,
                    env=dict(os.environ),stdout=log,stderr=subprocess.STDOUT,timeout=1.5)
        self.assertTrue((self.root/'ready').exists(),'real compiler child started')
        import time
        time.sleep(2)
        self.assertFalse((self.root/'escaped').exists(),'owned TERM-ignoring child was killed')
        self.assertFalse(list((self.root/'.runtime-host-object-cache').glob('*/manifest.json')))

    def test_failed_interrupted_or_changed_compile_never_publishes(self):
        for error in (subprocess.CalledProcessError(3,['compiler']),KeyboardInterrupt()):
            c=self.object_cache()
            original=cache.subprocess.run
            def fail(command,**kwargs):
                if '-c' in command:raise error
                return original(command,**kwargs)
            with patch.object(cache.subprocess,'run',side_effect=fail):
                with self.assertRaises(type(error)):c.object(self.source)
            self.assertFalse(list(c.directory.glob('*/manifest.json')))
        c=self.object_cache();original=cache.subprocess.run
        def change(command,**kwargs):
            result=original(command,**kwargs)
            if '-c' in command:self.header.write_text('#define VALUE 9\n')
            return result
        with patch.object(cache.subprocess,'run',side_effect=change):
            with self.assertRaisesRegex(RuntimeError,'inputs changed'):c.object(self.source)
        self.assertFalse(list(c.directory.glob('*/manifest.json')))

    def test_compiler_identity_and_change_during_invocation(self):
        # A real clang symlink at a different invoked path resolves to the same
        # executable. A changed compiler byte hash is never silently ignored.
        c=self.object_cache();c.config['compiler_sha256']='not-the-current-driver'
        with self.assertRaisesRegex(RuntimeError,'Compiler changed'):c.object(self.source)
        with patch.object(cache.subprocess,'check_output',return_value=b'gcc fixture'):
            with self.assertRaises(cache.UnsupportedCompiler):self.object_cache()

    def test_path_boundaries_and_symlinks(self):
        with self.assertRaises(ValueError):cache.safe_directory(self.root,self.root)
        with self.assertRaises(ValueError):cache.safe_directory(self.root.parent/'escape-cache',self.root)
        (self.root/'linked-cache').symlink_to(self.root/'include',target_is_directory=True)
        with self.assertRaises(ValueError):cache.safe_directory(self.root/'linked-cache'/'nested',self.root)
        c=self.object_cache();obj=c.object(self.source);obj.unlink();obj.symlink_to(self.header)
        with self.assertRaisesRegex(ValueError,'Symlink'):c.object(self.source)

    def test_fresh_main_link_execution_and_cold_fallback(self):
        self.main.write_text('#include <iostream>\nint value(); int main(){std::cout<<value(); return value()!=7;}\n')
        output=self.root/'test-executable'
        args=[*self.flags,str(self.main),str(self.source),'-o',str(output)]
        with patch.object(cache,'ROOT',self.root),patch.object(cache,'RUNTIME',frozenset((self.source,))):
            with contextlib.redirect_stdout(io.StringIO()) as log:
                self.assertEqual(cache.compile_command(self.compiler,args,enabled=True),0)
                self.assertEqual(subprocess.call([str(output)]),0)
                self.assertEqual(cache.compile_command(self.compiler,args,enabled=True),0)
            self.assertEqual(log.getvalue().count('fresh test main'),2)
            self.assertEqual(log.getvalue().count('verified hit'),1)
            self.main.write_text('int value(); int main(){return value()!=99;}\n')
            self.assertEqual(cache.compile_command(self.compiler,args,enabled=True),0)
            self.assertEqual(subprocess.call([str(output)]),1)
            self.assertEqual(cache.compile_command(self.compiler,args,enabled=False),0)
            self.assertEqual(subprocess.call([str(output)]),1)
            # Unsupported valid commands go unchanged to the actual compiler.
            self.assertIsNone(cache.parse_command([*args,'-Wall']))
            self.assertEqual(cache.compile_command(self.compiler,[*args,'-Wall'],enabled=True),0)
            self.assertEqual(subprocess.call([str(output)]),1)

    def test_optimization_sanitizer_target_and_secret_environment_partition(self):
        base,key=self.object_cache().fingerprint(self.source)
        for flags in ([f.replace('-O0','-O1') for f in self.flags],
                      [*self.flags,'-fsanitize=address,undefined','-fno-omit-frame-pointer']):
            self.assertNotEqual(self.object_cache(flags).fingerprint(self.source)[1],key)
        with patch.dict(os.environ,{'WOWPS_TEST_SECRET':'must-not-be-in-manifest'}):
            private=self.object_cache().fingerprint(self.source)
            self.assertNotEqual(private[1],key)
            self.assertNotIn('must-not-be-in-manifest',json.dumps(private[0]))
        c=self.object_cache();c.config['target']='different-compiler-target'
        self.assertNotEqual(c.fingerprint(self.source)[1],key)

    def test_raw_header_comment_and_space_path_dependencies(self):
        self.header.write_text('#define VALUE 7 // first comment\n')
        c=self.object_cache();before,key=c.fingerprint(self.source)
        self.header.write_text('#define VALUE 7 // other comment\n')
        after,newkey=c.fingerprint(self.source)
        self.assertEqual(before['preprocessed_sha256'],after['preprocessed_sha256'])
        self.assertNotEqual(before['dependency_sha256'][str(self.header)],after['dependency_sha256'][str(self.header)])
        self.assertNotEqual(newkey,key,'raw header changes invalidate even identical preprocessing')
        spaced=self.root/'include/header with spaces.hpp';spaced.write_text('#define OTHER_VALUE 3\n')
        self.source.write_text('#include "header with spaces.hpp"\nint value(){return OTHER_VALUE;}\n')
        self.assertIn(str(spaced),c.fingerprint(self.source)[0]['dependency_sha256'])

if __name__=='__main__':unittest.main()
