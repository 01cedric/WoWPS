"""Read-only CodeView/PDB identity check. Does not run an EXE or export symbols."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

def read_metadata(tool, args, path):
    command = shutil.which(tool)
    if not command:
        raise ValueError(f"Install LLVM tools and add {tool} to PATH")
    path = path.resolve(strict=True)
    if not path.is_file():
        raise ValueError("Expected a regular file")
    result = subprocess.run([command, *args, str(path)], stdin=subprocess.DEVNULL,
                            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                            timeout=45, check=False)
    if result.returncode:
        raise ValueError(f"{tool} could not read the supplied file")
    return result.stdout.decode("utf-8",errors="replace")

def build_id(text, prefix):
    guid = re.findall(r"^\s*"+prefix+r"GUID: \{([0-9a-fA-F-]{36})\}\s*$", text, re.M)
    age = re.findall(r"^\s*"+prefix+r"Age: ([0-9]+)\s*$", text, re.M)
    if len(guid)!=1 or len(age)!=1:
        raise ValueError("Missing or ambiguous CodeView build identity")
    return dict(guid=guid[0].upper(), age=int(age[0]))

def examine(exe=None,pdb=None):
    report={}
    if exe:
        header=read_metadata("llvm-readobj",["--coff-debug-directory"],exe)
        report["executable"]=build_id(header,"PDB")
    if pdb:
        summary=read_metadata("llvm-pdbutil",["dump","-summary"],pdb)
        report["symbols"]=build_id(summary,"")
        report["streams"]={key:value=="true" for key,value in
            re.findall(r"^\s*Has (Debug Info|Types|Publics|Globals): (true|false)\s*$",summary,re.M)}
    report["match"]=(report["executable"]==report["symbols"]) if exe and pdb else None
    return report

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe",type=Path)
    parser.add_argument("--pdb",type=Path)
    args=parser.parse_args()
    if not (args.exe or args.pdb):
        parser.error("Pass --pdb, --exe, or both")
    try:
        report=examine(args.exe,args.pdb)
    except (OSError,subprocess.SubprocessError,ValueError) as exc:
        print(f"Unable to compare build identities. {exc}",file=sys.stderr)
        return 2
    print(json.dumps(report,indent=2))
    return 1 if report["match"] is False else 0

if __name__=="__main__":
    sys.exit(main())
