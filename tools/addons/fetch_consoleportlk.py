#!/usr/bin/env python3
"""Fetch ConsolePortLK at a pinned commit and install it as bundled addons.

ConsolePortLK (https://github.com/leoaviana/ConsolePortLK, The Artistic License
2.0, (c) Sebastian Lindfors, Leandro Araujo Viana) is about 55 MB of textures
and Lua, so it is not vendored: this script fetches exactly one commit, checks
that git's own content hashes match the pinned commit and tree, and copies the
modules into addons/ - where CMake's copy_bundled_addons stages them beside the
PC build and tools/ps4/package.sh into the PS4 .pkg, exactly like
addons/WoweeAllBags. Nothing from the download is executed here; the addon's
Lua only ever runs inside the game client's Lua sandbox.

Installed: ConsolePort, ConsolePortBar, ConsolePortHelp (load on demand),
ConsolePortKeyboard (ships "DefaultState: disabled"), ConsolePortLoader,
ConsolePortUI_Loot, ConsolePortUI_Menu. Not installed: ConsolePortAdvanced,
which bundles LibCompress under the GPLv2.

The license texts stay with the code: the repository's LICENSE.md is placed in
every installed module (ConsolePort's own LICENSE.md is kept as shipped), the
BSD-3-clause notices at the top of ConsolePortBar/Libs/ActionButton.lua and
ButtonGlow.lua (nevcairiel) and LibWoWQRCode's README naming luaqrcode's
BSD-3-clause license are installed unmodified, and the script refuses to
install a copy in which any of them is missing. See THIRD_PARTY_NOTICES.md.

Usage:
  tools/addons/fetch_consoleportlk.py             fetch (network) and install
  tools/addons/fetch_consoleportlk.py --source DIR  fetch from a local git clone
  tools/addons/fetch_consoleportlk.py --check     verify what is installed
  tools/addons/fetch_consoleportlk.py --remove    remove the installed modules
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

REPO_URL = "https://github.com/leoaviana/ConsolePortLK"
COMMIT = "994793729ca4a5b97e87df7ce6b986ec2a370d55"
TREE = "e58d2a373adf2035d726d45987aea08343934a7e"  # git rev-parse COMMIT^{tree}
MODULES = ["ConsolePort", "ConsolePortBar", "ConsolePortHelp", "ConsolePortKeyboard",
           "ConsolePortLoader", "ConsolePortUI_Loot", "ConsolePortUI_Menu"]
EXCLUDED = {"ConsolePortAdvanced": "bundles LibCompress (GPLv2)"}
# Files that carry a license or notice, and a phrase each must still contain.
NOTICES = {
    "LICENSE.md": "The Artistic License 2.0",
    "ConsolePort/LICENSE.md": "The Artistic License 2.0",
    "ConsolePortBar/Libs/ActionButton.lua": "Redistribution and use in source and binary forms",
    "ConsolePortBar/Libs/ButtonGlow.lua": "Redistribution and use in source and binary forms",
    "ConsolePort/Libs/LibWoWQRCode/README.md": "luaqrcode",
}
MANIFEST = ".consoleportlk.json"
ROOT = Path(__file__).resolve().parents[2]


def git(*args, cwd=None, capture=True):
    result = subprocess.run(["git", *args], cwd=cwd, check=True, text=True,
                            stdout=subprocess.PIPE if capture else None)
    return (result.stdout or "").strip()


def fetch(cache: Path, source: str) -> Path:
    """A bare repository in `cache` holding the pinned commit, verified."""
    cache.mkdir(parents=True, exist_ok=True)
    if not (cache / "HEAD").exists():
        git("init", "--bare", "-q", str(cache))
    try:
        git("cat-file", "-e", f"{COMMIT}^{{commit}}", cwd=cache)
    except subprocess.CalledProcessError:
        print(f"fetching {COMMIT} from {source}")
        git("fetch", "-q", "--depth", "1", source, COMMIT, cwd=cache, capture=False)
    # git addresses every object by the hash of its content, so a commit and a
    # tree that resolve to the pinned ids are the pinned content.
    if git("rev-parse", f"{COMMIT}^{{commit}}", cwd=cache) != COMMIT:
        raise SystemExit("fetched commit does not match the pinned commit")
    if git("rev-parse", f"{COMMIT}^{{tree}}", cwd=cache) != TREE:
        raise SystemExit("fetched tree does not match the pinned tree")
    git("fsck", "--no-dangling", cwd=cache)
    return cache


def export(cache: Path, staging: Path) -> None:
    """The pinned tree's modules and license, extracted as plain data."""
    archive = staging / "consoleportlk.tar"
    with open(archive, "wb") as out:
        subprocess.run(["git", "archive", "--format=tar", COMMIT, "LICENSE.md", *MODULES],
                       cwd=cache, check=True, stdout=out)
    tree = staging / "tree"
    tree.mkdir()
    with tarfile.open(archive) as tar:
        for member in tar.getmembers():
            name = Path(member.name)
            if name.is_absolute() or ".." in name.parts or not (member.isfile() or member.isdir()):
                raise SystemExit(f"refusing archive member {member.name!r}")
        if hasattr(tarfile, "data_filter"):
            tar.extractall(tree, filter="data")
        else:
            tar.extractall(tree)  # members checked above: plain files and dirs inside `tree`
    archive.unlink()
    for rel, phrase in NOTICES.items():
        path = tree / rel
        if not path.is_file() or phrase not in path.read_text(encoding="utf-8", errors="replace"):
            raise SystemExit(f"{rel}: license/notice text missing - not installing")


def file_digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def install(tree: Path, dest: Path) -> dict:
    dest.mkdir(parents=True, exist_ok=True)
    files, skipped = {}, []
    for module in MODULES:
        src, out = tree / module, dest / module
        if out.exists():
            shutil.rmtree(out)
        for path in sorted(src.rglob("*")):
            rel = path.relative_to(tree)
            if path.is_dir():
                continue
            # The .pkg's file list (tools/ps4/package.sh, create-gp4 --files)
            # is space-separated. The only such files in this commit are three
            # unreferenced backup textures ("Normal bup.blp" ...).
            if any(c.isspace() for c in rel.as_posix()):
                skipped.append(rel.as_posix())
                continue
            target = dest / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, target)
            files[rel.as_posix()] = file_digest(target)
        # The license travels with each module; ConsolePort ships its own copy.
        if not (out / "LICENSE.md").exists():
            shutil.copyfile(tree / "LICENSE.md", out / "LICENSE.md")
            files[f"{module}/LICENSE.md"] = file_digest(out / "LICENSE.md")
    manifest = {"source": REPO_URL, "commit": COMMIT, "tree": TREE, "modules": MODULES,
                "excluded": EXCLUDED, "skipped": skipped, "files": files}
    (dest / MANIFEST).write_text(json.dumps(manifest, indent=1, sort_keys=True) + "\n")
    return manifest


def check(dest: Path) -> int:
    path = dest / MANIFEST
    if not path.is_file():
        print(f"ConsolePortLK is not installed in {dest}")
        return 1
    manifest = json.loads(path.read_text())
    bad = [rel for rel, digest in manifest["files"].items()
           if not (dest / rel).is_file() or file_digest(dest / rel) != digest]
    if manifest.get("commit") != COMMIT:
        print(f"installed commit {manifest.get('commit')} is not the pinned {COMMIT}")
        return 1
    for name in EXCLUDED:
        if (dest / name).exists():
            print(f"{name} is installed but must not be ({EXCLUDED[name]})")
            return 1
    if bad:
        print(f"{len(bad)} installed files differ from the manifest, e.g. {bad[:5]}")
        return 1
    print(f"ConsolePortLK {COMMIT[:12]}: {len(manifest['files'])} files in {len(MODULES)} modules verified in {dest}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--dest", type=Path, default=ROOT / "addons",
                        help="the bundled addons directory (default: <repo>/addons)")
    parser.add_argument("--cache", type=Path,
                        default=Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / "wowee" / "consoleportlk.git",
                        help="bare git cache for the pinned commit")
    parser.add_argument("--source", default=REPO_URL,
                        help="where to fetch from: the GitHub repository, or a local clone")
    parser.add_argument("--check", action="store_true", help="verify the installed copy and exit")
    parser.add_argument("--remove", action="store_true", help="remove the installed modules and exit")
    args = parser.parse_args()
    dest = args.dest.resolve()
    if args.check:
        return check(dest)
    if args.remove:
        for module in MODULES:
            shutil.rmtree(dest / module, ignore_errors=True)
        (dest / MANIFEST).unlink(missing_ok=True)
        print(f"removed ConsolePortLK from {dest}")
        return 0
    cache = fetch(args.cache, args.source)
    with tempfile.TemporaryDirectory(prefix="consoleportlk-") as temp:
        staging = Path(temp)
        export(cache, staging)
        manifest = install(staging / "tree", dest)
    print(f"installed ConsolePortLK {COMMIT[:12]} ({len(manifest['files'])} files) into {dest}:")
    for module in MODULES:
        print(f"  {module}")
    for name, why in EXCLUDED.items():
        print(f"  not installed: {name} - {why}")
    for rel in manifest["skipped"]:
        print(f"  skipped (whitespace in name, unreferenced): {rel}")
    print("Staged with the other bundled addons by CMake (copy_bundled_addons) and tools/ps4/package.sh.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
