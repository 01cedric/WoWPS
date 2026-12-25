#!/usr/bin/env bash
# Rebuild the SPIR-V of the named shaders in assets/shaders from their GLSL.
#
#   GLSLANG=/path/to/glslang [SPIRV_VAL=/path/to/spirv-val] tools/shaders/compile_shaders.sh m2_cull_hiz.comp ...
#
# Flags as the shipped binaries: Vulkan 1.0 environment, size optimisation,
# no debug names (-Os -g0). The shipped files came from glslc (shaderc); this
# uses glslang's own front end (tested with glslang 15.0.0 + its known-good
# SPIRV-Tools), so only shaders whose source changes are rebuilt - the others
# stay as shipped. Every result is checked with spirv-val when available, and
# lighting_manifest.json hashes are refreshed for shaders it lists.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
GLSLANG="${GLSLANG:-$(command -v glslang || command -v glslangValidator || true)}"
SPIRV_VAL="${SPIRV_VAL:-$(command -v spirv-val || true)}"
[ -x "$GLSLANG" ] || { echo "glslang not found (set GLSLANG)" >&2; exit 2; }
[ $# -gt 0 ] || { echo "usage: $0 NAME.STAGE ..." >&2; exit 2; }
for name in "$@"; do
  src="$ROOT/assets/shaders/$name.glsl"; dst="$ROOT/assets/shaders/$name.spv"; tmp="$dst.tmp"
  [ -f "$src" ] || { echo "missing $src" >&2; exit 2; }
  "$GLSLANG" -V --target-env vulkan1.0 -Os -g0 -S "${name##*.}" "$src" -o "$tmp" >/dev/null
  if [ -n "$SPIRV_VAL" ]; then "$SPIRV_VAL" --target-env vulkan1.0 "$tmp"; fi
  mv "$tmp" "$dst"
  echo "built $name.spv ($(stat -c%s "$dst") bytes)"
done
python3 - "$ROOT" "$@" <<'PY'
import hashlib, json, sys
from pathlib import Path
root = Path(sys.argv[1]); shaders = root / 'assets/shaders'; mf = shaders / 'lighting_manifest.json'
m = json.loads(mf.read_text()); changed = False
for name in sys.argv[2:]:
    if name in m['shaders']:
        m['shaders'][name] = {'source_sha256': hashlib.sha256((shaders / (name + '.glsl')).read_bytes()).hexdigest(),
                              'spirv_sha256': hashlib.sha256((shaders / (name + '.spv')).read_bytes()).hexdigest()}
        changed = True
if changed:
    mf.write_text(json.dumps(m, indent=2) + '\n'); print('lighting_manifest.json refreshed')
PY
