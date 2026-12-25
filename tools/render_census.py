#!/usr/bin/env python3
"""Package 1 (rendering and CPU/GPU cost) census.

Each row is one rendering feature of the World of Warcraft 3.3.5a client, or one
CPU/GPU cost control the port needs. A row scores
  1.0  when its implementation marker is found AND a headless test names it,
  0.5  when only the implementation marker is found (present, not verified),
  0.0  when the implementation marker is missing.
Rows that can only be judged on PS4 hardware (frame time, GPU timings on the
device, thermal/power) are listed under `hardwareOnly` and stay outside the
denominator: nothing in this repository can prove them.

Markers are (path glob, regex) pairs over the repository; a row's tests are
(path glob, regex) pairs under tools/tests. Every row says which original data
or behaviour it stands for, so a reviewer can judge the marker.

Usage: python3 tools/render_census.py [--report tools/tests/fixtures/RENDER_CENSUS_REPORT.json]
"""
from __future__ import annotations

import argparse
import glob
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ['src/rendering/**/*.cpp', 'src/rendering/**/*.h', 'include/rendering/**/*.hpp',
       'src/pipeline/*.cpp', 'include/pipeline/*.hpp', 'assets/shaders/*.glsl',
       'src/core/*.cpp', 'include/core/*.hpp']

# (id, category, what it stands for, impl regex, test glob, test regex)
ROWS = [
    # terrain (ADT)
    ('terrain.heights', 'terrain', 'MCVT heights and MCNR normals of an ADT chunk', r'MCNR', 'tools/tests/*', r'heightmap|MCVT|terrain_mesh'),
    ('terrain.layers', 'terrain', 'MCLY texture layers blended by MCAL alpha maps', r'MCAL', 'tools/tests/*terrain_alpha*', r'.'),
    ('terrain.holes', 'terrain', 'MCNK hole flags cut out of the mesh', r'holes', 'tools/tests/*', r'holes'),
    ('terrain.vertexShading', 'terrain', 'MCCV per-vertex colour shading of a chunk', r'MCCV|mccv', 'tools/tests/*', r'MCCV|mccv'),
    ('terrain.bakedShadows', 'terrain', 'MCSH baked shadow map of a chunk', r'parseMCSH|uBakedShadow', 'tools/tests/*', r'MCSH|bakedShadow'),
    ('terrain.distantLod', 'terrain', 'far terrain drawn at reduced detail beyond the loaded ADT ring', r'terrainLod|distantTerrain|TerrainLod|setDistantTerrain', 'tools/tests/*', r'terrainLod|distantTerrain|WDLLoader'),
    ('terrain.groundEffects', 'terrain', 'GroundEffectTexture/GroundEffectDoodad grass and detail doodads', r'GroundEffect', 'tools/tests/run_grass_*', r'.'),
    # liquids
    ('liquid.mh2o', 'liquid', 'MH2O liquid instances of an ADT', r'MH2O', 'tools/tests/*', r'MH2O'),
    ('liquid.mclq', 'liquid', 'MCLQ pre-WotLK chunk liquids', r'MCLQ', 'tools/tests/*', r'MCLQ'),
    ('liquid.types', 'liquid', 'LiquidType.dbc materials (water, ocean, magma, slime) and their animation', r'LiquidType', 'tools/tests/*water*', r'.'),
    ('liquid.optics', 'liquid', 'water surface reflection, refraction and depth tint', r'refract', 'tools/tests/run_water_optics*', r'.'),
    # WMO
    ('wmo.groups', 'wmo', 'WMO root and group files, batches per material', r'MOGP|WMOGroup', 'tools/tests/run_wmo_submission*', r'.'),
    ('wmo.portals', 'wmo', 'MOPT/MOPR portal culling between groups', r'MOPT|MOPR', 'tools/tests/*', r'portal'),
    ('wmo.vertexColors', 'wmo', 'MOCV baked vertex lighting of a group', r'MOCV', 'tools/tests/*', r'MOCV'),
    ('wmo.lights', 'wmo', 'MOLT interior lights and the interior/exterior ambient', r'MOLT', 'tools/tests/run_wmo_lighting*', r'.'),
    ('wmo.doodadSets', 'wmo', 'MODS/MODD doodad sets placed with the WMO', r'MODS|MODD', 'tools/tests/*', r'doodadSet|MODS|MODD'),
    ('wmo.fog', 'wmo', 'MFOG fog volumes of a WMO', r'MFOG', 'tools/tests/*', r'MFOG'),
    ('wmo.liquids', 'wmo', 'MLIQ group liquids', r'MLIQ', 'tools/tests/*', r'MLIQ'),
    # M2
    ('m2.skins', 'm2', 'M2 skin profiles, submeshes and texture units', r'skinProfile|SkinProfile|\.skin', 'tools/tests/run_m2_submission*', r'.'),
    ('m2.bones', 'm2', 'bone animation with interpolated tracks and sequences', r'boneMatrices|bonePalette', 'tools/tests/*', r'bone'),
    ('m2.textureAnim', 'm2', 'texture transform animation tracks', r'textureAnim|TextureAnim|texAnim', 'tools/tests/*', r'textureAnim|TextureAnim|texAnim'),
    ('m2.colorAlpha', 'm2', 'colour and transparency tracks per texture unit', r'transparencyTrack|colorTrack|textureWeight', 'tools/tests/*', r'transparency|textureWeight'),
    ('m2.blendModes', 'm2', 'M2 material blend modes (opaque, alpha key, alpha, add, mod, mod2x)', r'blendMode', 'tools/tests/run_m2_cutout*', r'.'),
    ('m2.billboards', 'm2', 'bones with the spherical billboard flag (0x8) facing the camera', r'kM2BoneSphericalBillboard', 'tools/tests/*', r'kM2BoneSphericalBillboard'),
    ('m2.particles', 'm2', 'M2 particle emitters', r'particle', 'tools/tests/*', r'particle'),
    ('m2.ribbons', 'm2', 'M2 ribbon emitters', r'ribbon', 'tools/tests/*', r'ribbon'),
    ('m2.lights', 'm2', 'M2 point lights lighting the model and nearby geometry', r'M2Light|m2Lights|modelLights', 'tools/tests/*', r'M2Light|m2Lights|modelLights'),
    ('m2.envMap', 'm2', 'sphere-environment-mapped texture units (reflective armour, crystals)', r'sphereMap|envMap|ENVMAP|environmentMap|kTexCoordSetSphereMap', 'tools/tests/*', r'sphereMap|envMap|environmentMap|SphereMap|sphere environment map'),
    ('m2.attachments', 'm2', 'attachment points (weapons, shoulders, spell effects)', r'attachment', 'tools/tests/*', r'attachment'),
    # characters
    ('char.compositing', 'character', 'CharSections skin, face, hair and underwear texture compositing', r'CharSections', 'tools/tests/run_character_skin*', r'.'),
    ('char.geosets', 'character', 'geoset selection for hair, facial hair and equipment', r'geoset', 'tools/tests/*', r'geoset'),
    ('char.itemTextures', 'character', 'item display textures composited onto the body regions', r'itemTexture|ItemTexture|item_textures', 'tools/tests/*', r'itemTexture|item_textures'),
    ('char.bones', 'character', 'character bone upload and skinning', r'boneUpload|uploadBones|bone', 'tools/tests/run_character_bone_upload*', r'.'),
    # sky and atmosphere
    ('sky.lightParams', 'sky', 'Light.dbc/LightParams/LightIntBand colour interpolation by area and time', r'LightIntBand|LightParams', 'tools/tests/*', r'LightParams|LightIntBand|celestial_palette'),
    ('sky.skyboxModels', 'sky', 'LightSkybox M2 skyboxes', r'LightSkybox', 'tools/tests/*', r'LightSkybox|run_city_sky'),
    ('sky.celestial', 'sky', 'sun and moon positions and phases', r'celestial|Celestial', 'tools/tests/run_celestial*', r'.'),
    ('sky.stars', 'sky', 'starfield at night', r'starfield|Starfield', 'tools/tests/*', r'starfield'),
    ('sky.clouds', 'sky', 'cloud layers', r'clouds', 'tools/tests/*', r'cloud'),
    ('sky.fog', 'sky', 'distance fog from the light bands', r'fogColor|fogEnd|fog_end', 'tools/tests/*', r'fog'),
    ('sky.lensFlare', 'sky', 'sun lens flare', r'lensFlare|lens_flare', 'tools/tests/*', r'lensFlare|lens_flare|LensFlare'),
    ('weather.precipitation', 'sky', 'rain and snow particles by weather state', r'WeatherType|weatherType|Weather::', 'tools/tests/*', r'weather'),
    ('weather.lightning', 'sky', 'lightning bolts and flashes in storms', r'lightning', 'tools/tests/*', r'lightning'),
    # effects
    ('fx.spellVisuals', 'effects', 'SpellVisual/SpellVisualKit cast, impact and state effects', r'SpellVisualKit|spellVisualKit', 'tools/tests/*', r'SpellVisual'),
    ('fx.missiles', 'effects', 'spell missiles in flight', r'missile', 'tools/tests/*', r'missile'),
    ('fx.dynamicShadows', 'effects', 'real-time shadow maps for terrain, WMO, M2 and characters', r'shadowMap|shadow_map|ShadowMap', 'tools/tests/run_shadow_*', r'.'),
    ('fx.footprints', 'effects', 'footprints on soft ground', r'footprint', 'tools/tests/*', r'footprint'),
    ('fx.swim', 'effects', 'swim ripples, bubbles and splashes', r'swim_ripple|SwimEffects|swimEffects', 'tools/tests/*', r'swim'),
    ('fx.mountDust', 'effects', 'mount dust while running', r'mount_dust|MountDust', 'tools/tests/*', r'mount_dust|MountDust|mountDust'),
    ('fx.channelBeams', 'effects', 'channel beams (SpellChainEffects)', r'SpellChainEffects|channelBeam|ChannelBeam', 'tools/tests/*', r'channel.?beam|ChannelBeam|SpellChainEffects'),
    ('fx.selection', 'effects', 'selection circles under units', r'selection_circle|selectionCircle|SelectionCircle', 'tools/tests/*', r'selection.?circle|SelectionCircle'),
    ('fx.questMarkers', 'effects', 'quest ! and ? markers', r'quest_marker|QuestMarker', 'tools/tests/*', r'quest_marker|QuestMarker|questMarker'),
    ('fx.glow', 'effects', 'full-screen glow (the original client\'s ffxGlow)', r'bloom', 'tools/tests/run_bloom*', r'.'),
    # maps and UI
    ('ui.minimap', 'ui', 'minimap tiles and overlays', r'minimap', 'tools/tests/run_minimap*', r'.'),
    ('ui.worldMap', 'ui', 'world map with explored-area fog', r'world_map_fog|WorldMapOverlay|worldMapOverlay', 'tools/tests/*', r'world.?map'),
    ('ui.framexml', 'ui', 'FrameXML widget rendering (textures, fonts, layers)', r'FrameXML|framexml', 'tools/tests/*framexml*', r'.'),
    # cost controls
    ('cost.frustumCulling', 'cost', 'frustum culling of terrain, WMO and M2', r'Frustum', 'tools/tests/*', r'frustum|Frustum'),
    ('cost.occlusion', 'cost', 'hierarchical-Z occlusion culling', r'HiZ|hiz_build', 'tools/tests/*', r'HiZ|hiz'),
    ('cost.gpuCulling', 'cost', 'compute-shader culling of M2 instances and grass', r'm2_cull|grass_cull', 'tools/tests/*', r'm2_cull|grass_cull|visibility_cluster'),
    ('cost.instancing', 'cost', 'instanced draws of repeated M2s and shadows', r'instanced', 'tools/tests/run_shadow_instancing*', r'.'),
    ('cost.submissionBatching', 'cost', 'sorted, batched submission of M2 and WMO draws', r'submission', 'tools/tests/run_m2_submission*', r'.'),
    ('cost.lodDistances', 'cost', 'view-distance and LOD limits per object class', r'lodDistance|LodDistance|viewDistance|drawDistance', 'tools/tests/*', r'lod|LOD|viewDistance|drawDistance'),
    ('cost.frameCounters', 'cost', 'per-frame draw-call, triangle and pass counters', r'FrameCounters|frameCounters', 'tools/tests/render_frame_counters*', r'.'),
    ('cost.gpuTimestamps', 'cost', 'GPU timestamp queries for pass timing', r'Timestamp|timestamp', 'tools/tests/gpu_timestamp*', r'.'),
    ('cost.shadowCaching', 'cost', 'shadow snapshot and clock caching to skip unchanged casters', r'shadowSnapshot|ShadowSnapshot|shadowClock|ShadowClock', 'tools/tests/run_m2_shadow_clock_cache*', r'.'),
    ('cost.upscaling', 'cost', 'render-scale upscaling (FSR) to cut pixel cost', r'fsr_easu|FSR', 'tools/tests/*', r'fsr|FSR'),
    ('cost.antialiasing', 'cost', 'FXAA post anti-aliasing', r'fxaa', 'tools/tests/*', r'fxaa|FXAA'),
]

HARDWARE_ONLY = [
    ('hw.frameTime', 'frame time at 30/60 fps in a busy city on PS4 (Dalaran, Stormwind)', 'needs the console and a profiler'),
    ('hw.gpuTimings', 'GPU pass timings on the PS4 GPU', 'timestamp queries exist (cost.gpuTimestamps), the readings need the device'),
    ('hw.thermal', 'sustained-load thermal and power behaviour', 'needs the console'),
    ('hw.visualParity', 'side-by-side visual comparison with the original client', 'needs the original client and the console'),
]


# Known deviations of rows that score: recorded so the share is not read as
# parity. Each names what would fix it.
NOTES = {
    'terrain.distantLod': 'WDL far terrain is untextured (a fixed earth tone under the zone light and fog) at a 9x9 grid per tile; the WDL holes (MAHO) are not used',
    'm2.envMap': 'sphere maps resolve from the tex_unit_lookup table for doodads and world M2s (m2.vert); characters and their equipment go through the character renderer, which still samples the first UV set only',
    'wmo.fog': 'the normal MFOG fog only; the underwater variant (end2, start2, color2) is not used inside WMO water, where the renderer keeps its own underwater fog',
    'wmo.liquids': 'MLIQ per-vertex heights are read (run_wmo_liquid_tests) but water_renderer draws a WMO liquid flat at its base height minus 1, with a Stockade tile cut-out; using the heights needs a visual check against the original client',
}


def files(globs):
    out = []
    for g in globs:
        out += glob.glob(str(ROOT / g), recursive=True)
    return [Path(p) for p in out if Path(p).is_file()]


def any_match(paths, regex):
    rx = re.compile(regex)
    for p in paths:
        try:
            if rx.search(p.read_text(errors='replace')):
                return str(p.relative_to(ROOT))
        except OSError:
            continue
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--report', default=str(ROOT / 'tools/tests/fixtures/RENDER_CENSUS_REPORT.json'))
    args = ap.parse_args()
    src = files(SRC)
    rows, score = [], 0.0
    for rid, cat, what, impl_rx, test_glob, test_rx in ROWS:
        impl = any_match(src, impl_rx)
        test = any_match(files([test_glob]), test_rx) if impl else None
        s = 1.0 if impl and test else 0.5 if impl else 0.0
        score += s
        rows.append({'id': rid, 'category': cat, 'feature': what, 'score': s,
                     'implementation': impl, 'test': test})
    share = round(100.0 * score / len(ROWS), 1)
    by_cat = {}
    for r in rows:
        c = by_cat.setdefault(r['category'], [0.0, 0])
        c[0] += r['score']; c[1] += 1
    report = {'tool': 'tools/render_census.py', 'rule': 'mean over rows: 1 implemented and tested, 0.5 implemented only, 0 missing; hardware-only rows outside the denominator',
              'share': share, 'rows': len(ROWS), 'score': score,
              'categories': {k: round(100.0 * v[0] / v[1], 1) for k, v in sorted(by_cat.items())},
              'missing': [r['id'] for r in rows if r['score'] == 0.0],
              'untested': [r['id'] for r in rows if r['score'] == 0.5],
              'hardwareOnly': [{'id': i, 'item': w, 'why': y} for i, w, y in HARDWARE_ONLY],
              'notes': NOTES,
              'detail': rows}
    Path(args.report).write_text(json.dumps(report, indent=1) + '\n')
    print(json.dumps({k: report[k] for k in ('share', 'rows', 'score', 'categories', 'missing', 'untested')}, indent=1))


if __name__ == '__main__':
    sys.exit(main())
