#!/usr/bin/env python3
"""4.1500 frame-wide transparent pass: source checks of the draw order.

Every renderer's opaque geometry (sky, terrain, WMO, characters, M2) is recorded before the
WMO alpha-blended pass and the M2 transparent pass (with glow, smoke, particles, ribbons),
which come before water and the post-world effects - in the parallel secondaries' execute
order and in the single-threaded fallback (the PS4 path). The deferred passes replay the
same culled draw lists, and the deferral is on only around the main world pass.
"""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
renderer = (ROOT / 'src/rendering/renderer.cpp').read_text()
header = (ROOT / 'include/rendering/renderer.hpp').read_text()
wmo = (ROOT / 'src/rendering/wmo_renderer.cpp').read_text()
m2 = (ROOT / 'src/rendering/m2_renderer_render.cpp').read_text()


def order(text, needles):
    pos = [text.index(n) for n in needles]
    assert pos == sorted(pos), list(zip(needles, pos))


# Parallel path: the execute list.
execute = renderer[renderer.index('// --- Execute all secondary buffers in correct draw order ---'):
                   renderer.index('vkCmdExecuteCommands(currentCmd, numCmds, validCmds);')]
order(execute, ['secondaryCmds_[SEC_SKY]', 'secondaryCmds_[SEC_TERRAIN]', 'secondaryCmds_[SEC_WMO]',
                'secondaryCmds_[SEC_CHARS]', 'secondaryCmds_[SEC_M2]', 'secondaryCmds_[SEC_WMO_BLEND]',
                'secondaryCmds_[SEC_CHAR_BLEND]', 'secondaryCmds_[SEC_M2_BLEND]', 'secondaryCmds_[SEC_POST]'])
assert 'NUM_SECONDARIES = 11' in header and 'SEC_WMO_BLEND = 6' in header and 'SEC_CHAR_BLEND = 7' in header
assert 'SEC_M2_BLEND  = 8' in header and 'SEC_POST      = 9' in header

# 4.1504 the character worker records its blended batches into SEC_CHAR_BLEND after its opaque ones.
charjob = renderer[renderer.index('VkCommandBuffer cmd = beginSecondary(SEC_CHARS);'):]
charjob = charjob[:charjob.index('return std::chrono')]
order(charjob, ['characterRenderer->render(cmd', 'beginSecondary(SEC_CHAR_BLEND)',
                'characterRenderer->renderBlendedPass(blendCmd'])
order(renderer, ['characterRenderer->setDeferBlendedPass(true); // 4.1504', 'charFuture = core::ThreadPool',
                 'characterRenderer->setDeferBlendedPass(false); // 4.1504'])
char_cpp = (ROOT / 'src/rendering/character_renderer.cpp').read_text()
assert 'if (!blendedPhase_ && pass == 1 && bm >= 2) continue;' in char_cpp
assert 'if (blendedPhase_ && (pass == 0 || bm < 2)) continue;' in char_cpp

# Parallel path: the M2 worker records particles and ribbons into the blended secondary only.
m2job = renderer[renderer.index('VkCommandBuffer cmd = beginSecondary(SEC_M2);'):]
m2job = m2job[:m2job.index('return std::chrono')]
order(m2job, ['m2Renderer->render(cmd', 'beginSecondary(SEC_M2_BLEND)', 'm2Renderer->renderBlendedPass(blendCmd',
              'renderSmokeParticles(blendCmd', 'renderM2Particles(blendCmd', 'renderM2Ribbons(blendCmd'])
assert 'renderM2Particles(cmd' not in m2job

# Deferral set before the workers start and cleared after they are joined.
order(renderer, ['wmoRenderer->setDeferBlendedPass(true);', 'wmoFuture = core::ThreadPool',
                 'lastPostRenderMs = postFuture.get()', 'wmoRenderer->setDeferBlendedPass(false); // 4.1500'])

# Single-threaded fallback: blended passes after M2 opaque, before water.
fallback = renderer[renderer.index('// ── Fallback: single-threaded inline recording (original path) ──'):]
fallback = fallback[:fallback.index('// World overlays - in the fallback path these run inline;')]
order(fallback, ['wmoRenderer->render(currentCmd', 'characterRenderer->render(currentCmd',
                 'm2Renderer->render(currentCmd', 'wmoRenderer->renderBlendedPass(currentCmd',
                 'characterRenderer->renderBlendedPass(currentCmd',
                 'm2Renderer->renderBlendedPass(currentCmd', 'renderM2Particles(currentCmd',
                 'waterRenderer->render(currentCmd'])

# The renderers: deferral off by default; a skipped render clears a stale pending pass.
assert 'void setDeferBlendedPass(bool defer) { deferBlendedPass_ = defer; }' in (ROOT / 'include/rendering/wmo_renderer.hpp').read_text()
assert 'void setDeferBlendedPass(bool defer) { deferBlendedPass_ = defer; }' in (ROOT / 'include/rendering/m2_renderer.hpp').read_text()
assert re.search(r'bool deferBlendedPass_ = false;', (ROOT / 'include/rendering/wmo_renderer.hpp').read_text())
assert re.search(r'bool deferBlendedPass_ = false;', (ROOT / 'include/rendering/m2_renderer.hpp').read_text())
render_wmo = wmo[wmo.index('void WMORenderer::render(VkCommandBuffer cmd'):]
assert render_wmo.index('blendedPassPending_ = false;') < render_wmo.index('if (!opaquePipeline_ || instances.empty())')
assert 'recordPasses(cmd, perFrameSet, 0, deferBlendedPass_ ? 0 : 1);' in wmo
assert 'recordPasses(cmd, perFrameSet, 1, 1);' in wmo
render_m2 = m2[m2.index('void M2Renderer::render(VkCommandBuffer cmd'):]
assert render_m2.index('blendedPassPending_ = false;') < render_m2.index('if (instances.empty() || !opaquePipeline_)')
assert 'if (!deferBlendedPass_) recordBlendedPass(cmd, perFrameSet, false);' in m2
# The deferred M2 pass rebinds the shared sets before drawing.
blended = m2[m2.index('void M2Renderer::recordBlendedPass('):]
order(blended, ['if (rebindSets)', 'pipelineLayout_, 0, 1, &perFrameSet', 'pipelineLayout_, 3, 1, &instanceSet_[frameIndex]',
                'std::sort(transparentVisible_.begin()'])

print('PASS: frame-wide transparent pass - all opaque geometry before the WMO/M2 blended passes, '
      'parallel and fallback paths, deferral scoped to the main world pass')
