"""Run the exact inline PowerShell command from the generated batch file."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'release'))
from split_source import split


def main():
    with tempfile.TemporaryDirectory(prefix="parts ! & [test] ") as tmp:
        root = Path(tmp)
        if len(sys.argv)>1:
            source = Path(sys.argv[1]).resolve()
            chunk = 32*1024*1024
        else:
            source = root/'Fixture.zip'
            with zipfile.ZipFile(source,'w') as archive:
                archive.writestr('test.bin', bytes(range(256))*47)
            chunk = 5000
        target = root/'Test & data'
        result = split(source, target, chunk)
        files = sorted(target.glob('*.pack'))
        assert len(files)==len(result['parts']) and len(files)>=2
        bat = target/'combine.bat'
        dest = target/source.name
        assert bat.read_bytes().count(b'\r\n')==8
        command = bat.read_text(encoding='ascii').splitlines()[3].split('-Command "',1)[1][:-1]
        env=dict(os.environ,WOWPS_COMBINE=str(bat),WOWPS_UNATTENDED='1',POWERSHELL_TELEMETRY_OPTOUT='1')
        def attempt(code,message):
            if os.name=='nt':
                argv=['cmd.exe','/d','/c','combine.bat']
            else:
                argv=[shutil.which('pwsh') or 'pwsh','-NoProfile','-NonInteractive','-Command',command]
            proc=subprocess.run(argv,cwd=target,env=env,capture_output=True,text=True,timeout=90)
            assert proc.returncode==code and message in proc.stdout+proc.stderr,(proc.stdout,proc.stderr)
            assert not list(target.glob('*.partial'))
            if code and not message.startswith('Already'): assert not dest.exists()
        second=files[1]
        hidden=second.with_suffix('.saved')
        second.rename(hidden)
        attempt(1,'Missing part')
        second.write_bytes(b'x')
        attempt(1,'Wrong size')
        shutil.copyfile(hidden,second)
        with second.open('r+b') as f:
            changed=bytes([f.read(1)[0]^1])
            f.seek(0)
            f.write(changed)
        attempt(1,'Corrupt part')
        second.unlink()
        hidden.rename(second)
        original=bat.read_bytes()
        bat.write_bytes(original.replace(result['hash'].encode(),b'0'*64,1))
        attempt(1,'Archive checksum mismatch')
        bat.write_bytes(original)
        attempt(0,'Verified')
        attempt(1,'Already exists')
        with dest.open('rb') as output:
            assert hashlib.file_digest(output,'sha256').hexdigest()==result['hash']
        with zipfile.ZipFile(dest) as restored: assert not restored.testzip()
        print('PASS',os.name,len(files),'parts',result['size'],'bytes, missing, truncated, altered, wrong final hash, successful restore, existing file protected, ZIP CRC and hash')


if __name__=='__main__':
    main()
