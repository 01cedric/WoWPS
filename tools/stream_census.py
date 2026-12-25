#!/usr/bin/env python3
"""Package 2 (streaming, memory, resource lifetime) census.

Each row is one streaming, memory-budget or lifetime mechanism a long play
session on the PS4 needs. A row scores
  1.0  when its implementation marker is found AND a headless test names it,
  0.5  when only the implementation marker is found,
  0.0  when it is missing.
Rows only the console can judge (real load times off the disc/HDD, peak memory
in a capital city, multi-hour stability) are listed under `hardwareOnly`,
outside the denominator.

Usage: python3 tools/stream_census.py [--report tools/tests/fixtures/STREAM_CENSUS_REPORT.json]
"""
from __future__ import annotations

import argparse
import glob
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ['src/**/*.cpp', 'src/**/*.h', 'src/**/*.inc', 'include/**/*.hpp', 'include/**/*.h', 'include/**/*.inc', 'ps4/compat/src/*.c', 'ps4/compat/src/*.cpp']

ROWS = [
    # streaming
    ('stream.terrainRing', 'streaming', 'ADT tiles loaded and unloaded in a ring around the player', r'unloadRadius', 'tools/tests/*', r'unloadRadius|loadRadius|streamTiles'),
    ('stream.backgroundLoad', 'streaming', 'tile, model and texture parsing on worker threads, finalised on the render thread', r'readyQueue|ThreadPool', 'tools/tests/*', r'ThreadPool|readyQueue|thread_pool'),
    ('stream.finalizeBudget', 'streaming', 'per-frame time budget for finalising streamed tiles (no hitch on arrival)', r'finalizeOverrun|finalizeBudget|FinalizeBudget', 'tools/tests/*', r'finalizeOverrun|finalizeBudget|FinalizeBudget'),
    ('stream.priority', 'streaming', 'nearest tiles and the player\'s own tile first', r'priorityTile|PriorityTile|priority\)', 'tools/tests/*', r'priority'),
    ('stream.prefetch', 'streaming', 'prefetch ahead of arrival (login, teleport, flight)', r'prefetch', 'tools/tests/*', r'prefetch'),
    ('stream.loadTiming', 'streaming', 'measured stream load timings', r'StreamLoadTiming|streamLoadTiming|loadTiming', 'tools/tests/*', r'load_timing|loadTiming|LoadTiming'),
    ('stream.entityResidency', 'streaming', 'creatures, objects and players spawned and despawned with visibility', r'[Rr]esidency', 'tools/tests/entity_residency*', r'.'),
    ('stream.m2Residency', 'streaming', 'M2 models released when no instance uses them (cleanupUnusedModels)', r'cleanupUnusedModels', 'tools/tests/*', r'cleanupUnusedModels'),
    ('stream.characterResidency', 'streaming', 'character model and composite texture residency', r'characterResidency|CharacterResidency|releaseCharacter', 'tools/tests/character_residency*', r'.'),
    ('stream.mpqReading', 'streaming', 'MPQ archive reading with bounded memory (no whole-archive loads)', r'SFileReadFile|mpq_asset_source|MpqAssetSource', 'tools/tests/mpq_oom*', r'.'),
    # memory
    ('mem.monitor', 'memory', 'system memory monitor with pressure levels steering the streamer', r'isSevereMemoryPressure', 'tools/tests/*', r'MemoryMonitor|memory_monitor|isSevereMemoryPressure'),
    ('mem.textureBudget', 'memory', 'texture cache with a byte budget and eviction', r'evict', 'tools/tests/run_texture_cache_eviction*', r'.'),
    ('mem.terrainAlphaDedupe', 'memory', 'terrain alpha maps de-duplicated and packed', r'alphaReuseCache_', 'tools/tests/run_terrain_alpha_cache*', r'.'),
    ('mem.gpuHeapBudget', 'memory', 'GPU heap budget queried and respected (VMA budgets)', r'vmaGetHeapBudgets', 'tools/tests/*', r'classifyGpuHeaps'),
    ('mem.ps4Attachments', 'memory', 'PS4 render-target and shadow-map memory sized to the console\'s limits', r'attachmentMemory|AttachmentMemory|shadowMemory', 'tools/tests/run_ps4_attachment_memory*', r'.'),
    ('mem.oomRecovery', 'memory', 'allocation failure recovery instead of a crash', r'VK_ERROR_OUT_OF_DEVICE_MEMORY|OutOfDeviceMemory', 'tools/tests/run_memory_recovery*', r'.'),
    ('mem.descriptorReuse', 'memory', 'descriptor sets recycled rather than leaked', r'vkFreeDescriptorSets|descriptorReuse|DescriptorReuse', 'tools/tests/run_ps4_descriptor_reuse*', r'.'),
    ('mem.stagingReuse', 'memory', 'staging buffers reused for uploads', r'stagingBuffer|StagingBuffer', 'tools/tests/*', r'staging'),
    ('mem.uploadBudget', 'memory', 'GPU upload cost charged at the size actually uploaded, uploads spread under a time budget', r'textureUploadBudgetBytes', 'tools/tests/*', r'textureUploadBudgetBytes'),
    ('mem.performanceBounds', 'memory', 'byte-bounded caches, the Lua memory budget and the PS4 world budget checked by a regression suite', r'ps4_world_budget|ByteLruCache|byte_lru_cache', 'tools/tests/run_memory_performance*', r'.'),
    # lifetime
    ('life.deferredDestroy', 'lifetime', 'GPU resources destroyed only after the frames that use them retire', r'[Dd]eferredCleanup|deferredDestroy', 'tools/tests/deferred_cleanup*', r'.'),
    ('life.uploadRetirement', 'lifetime', 'M2, WMO and terrain uploads retired with their tiles', r'retire', 'tools/tests/run_m2_upload_retirement*', r'.'),
    ('life.gpuLifetimeDebug', 'lifetime', 'tracked allocation counts to catch GPU leaks', r'trackedVmaDestroyBuffer|gpuLifetime|GpuLifetime', 'tools/tests/gpu_lifetime_debug*', r'.'),
    ('life.swapchainRecreate', 'lifetime', 'swapchain and pipelines rebuilt on resize / mode change without leaks', r'recreateSwapchain', 'tools/tests/*', r'recreateSwapchain|swapchain'),
    ('life.presentationRecovery', 'lifetime', 'recovery from a lost or suspended presentation (PS4 suspend/resume)', r'PresentationUpdateResult', 'tools/tests/presentation_recovery*', r'.'),
    ('life.deviceLost', 'lifetime', 'device-lost handling', r'VK_ERROR_DEVICE_LOST', 'tools/tests/*', r'DEVICE_LOST|deviceLost'),
    ('life.sessionCache', 'lifetime', 'per-session caches released on logout / world change (release_cache_storage)', r'release_cache_storage', 'tools/tests/run_session_cache*', r'.'),
    ('life.worldChange', 'lifetime', 'everything streamed for one map released on a map change (TerrainManager::softReset)', r'TerrainManager::softReset', 'tools/tests/*', r'softReset'),
]

HARDWARE_ONLY = [
    ('hw.loadTimes', 'login, teleport and flight load times off the PS4 disc/HDD', 'needs the console'),
    ('hw.peakMemory', 'peak memory in Dalaran / Stormwind with a full raid around', 'needs the console and a busy scene'),
    ('hw.longSession', 'stability over a multi-hour session (fragmentation, slow leaks)', 'needs the console and time'),
]

NOTES = {
    'mem.monitor': 'desktop thresholds are inverted (severe < 15 %, pressure < 10 % of RAM, so severe fires first); the PS4 branch has severe (16 MiB) strictly inside pressure (32 MiB). Desktop is not a target',
    'mem.gpuHeapBudget': 'budgets are VMA estimates (80 % of each heap) unless the driver exposes VK_EXT_memory_budget; terrain admission is the only consumer, texture caches keep their fixed byte budgets',
}


def files(globs):
    out = []
    for g in globs:
        out += glob.glob(str(ROOT / g), recursive=True)
    return [Path(p) for p in out if Path(p).is_file() and not any(part.startswith('.') for part in Path(p).relative_to(ROOT).parts)]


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
    ap.add_argument('--report', default=str(ROOT / 'tools/tests/fixtures/STREAM_CENSUS_REPORT.json'))
    args = ap.parse_args()
    src = files(SRC)
    rows, score = [], 0.0
    for rid, cat, what, impl_rx, test_glob, test_rx in ROWS:
        impl = any_match(src, impl_rx)
        test = any_match(files([test_glob]), test_rx) if impl else None
        s = 1.0 if impl and test else 0.5 if impl else 0.0
        score += s
        rows.append({'id': rid, 'category': cat, 'feature': what, 'score': s, 'implementation': impl, 'test': test})
    by_cat = {}
    for r in rows:
        c = by_cat.setdefault(r['category'], [0.0, 0])
        c[0] += r['score']; c[1] += 1
    report = {'tool': 'tools/stream_census.py', 'rule': 'mean over rows: 1 implemented and tested, 0.5 implemented only, 0 missing; hardware-only rows outside the denominator',
              'share': round(100.0 * score / len(ROWS), 1), 'rows': len(ROWS), 'score': score,
              'categories': {k: round(100.0 * v[0] / v[1], 1) for k, v in sorted(by_cat.items())},
              'missing': [r['id'] for r in rows if r['score'] == 0.0],
              'untested': [r['id'] for r in rows if r['score'] == 0.5],
              'hardwareOnly': [{'id': i, 'item': w, 'why': y} for i, w, y in HARDWARE_ONLY],
              'notes': NOTES, 'detail': rows}
    Path(args.report).write_text(json.dumps(report, indent=1) + '\n')
    print(json.dumps({k: report[k] for k in ('share', 'rows', 'score', 'categories', 'missing', 'untested')}, indent=1))


if __name__ == '__main__':
    sys.exit(main())
