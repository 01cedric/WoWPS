from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'ps4'))
from world_timing import summarize
a='[WORLD_PERF] percentileSamples=300 frameMeanMs=16.6667 frameP95Ms=17 frameP99Ms=18 frameMaxMs=25 sceneWidth=1920 sceneHeight=1080 overBudget=21 discardedFrames=3'
b='[WORLD_PERF] percentileSamples=150 frameMeanMs=33.3333 frameP95Ms=36 frameP99Ms=40 frameMaxMs=55 sceneWidth=1920 sceneHeight=1080 overBudget=150 discardedFrames=5'
r=summarize([a,b,'[WORLD_PERF] loopFps=999'])
assert r['loop_fps']==45 and r['frames']==450 and r['duration_s']==10
assert r['worst_window_p99_ms']==40 and r['incomplete']==1 and r['over_16_667_ms']==171
assert r['new_discards_after_first_window']==2
assert summarize([b,a])['new_discards_after_first_window'] is None
assert summarize([a.replace('overBudget=21','')])['over_16_667_ms'] is None
try:
    summarize([b.replace('33.3333','NaN')])
except ValueError:
    pass
else:
    raise AssertionError('non-finite timing accepted')
assert r['video_flip_hz'] is None and r['video_windows']==0
mixed=summarize([a+' videoFlips=-1 videoWindowUs=0', a+' videoFlips=150 videoWindowUs=5000000',
                 b+' videoFlips=60 videoWindowUs=1000000',a+' videoFlips=oops'])
assert mixed['video_flip_hz']==35 and mixed['slowest_video_window_hz']==30
assert mixed['video_duration_s']==6 and mixed['video_windows']==2
assert summarize([a+' videoFlips=0 videoWindowUs=5000000'])['video_flip_hz']==0
print('PASS timing parser with synthetic 60 and 30 Hz samples, no PS4 telemetry')
from world_timing import compare,SETTINGS
settings=''.join(' '+k+'=1' for k in SETTINGS if k not in ('sceneWidth','sceneHeight'))
slow=a+settings+' gpuTimingStatus=uncalibrated-ps4 updateMeanMs=9 renderMeanMs=8 terrainMs=6'
fast=a+settings+' gpuTimingStatus=uncalibrated-ps4 updateMeanMs=6 renderMeanMs=7 terrainMs=4'
summary=summarize([slow,fast.replace('percentileSamples=300','percentileSamples=150')])
assert summary['cpu_wall_mean_ms']['updateMeanMs']==8
assert summary['last_frame_cpu_pass_ms']['terrainMs']==dict(samples=2,median=5,max=6)
assert summary['gpu_status_windows']=={'uncalibrated-ps4':2}
assert summarize([slow,fast.replace('6 render','NaN render')])['cpu_wall_mean_ms']['updateMeanMs'] is None
change=compare(summarize([slow]),summarize([fast]))
assert change['cpu_wall_delta_ms']['renderMeanMs']==-1 and change['video_flip_delta_hz'] is None
for inconsistent in ([fast.replace('msaa=1','msaa=2')],[a],[fast,fast.replace('1920','1280')]):
    try:compare(summarize([slow]),summarize(inconsistent))
    except ValueError:pass
    else:raise AssertionError('mismatched settings compared')
print('PASS weighted CPU windows, sparse passes, unavailable GPU status and settings guard')
