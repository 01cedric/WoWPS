#!/usr/bin/env python3
"""Split a source ZIP into ordered .pack files and a self-contained combine.bat."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import tempfile
import zipfile

# No generated path is interpolated into the command. The last line of the
# batch file is a JSON manifest, read as data, never executed.
COMMAND = """& {
 $ErrorActionPreference='Stop';
 $temp=$null;
 try {
    $root=[IO.Path]::GetDirectoryName($env:WOWPS_COMBINE);
    $m=[IO.File]::ReadAllLines($env:WOWPS_COMBINE)[-1] | ConvertFrom-Json;
    if ($m.zip -notmatch '^[A-Za-z0-9][A-Za-z0-9_.-]*[.]zip$') { throw 'Invalid output filename' };
    $dest=[IO.Path]::Combine($root,$m.zip);
    if ([IO.File]::Exists($dest)) {throw ('Already exists. No file changed. '+$dest)};
    $work=$dest+'.'+[Guid]::NewGuid().ToString('N')+'.partial';
    $out=[IO.File]::Open($work,'CreateNew','Write','None');
    $temp=$work;
    try {
       $i=0;
       foreach ($part in $m.parts) {
          $i++;
          $name=([IO.Path]::GetFileNameWithoutExtension($m.zip))+'.'+$i.ToString('D3')+'.pack';
          $path=[IO.Path]::Combine($root,$name);
          Write-Host ('Checking '+$name);
          if (![IO.File]::Exists($path)) {throw ('Missing part '+$name)};
          $src=[IO.File]::Open($path,'Open','Read','Read');
          try {
              if ($src.Length -ne $part.size) {throw ('Wrong size '+$name)};
              if ((Get-FileHash -InputStream $src -Algorithm SHA256).Hash -ne $part.hash) {throw ('Corrupt part '+$name)};
              $src.Position=0;
              $src.CopyTo($out);
          } finally { $src.Dispose() };
       };
       if (!$i -or $out.Length -ne $m.size) {throw 'Incomplete archive'};
    } finally { $out.Dispose() };
    if ((Get-FileHash -LiteralPath $temp -Algorithm SHA256).Hash -ne $m.hash) {throw 'Archive checksum mismatch'};
    [IO.File]::Move($temp,$dest);
    $temp=$null;
    Write-Host ('Verified '+$dest);
    exit 0;
 } catch {
    if ($temp) { [IO.File]::Delete($temp) };
    [Console]::Error.WriteLine($_.Exception.Message);
    exit 1;
 }
}"""
COMMAND = ' '.join(COMMAND.split())


def split(source, target, part_bytes=32*1024*1024):
    source, target = Path(source), Path(target)
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_.-]*\.zip', source.name):
        raise ValueError('Use a simple source ZIP filename')
    if not 1 <= part_bytes <= 2**31:
        raise ValueError('Invalid part size')
    if target.exists():
        raise FileExistsError(target)
    with zipfile.ZipFile(source) as archive:
        if archive.testzip() is not None:
            raise ValueError('ZIP failed its CRC check')
    target.parent.mkdir(parents=True,exist_ok=True)
    whole = hashlib.sha256()
    parts = []
    size = 0
    with tempfile.TemporaryDirectory(dir=target.parent) as staging, source.open('rb') as data:
        bundle = Path(staging)/'parts'
        bundle.mkdir()
        while block := data.read(min(1024*1024,part_bytes)):
            digest = hashlib.sha256()
            written = 0
            name = f'{source.stem}.{len(parts)+1:03d}.pack'
            with (bundle/name).open('xb') as output:
                while block:
                    output.write(block)
                    whole.update(block)
                    digest.update(block)
                    written += len(block)
                    if written == part_bytes:
                        break
                    block = data.read(min(1024*1024,part_bytes-written))
            size += written
            parts.append(dict(size=written,hash=digest.hexdigest()))
        manifest = dict(zip=source.name,hash=whole.hexdigest(),size=size,parts=parts)
        batch = ['@echo off','setlocal DisableDelayedExpansion','set "WOWPS_COMBINE=%~f0"',
                 'powershell.exe -NoLogo -NoProfile -NonInteractive -Command "'+COMMAND+'"',
                 'set "RESULT=%ERRORLEVEL%"','if not defined WOWPS_UNATTENDED pause',
                 'exit /b %RESULT%',json.dumps(manifest,separators=(',',':'))]
        if '"' in COMMAND or '%' in COMMAND or len(batch[3]) >= 8000:
            raise ValueError('Batch command is not safe to encode')
        (bundle/'combine.bat').write_bytes(('\r\n'.join(batch)+'\r\n').encode('ascii'))
        bundle.rename(target)
    return manifest


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('target',type=Path,help='New directory for the parts and combine.bat')
    parser.add_argument('--mib',type=int,default=32)
    args=parser.parse_args()
    result=split(args.source,args.target,args.mib*1024**2)
    print(f"{len(result['parts'])} parts, {result['size']} bytes, SHA-256 {result['hash']}")
