import csv,hashlib,json,statistics,sys,re
from pathlib import Path
p=Path(sys.argv[1])
def js(name):return json.loads((p/name).read_text(encoding='utf-8-sig'))
def csvs(name):return list(csv.DictReader((p/name).open(encoding='utf-8-sig',newline='')))
def stats(a):
    s=sorted(a)
    return {'mean':statistics.fmean(a),'median':statistics.median(a),'p95':s[min(len(s)-1,int(len(s)*.95))],'max':max(a)}
meta=js('meta.json');settings=js('effective-settings.json');valid=js('run-validation.json')
assert meta['status']=='completed' and meta['exit_code']==0
frames=csvs('game-frames.csv');render=csvs('renderer-frames.csv')
assert len(frames)==len(render)==meta['sample_frames']
assert settings['rhi']=='D3D12'
assert (settings['width'],settings['height'])==(1920,1080)
assert not valid['sampling_shader_async_or_streaming_detected'] and not valid['cinematic_mode']
assert all(float(settings[k])==0 for k in ['r.VSync','t.MaxFPS','r.DynamicRes.OperationMode'])
assert not settings['smooth_frame_rate'] and not settings['fixed_frame_rate']
for a,b in zip(frames,render):
    assert a['game_engine_frame_id']==b['game_engine_frame_id']
    assert int(b['D'])==meta['count'] and int(b['mode'])==meta['mode']
    assert int(b['view_index'])==0 and int(b['scene_capture'])==0
    assert (int(b['render_width']),int(b['render_height']))==(1920,1080)
    assert b['fallback'] not in ['unsupported_numeric','invalid_state']
if meta['mode']==2:
    log=(p/'editor.log').read_text(encoding='utf-8',errors='replace')
    assert 'S04_INDEX_ORACLE_FAIL' not in log and 'S04_ORACLE_FAIL' not in log
    passed=set(re.findall(r'S04_INDEX_ORACLE_PASS.*?game_frame=(\d+)',log))
    assert all(f['game_engine_frame_id'] in passed for f in frames)
    result={'scope':'Validation only; never use Mode2 for performance','sampled_frames':len(frames),'D':meta['count'],'geometry_identity_visible_fields_stage_order':'zero oracle differences','all_sampled_frame_ids_validated':True}
    (p/'oracle-validation.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps(result));sys.exit(0)
wall=[float(x['wall_frame_ms']) for x in frames]
work=[sum(float(x[k]) for k in ['invalidate_ms','prepare_ms','visible_ms','stage_ms']) for x in render]
manifest=p/'scene-manifest.csv'
r={'run':p.name,'D':meta['count'],'mode':meta['mode'],'frames':len(wall),'wall_ms':stats(wall),'fps_from_mean_wall':1000/statistics.fmean(wall),'over_16_667':sum(x>1000/60 for x in wall)/len(wall),'over_33_333':sum(x>1000/30 for x in wall)/len(wall),'decal_cpu_ms':stats(work),'K':stats([int(x['K']) for x in render]),'C':stats([int(x['C']) for x in render]),'gpu_unit_ms_lagged':stats([float(x['gpu_unit_busy_ms']) for x in render]),'rebuilds':sum(int(x['built']) for x in render),'manifest_sha256':hashlib.sha256(manifest.read_bytes()).hexdigest(),'K_sha256':hashlib.sha256(json.dumps([x['K'] for x in render]).encode()).hexdigest(),'memory':valid,'scope':'Exploratory scale scenario; wall-clock throughput, not monitor presentation. No screenshot, HUD or recording in these timing runs.'}
(p/'summary.json').write_text(json.dumps(r,indent=2),encoding='utf-8')
print(json.dumps({k:r[k] for k in ['run','D','mode','fps_from_mean_wall','wall_ms','decal_cpu_ms','K','C','rebuilds']}))
