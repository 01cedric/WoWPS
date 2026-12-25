#!/usr/bin/env python3
"""Optional verified loose host objects; test mains, links and executions stay fresh.

Not a general compiler cache. Unsupported invocations are passed through unchanged.
The wrapper never detaches children from the release harness's owned process group.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
RUNTIME = frozenset(ROOT / p for p in (
    'src/game/local_gameplay.cpp', 'src/game/local_melee.cpp',
    'src/game/local_services.cpp', 'src/game/local_travel.cpp',
    'src/game/local_bots.cpp', 'src/game/local_world_catalog.cpp',
    'src/pipeline/dbc_loader.cpp', 'src/core/logger.cpp'))
FLAGS = frozenset(('-std=c++20', '-O0', '-O1', '-g', '-ffunction-sections',
    '-g1', '-D_DEFAULT_SOURCE', '-fdata-sections', '-pthread', '-fsanitize=address,undefined',
    '-fno-omit-frame-pointer', '-B/usr/lib/llvm-18/bin'))
# Exact host sanitizer link workaround. Keep these in the fresh link command;
# never include link-only libraries/options in preprocessing or object builds.
# Unknown options still bypass the cache without altering the invocation.
LINK_FLAGS = frozenset(('-Wl,--gc-sections', '-fno-sanitize-link-runtime',
    '-lasan', '-lubsan', '-fuse-ld=lld'))

class UnsupportedCompiler(ValueError):
    pass

def digest(data):
    return hashlib.sha256(data).hexdigest()

def compiler_debug_flags(flags, *, clang_verified, enabled=False):
    """Exact -g substitution only after verified clang admission."""
    return ['-gline-tables-only' if enabled and clang_verified and flag == '-g' else flag
            for flag in flags]

def compiler_environment(environment):
    # WSL's per-invocation Windows interop socket is not a clang compilation
    # input. Normalize only the recognized socket form, not arbitrary values,
    # unset/present state or any other environment key. Compiler preprocessing
    # and raw dependencies remain independently fingerprinted on every lookup.
    result=dict(environment)
    if sys.platform=='linux' and re.fullmatch(r'/run/WSL/[0-9]+_interop',result.get('WSL_INTEROP','')):
        result['WSL_INTEROP']='/run/WSL/<invocation>_interop'
    return result

def regular_bytes(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError('Not a regular non-symlink cache file: ' + str(path))
    return path.read_bytes()

def safe_directory(path, root):
    """Validate every component, not merely the final lexical prefix."""
    root = root.resolve(strict=True)
    path = Path(os.path.abspath(path))
    relative = path.relative_to(root)
    if not relative.parts:
        raise ValueError('Cache cannot be the workspace root')
    current = root
    for part in relative.parts:
        current /= part
        if current.is_symlink():
            raise ValueError('Symlink in cache path: ' + str(current))
        current.mkdir(exist_ok=True)
        if not current.is_dir():
            raise ValueError('Not a cache directory: ' + str(current))
    return path

def parse_command(args, root=None, runtime=None):
    root = ROOT if root is None else root
    runtime = RUNTIME if runtime is None else runtime
    flags, sources, output = [], [], None
    index = 0
    while index < len(args):
        arg = args[index]
        if arg == '-o' and output is None and index + 1 < len(args):
            output = args[index+1]; index += 2; continue
        if arg in FLAGS:
            flags.append(arg)
        elif arg.startswith('-I') and len(arg) > 2:
            if Path(arg[2:]).resolve() not in (root/'include',root/'extern',root/'extern/glm'):
                return None
            flags.append(arg)
        elif arg in LINK_FLAGS:
            pass
        elif arg.endswith('.cpp') and not arg.startswith('-'):
            source = Path(arg).resolve(strict=True)
            if source not in runtime and not source.is_relative_to(root/'tools/tests'):
                return None
            sources.append((arg,source))
        else:
            return None
        index += 1
    if (not output or not sources or len({p for _,p in sources}) != len(sources) or
        sum(p not in runtime for _,p in sources) != 1 or
        not any(p in runtime for _,p in sources) or '-std=c++20' not in flags or
        sum(f in ('-O0','-O1') for f in flags) != 1):
        return None
    return flags, sources

class ObjectCache:
    def __init__(self, compiler, flags, *, root=None, directory=None):
        root = ROOT if root is None else root
        self.root = root.resolve(strict=True)
        resolved = shutil.which(compiler)
        if not resolved:
            raise FileNotFoundError('Compiler not found: ' + compiler)
        # Preserve the invoked clang++ basename: resolving its symlink to
        # clang before linking loose .o files would omit the C++ runtime.
        self.compiler = str(Path(resolved).absolute())
        self.flags = list(flags)
        self.verified = {}
        self.directory = safe_directory(directory or root/'.runtime-host-object-cache',root)
        # Full executable bytes plus the invoked driver's identity and target.
        # Environment (except a recognized interop socket identity) and cwd
        # conservatively partition hidden driver inputs; never store raw values.
        version = subprocess.check_output([self.compiler,'--version']).decode(errors='replace')
        clang_verified = 'clang' in version.lower()
        gcc_verified = 'g++' in version.lower()
        if not clang_verified and not gcc_verified:
            raise UnsupportedCompiler('Only verified clang/GCC C++ drivers are cache-supported')
        self.flags = compiler_debug_flags(self.flags,clang_verified=clang_verified,
            enabled=os.environ.get('WOWPS_TEST_LINE_TABLES') == '1')
        loader = Path('/lib64/ld-linux-x86-64.so.2')
        if not loader.is_file():
            raise UnsupportedCompiler('Verified Linux x86-64 dependency loader unavailable')
        libraries = subprocess.run([str(loader),'--list',self.compiler],stdout=subprocess.PIPE,stderr=subprocess.PIPE,check=True)
        paths = set(re.findall(r'(?:=>\s*|^\s*)(/[^\s()]+)',libraries.stdout.decode(errors='replace'),re.M))
        dependencies = {str(Path(p).resolve(strict=True)):digest(Path(p).read_bytes()) for p in paths}
        dependencies[str(loader.resolve(strict=True))] = digest(loader.read_bytes())
        if gcc_verified:
            # GCC delegates preprocessing/codegen/assembly/linking to separate
            # executables. Fingerprint those and their dynamic dependencies too.
            for program in ('cc1plus', 'as', 'collect2', 'ld'):
                invoked = subprocess.check_output([self.compiler, '-print-prog-name='+program]).decode().strip()
                resolved_program = invoked if os.path.isabs(invoked) else shutil.which(invoked)
                if not resolved_program:
                    raise UnsupportedCompiler('Missing GCC helper: '+program)
                helper = Path(resolved_program).resolve(strict=True)
                dependencies[str(helper)] = digest(helper.read_bytes())
                linked = subprocess.run([str(loader),'--list',str(helper)],stdout=subprocess.PIPE,stderr=subprocess.PIPE,check=True)
                helper_paths = re.findall(r'(?:=>\s*|^\s*)(/[^\s()]+)',linked.stdout.decode(errors='replace'),re.M)
                for path in helper_paths:
                    library = Path(path).resolve(strict=True)
                    dependencies[str(library)] = digest(library.read_bytes())
        self.config = dict(schema=4, compiler=self.compiler,
            compiler_sha256=digest(Path(self.compiler).read_bytes()),
            driver_dependencies=dependencies, version=version,
            target=subprocess.check_output([self.compiler,'-dumpmachine']).decode(errors='replace'),
            flags=self.flags, cwd=str(Path.cwd()),
            environment_sha256=digest(json.dumps(compiler_environment(os.environ),sort_keys=True).encode()))

    def fingerprint(self, source):
        if digest(Path(self.compiler).read_bytes()) != self.config['compiler_sha256']:
            raise RuntimeError('Compiler changed during invocation; refusing publication')
        if any(digest(Path(p).read_bytes()) != sha for p,sha in self.config['driver_dependencies'].items()):
            raise RuntimeError('Compiler library changed; refusing publication')
        # Keep all line/pragma output and system headers, not -P or -MMD.
        with tempfile.TemporaryDirectory(prefix='wowps-host-dependencies-') as temp:
            dependency_file=Path(temp)/'input.d'
            preprocessed = subprocess.check_output([self.compiler,*self.flags,'-E','-MD',
                '-MF',str(dependency_file),'-MT','wowps_cache_input',str(source)])
            text=dependency_file.read_text().replace('\\\n','')
            if not text.startswith('wowps_cache_input:'):
                raise ValueError('Unexpected compiler dependency record')
            names=shlex.split(text.partition(':')[2].replace('$$','$'))
            dependencies={str(Path(name).resolve(strict=True)):digest(Path(name).read_bytes()) for name in names}
            if str(source) not in dependencies:
                raise ValueError('Source absent from compiler dependency record')
        metadata = dict(self.config, source=str(source), source_sha256=digest(source.read_bytes()),
                        preprocessed_sha256=digest(preprocessed),dependency_sha256=dependencies)
        return metadata, digest(json.dumps(metadata,sort_keys=True).encode())

    def object(self, source):
        metadata, key = self.fingerprint(source)
        entry = safe_directory(self.directory/key,self.root)
        obj, manifest = entry/'runtime.o', entry/'manifest.json'
        try:
            old = json.loads(regular_bytes(manifest))
            if old['inputs'] == metadata and old['object_sha256'] == digest(regular_bytes(obj)):
                self.verified[obj]=old['object_sha256']
                print('HOST_CACHE verified hit '+str(source.relative_to(self.root)),flush=True)
                return obj
        except (OSError,ValueError,KeyError,TypeError):
            pass
        # Do not overwrite symlink targets even when their manifest is invalid.
        if obj.is_symlink() or manifest.is_symlink():
            raise ValueError('Symlink cache entry refused')
        # Compile scratch files on the native host filesystem. Linking/mmap
        # directly against DrvFS cache objects is drastically more expensive.
        with tempfile.TemporaryDirectory(prefix='wowps-runtime-object-') as temp:
            staged = Path(temp)/'runtime.o'
            subprocess.run([self.compiler,*self.flags,'-c',str(source),'-o',str(staged)],check=True)
            after, after_key = self.fingerprint(source)
            if after != metadata or after_key != key:
                raise RuntimeError('Compile inputs changed; object not published: '+str(source))
            # A killed process can leave an object without a valid manifest;
            # next lookup always verifies both and their hash before a hit.
            sha=digest(regular_bytes(staged))
            with tempfile.TemporaryDirectory(prefix='publish-',dir=entry) as publishing:
                copied=Path(publishing)/'runtime.o'
                shutil.copyfile(staged,copied)
                if digest(regular_bytes(copied))!=sha:
                    raise RuntimeError('Object publication copy changed bytes')
                record=Path(publishing)/'manifest.json'
                record.write_text(json.dumps(dict(inputs=metadata,object_sha256=sha),sort_keys=True))
                os.replace(copied,obj)
                os.replace(record,manifest)
            self.verified[obj]=sha
        print('HOST_CACHE verified cold object '+str(source.relative_to(self.root)),flush=True)
        return obj

def compile_command(compiler, args, *, enabled=None):
    enabled = os.environ.get('WOWPS_TEST_OBJECT_CACHE') == '1' if enabled is None else enabled
    command = parse_command(args) if enabled and sys.platform == 'linux' else None
    if command is None:
        return subprocess.call([compiler,*args])
    import fcntl
    flags, sources = command
    try:
        cache = ObjectCache(compiler,flags)
    except UnsupportedCompiler:
        return subprocess.call([compiler,*args])
    # Use the same verified debug mode for runtime objects, fresh main and link.
    flags = cache.flags
    link_args = compiler_debug_flags(args,clang_verified=True,
        enabled='-gline-tables-only' in flags)
    lockpath = cache.directory/'compile.lock'
    if lockpath.is_symlink():
        raise ValueError('Symlink cache lock refused')
    with lockpath.open('a+b') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        with tempfile.TemporaryDirectory(prefix='wowps-fresh-suite-') as temp:
            replacements = {}
            for index,(argument,source) in enumerate(sources):
                if source in RUNTIME:
                    stored = cache.object(source)
                    obj = Path(temp)/('runtime-'+str(index)+'.o')
                    shutil.copyfile(stored,obj)
                    if digest(regular_bytes(obj))!=cache.verified[stored]:
                        raise RuntimeError('Verified runtime link copy changed bytes')
                else:
                    obj = Path(temp)/('main-'+str(index)+'.o')
                    subprocess.run([cache.compiler,*flags,'-c',str(source),'-o',str(obj)],check=True)
                    print('HOST_CACHE fresh test main '+str(source.relative_to(ROOT)),flush=True)
                replacements[argument] = str(obj)
            return subprocess.call([cache.compiler,*[replacements.get(a,a) for a in link_args]])

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler',required=True)
    parser.add_argument('args',nargs=argparse.REMAINDER)
    options = parser.parse_args()
    args = options.args[1:] if options.args[:1] == ['--'] else options.args
    try:
        return compile_command(options.compiler,args)
    except subprocess.CalledProcessError as error:
        return error.returncode
    except (OSError,ValueError,RuntimeError) as error:
        print('HOST_CACHE ERROR: '+str(error),file=sys.stderr,flush=True)
        return 2

if __name__ == '__main__':
    raise SystemExit(main())
