#!/usr/bin/env python3
"""Summarize complete PS4 WORLD_PERF windows. Do not infer presented frames from CPU timings."""
from __future__ import annotations
import argparse
import math
import statistics
import re
from pathlib import Path


SETTINGS=('sceneWidth','sceneHeight','msaa','shadowQuality','shadowDistance','volumetricQuality',
          'volumetricRendered','raysEnabled','volumetricFogEnabled','volumetricFogIntensity',
          'bloomEnabled','bloomIntensity','bloomRendered','vsync','frameCap')


def compare(before,after):
    if (not before['settings'] or before['settings']!=after['settings'] or
            None in before['settings'].values()):
        raise ValueError('Cannot compare runs with mixed, missing or different graphics settings.')
    def delta(old,new):
        return round(new-old,4) if old is not None and new is not None else None
    return dict(cpu_wall_delta_ms={k:delta(v,after['cpu_wall_mean_ms'][k])
                                  for k,v in before['cpu_wall_mean_ms'].items()},
                video_flip_delta_hz=delta(before['video_flip_hz'],after['video_flip_hz']),
                loop_delta_fps=delta(before['loop_fps'],after['loop_fps']),
                worst_window_p99_delta_ms=delta(before['worst_window_p99_ms'],after['worst_window_p99_ms']))


def summarize(lines):
    samples = []
    video = []
    ignored = 0
    means = {key: [] for key in ('updateMeanMs','renderMeanMs','otherAndPacingMeanMs')}
    passes = {key: [] for key in ('terrainMs','wmoMs','m2Ms','charsMs','prepareMs','shadowMs','postMs','reflectionMs')}
    gpu_status = {}
    configurations = set()
    for line in lines:
        if '[WORLD_PERF]' not in line:
            continue
        fields = dict(re.findall(r'(\w+)=([^\s]+)', line.split('[WORLD_PERF]', 1)[1]))
        try:
            count = int(fields['percentileSamples'])
            w, h = int(fields['sceneWidth']), int(fields['sceneHeight'])
            mean, p95, p99, maximum = (float(fields[k]) for k in
                ('frameMeanMs', 'frameP95Ms', 'frameP99Ms', 'frameMaxMs'))
            discards = int(fields['discardedFrames'])
            late = int(fields['overBudget']) if 'overBudget' in fields else None
            if (min(count, w, h) <= 0 or discards < 0 or
                    not all(math.isfinite(v) and v > 0 for v in (mean,p95,p99,maximum)) or
                    p95 > p99 or p99 > maximum + .01 or mean > maximum + .01 or
                    (late is not None and not 0 <= late <= count)):
                raise ValueError('inconsistent window')
        except (KeyError, ValueError):
            ignored += 1
            continue
        try:
            flips = int(fields.get('videoFlips', '-1'))
            elapsed_us = int(fields.get('videoWindowUs', '0'))
            if flips >= 0 and elapsed_us > 0:
                video.append((flips,elapsed_us))
        except ValueError:
            pass
        samples.append((w,h,count,mean,p95,p99,maximum,late,discards))
        status=fields.get('gpuTimingStatus','unreported')
        gpu_status[status]=gpu_status.get(status,0)+1
        configurations.add(tuple(fields.get(k) for k in SETTINGS))
        for name in (*means,*passes):
            try:
                value=float(fields[name])
            except (KeyError,ValueError):
                continue
            if not math.isfinite(value) or value<0:
                continue
            if name in means:
                means[name].append((value,count))
            else:
                passes[name].append(value)
    if not samples:
        raise ValueError('No complete WORLD_PERF windows. No performance conclusion possible.')
    total = sum(row[2] for row in samples)
    seconds = sum(row[2]*row[3] for row in samples)/1000
    changes = [b[-1]-a[-1] for a,b in zip(samples,samples[1:])]
    # CPU wall stages overlap. Last-frame pass observations are sparse and
    # cannot be weighted by the number of frames in the entire window.
    cpu = {k:round(sum(x*n for x,n in v)/total,4) if len(v)==len(samples) else None
           for k,v in means.items()}
    sparse = {k:dict(samples=len(v),median=round(statistics.median(v),4),max=max(v))
              for k,v in passes.items() if v}
    config = dict(zip(SETTINGS,next(iter(configurations)))) if len(configurations)==1 else None
    return dict(cpu_wall_mean_ms=cpu, last_frame_cpu_pass_ms=sparse, gpu_status_windows=gpu_status,
        settings=config, windows=len(samples), incomplete=ignored, frames=total,
        duration_s=round(seconds,2), loop_fps=round(total/seconds,2),
        video_windows=len(video),
        video_duration_s=round(sum(us for _,us in video)/1e6,2),
        video_flip_hz=round(sum(f for f,_ in video)*1e6/sum(us for _,us in video),2) if video else None,
        slowest_video_window_hz=round(min(f*1e6/us for f,us in video),2) if video else None,
        resolutions=sorted(set(f'{s[0]}x{s[1]}' for s in samples)),
        worst_window_p95_ms=max(s[4] for s in samples),
        worst_window_p99_ms=max(s[5] for s in samples),
        peak_ms=max(s[6] for s in samples),
        over_16_667_ms=sum(s[7] for s in samples) if all(s[7] is not None for s in samples) else None,
        new_discards_after_first_window=sum(changes) if changes and min(changes)>=0 else None)


if __name__ == '__main__':
    import json
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    parser.add_argument('--baseline',type=Path,help='Earlier log with the same graphics settings and route')
    args = parser.parse_args()
    try:
        with args.log.open(errors='replace') as handle:
            result=summarize(handle)
        if args.baseline:
            with args.baseline.open(errors='replace') as handle:
                baseline=summarize(handle)
            result=dict(baseline=baseline,current=result,change=compare(baseline,result))
        print(json.dumps(result,indent=2))
    except (ValueError,OSError) as error:
        parser.error(str(error))
