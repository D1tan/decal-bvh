"""Validate matched repeats, export run-level data and two publication-ready plots."""
import csv, hashlib, json, os, shutil, statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'scalability'
os.environ.setdefault('MPLCONFIGDIR',str(OUT/'.mplconfig'))
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter
import numpy as np

READ = lambda p: json.loads(p.read_text(encoding='utf-8-sig'))
SHA = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
MEAN = statistics.fmean

def main():
    plan = READ(OUT/'plan.json')
    assert plan['status']=='complete' and len(plan['runs'])==30
    assert all(r['status']=='completed' for r in plan['runs'])
    for artifact in plan['artifacts']:
        assert SHA(Path(artifact['path'])) == artifact['sha256'], 'Artifact changed during matrix'
    engine_checks=[dict(file=x['Path'],unchanged=SHA(Path(x['Path'])).lower()==x['Hash'].lower())
                   for x in READ(ROOT/'baseline/engine-hashes.json')]
    assert all(x['unchanged'] for x in engine_checks), 'Engine source or Renderer changed'
    frozen=OUT/'frozen';frozen.mkdir(exist_ok=True)
    demo=ROOT.parent/'d-decal-run/S04DecalDemo'
    snapshot_files=[demo/'Binaries/Win64/UnrealEditor-S04DecalDemo.dll',
                    demo/'Binaries/Win64/UnrealEditor.modules']
    snapshot_files += [demo/'Source/S04DecalDemo'/name for name in
                       ['S04DemoScene.h','S04DemoScene.cpp','S04DemoPresentation.cpp','S04DecalScaleScene.cpp']]
    snapshot_files += [ROOT/'scripts'/name for name in
                       ['run.ps1','analyze.py','scalability.py','plot_scalability.py']]
    snapshots=[]
    for original in snapshot_files:
        target=frozen/original.name
        shutil.copy2(original,target)
        snapshots.append(dict(file=str(target.relative_to(OUT)).replace('\\','/'),sha256=SHA(target)))
    runs=[]
    setting_reference=None
    noncomparables={'r.S04.DecalIndex.Mode','ready_since_engine_start_ms',
                    'used_physical_mb','peak_used_physical_mb','available_physical_mb'}
    for entry in plan['runs']:
        folder=ROOT/'raw'/entry['name']
        r=READ(folder/'summary.json');meta=READ(folder/'meta.json')
        assert SHA(folder/'summary.json')==entry['summary_sha256']
        assert r['D']==entry['count'] and r['mode']==entry['mode']
        assert r['frames']==600 and r['rebuilds']==0
        if r['mode']==0:
            assert r['C']['mean']==r['D'] and r['C']['max']==r['D']
        else:
            assert r['C']['max']<r['D'] and r['C']['mean']>=r['K']['mean']
        assert not meta['presentation'] and not meta['screenshot']
        assert meta['sample_frames']==600 and meta['additional_warmup']==300
        assert meta['status']=='completed' and meta['exit_code']==0
        assert r['memory']['route_resource_warmup_frames']==1000
        settings={k:v for k,v in READ(folder/'effective-settings.json').items() if k not in noncomparables}
        if setting_reference is None: setting_reference=settings
        assert settings==setting_reference, f'Settings mismatch: {entry["name"]}'
        artifacts=READ(folder/'artifacts.json')
        assert [x['Hash'].lower() for x in artifacts]==[x['sha256'] for x in plan['artifacts']]
        runs.append(dict(run=entry['name'],count=r['D'],mode=r['mode'],repeat=entry['repeat'],
                         fps=r['fps_from_mean_wall'],wall_ms=r['wall_ms']['mean'],
                         wall_p95_ms=r['wall_ms']['p95'],cpu_ms=r['decal_cpu_ms']['mean'],
                         over_16_667=r['over_16_667'],manifest=r['manifest_sha256'],visible=r['K_sha256'],
                         visible_mean=r['K']['mean'],candidates_mean=r['C']['mean']))
    counts=sorted({r['count'] for r in runs})
    assert counts==[65536,131072,262144,524288,1048576]
    assert len({r['visible'] for r in runs})==1, 'Visible trajectory changed with count/mode'
    prefix_checks=[]
    for smaller,larger in zip(counts,counts[1:]):
        a=next(r for r in runs if r['count']==smaller)
        b=next(r for r in runs if r['count']==larger)
        prefix=hashlib.sha256()
        with (ROOT/'raw'/b['run']/'scene-manifest.csv').open('rb') as manifest:
            for _ in range(smaller+1):
                line=manifest.readline()
                assert line, 'Truncated scene manifest'
                prefix.update(line)
        assert prefix.hexdigest()==a['manifest'], 'Common decals changed across sizes'
        prefix_checks.append(dict(smaller=smaller,larger=larger,matching_prefix_sha256=prefix.hexdigest()))
    summaries=[]
    for count in counts:
        subset=[r for r in runs if r['count']==count]
        assert len({r['manifest'] for r in subset})==1, 'Scene changed within size'
        for mode in [0,1]:
            group=[r for r in subset if r['mode']==mode]
            assert sorted(r['repeat'] for r in group)==[1,2,3]
            fps=[r['fps'] for r in group];cpu=[r['cpu_ms'] for r in group]
            summaries.append(dict(count=count,mode=mode,name='Default' if mode==0 else 'BVH',
                                  runs=3,frames_per_run=600,cpu_ms=MEAN(cpu),
                                  cpu_min_ms=min(cpu),cpu_max_ms=max(cpu),
                                  fps=1000/MEAN(r['wall_ms'] for r in group),
                                  fps_min=min(fps),fps_max=max(fps),
                                  mean_wall_ms=MEAN(r['wall_ms'] for r in group),
                                  visible_mean=group[0]['visible_mean'],
                                  over_16_667_mean=MEAN(r['over_16_667'] for r in group)))
    data=dict(scope='Static low-visibility loaded-content scaling; same local view, add remote decal walls.',
              completed_utc=plan['ended_utc'],repeats=3,frames_per_run=600,counts=counts,
              plot_libraries=dict(matplotlib=matplotlib.__version__,numpy=np.__version__),
              aggregation='CPU: arithmetic mean of independent run means. FPS: 1000 / mean of run mean wall intervals. Whiskers: observed run min/max, not confidence intervals.',
              settings=setting_reference,artifacts=plan['artifacts'],engine_checks=engine_checks,
              snapshots=snapshots,
              common_placement_prefixes=prefix_checks,summaries=summaries,runs=runs,
              checks=dict(completed_runs=30,identical_settings=True,identical_binaries=True,
                          matched_placement_per_count=True,common_decals_identical_across_counts=True,
                          identical_visible_trajectory_all_counts=True,
                          sampled_rebuilds=0,all_frames_included=True))
    (OUT/'results.json').write_text(json.dumps(data,indent=2),encoding='utf-8')
    for filename,rows in [('runs.csv',runs),('summary.csv',summaries)]:
        with (OUT/filename).open('w',newline='',encoding='utf-8') as f:
            writer=csv.DictWriter(f,fieldnames=list(rows[0]));writer.writeheader();writer.writerows(rows)
    plt.rcParams.update({'font.family':'DejaVu Sans','font.size':10,'axes.titlesize':13,
                         'axes.labelsize':10,'axes.spines.top':False,'axes.spines.right':False,
                         'axes.edgecolor':'#999999','axes.labelcolor':'#333333',
                         'xtick.color':'#555555','ytick.color':'#555555',
                         'svg.fonttype':'none','pdf.fonttype':42})
    def chart(ax,metric):
        for mode,label,color,marker in [(0,'Default','#333333','o'),(1,'BVH','#27639b','s')]:
            rows=[r for r in summaries if r['mode']==mode]
            x=np.array([r['count'] for r in rows],dtype=float)
            y=np.array([r['cpu_ms'] if metric=='cpu' else r['fps'] for r in rows])
            lo=np.array([r['cpu_min_ms'] if metric=='cpu' else r['fps_min'] for r in rows])
            hi=np.array([r['cpu_max_ms'] if metric=='cpu' else r['fps_max'] for r in rows])
            ax.errorbar(x,y,yerr=np.maximum(0,np.vstack([y-lo,hi-y])),label=label,
                        color=color,marker=marker,markersize=4.5,linewidth=1.7,
                        capsize=3,elinewidth=.9,zorder=3)
            endpoint=f'{y[-1]:.3f} ms' if metric=='cpu' and mode==1 else (f'{y[-1]:.1f} ms' if metric=='cpu' else f'{y[-1]:.0f} FPS')
            ax.annotate(endpoint,(x[-1],y[-1]),xytext=(-5,12),textcoords='offset points',
                        ha='right',fontsize=9,color=color)
        ax.set(xlabel='Loaded decals',ylabel='Decal CPU work (ms)' if metric=='cpu' else 'Frame rate (FPS)',
               title='CPU cost' if metric=='cpu' else 'Frame rate',xlim=(0,1120000),ylim=(0,None))
        ax.set_xticks([0,262144,524288,786432,1048576])
        ax.xaxis.set_major_formatter(FuncFormatter(lambda x,pos:f'{x/1024:,.0f}K' if x else '0'))
        ax.set_ylim(0,ax.get_ylim()[1]*1.08)
        ax.grid(axis='y',color='#e9e9e9',linewidth=.6,zorder=0)
        if metric=='fps':
            ax.axhline(60,color='#aaaaaa',linestyle=':',linewidth=.8,zorder=1)
            ax.text(.80,64,'60 FPS',transform=ax.get_yaxis_transform(),ha='right',va='bottom',
                    color='#888888',fontsize=8)
        ax.legend(frameon=metric=='fps',facecolor='white',edgecolor='none',framealpha=.95,
                  loc='upper left' if metric=='cpu' else 'lower left')
        ax.text(1,-.19,'K = 1,024 decals',transform=ax.transAxes,ha='right',fontsize=8,color='#777777')
    foot='3 independent runs per point · 600 frames/run · whiskers: run min–max\nD3D12 · 1920 × 1080 · static scene · no recording'
    for metric in ['cpu','fps']:
        fig,ax=plt.subplots(figsize=(7.2,4.6))
        chart(ax,metric)
        fig.subplots_adjust(left=.12,right=.97,top=.89,bottom=.28)
        fig.text(.12,.045,foot,fontsize=8,color='#666666',linespacing=1.6)
        for extension in ['png','svg','pdf']:
            fig.savefig(OUT/f'scalability-{metric}.{extension}',dpi=200,facecolor='white')
        plt.close(fig)
    fig,axes=plt.subplots(1,2,figsize=(12,4.5))
    chart(axes[0],'cpu');chart(axes[1],'fps')
    fig.subplots_adjust(left=.06,right=.98,top=.89,bottom=.28,wspace=.26)
    fig.text(.06,.04,foot,fontsize=8,color='#666666',linespacing=1.6)
    fig.savefig(OUT/'scalability-comparison.png',dpi=200,facecolor='white');plt.close(fig)
    table='| Decals | Default CPU (ms) | BVH CPU (ms) | Default FPS | BVH FPS |\n|---:|---:|---:|---:|---:|\n'
    for count in counts:
        a,b=[r for r in summaries if r['count']==count]
        table+=f"| {count:,} | {a['cpu_ms']:.3f} | {b['cpu_ms']:.3f} | {a['fps']:.1f} | {b['fps']:.1f} |\n"
    report=f'''# Decal scalability

{table}
![CPU cost](scalability-cpu.png)

![Frame rate](scalability-fps.png)

Three independent runs per size and mode; 600 sampled frames per run after a 1,000-frame route warmup and 300 extra warmup frames. The million-decal point is remeasured in this matrix. These results are separate from the earlier single-run demonstration.

CPU values average independent run means of invalidation + Prepare + visibility + stage work. FPS is 1,000 divided by the mean wall-clock tick interval across runs, not monitor refresh. Whiskers show observed run min/max; they are not confidence intervals. No sampled frames were discarded. Run order alternates modes and varies size order across repeats; all 30 runs are sequential. No HUD, recording, oracle, or screenshots during measurement.

Win64 Development Editor, D3D12, 1920×1080; i9-13980HX / RTX 4080 Laptop. Quality 3, Lumen/VSM off, no VSync, frame cap, or dynamic resolution. Identical Renderer/project binaries and settings throughout. Placement matches within each size, and every run has the same visible-count trajectory. No sampled rebuilds. Full settings, hashes and checks: [results.json](results.json).

Default is Mode0 (original linear scan); BVH is Mode1. Metric recording is enabled equally for both.

Only the loaded remote population grows; 128 local decals, camera samples, seed and material rules remain fixed. Remote walls each hold up to 4,096 real components. This measures a deliberately favorable static low-visibility workload. It does not measure all-visible, dynamic-update, loading or production-capacity scaling. CPU work time is not CPU utilization or total frame time; the FPS curve also reflects other frame costs.

[Run means](runs.csv) · [Summary](summary.csv) · [CPU SVG](scalability-cpu.svg) · [FPS SVG](scalability-fps.svg) · [CPU PDF](scalability-cpu.pdf) · [FPS PDF](scalability-fps.pdf)

Reproduce from the engine checkout:

```powershell
python skill/research/topics/S-04/implementation/d-decal-scale-run/scripts/scalability.py --powershell pwsh
python skill/research/topics/S-04/implementation/d-decal-scale-run/scripts/plot_scalability.py
```

Existing completed runs are verified and reused. Raw per-frame logs remain in `../raw/scaling-*`; the matrix and per-process output are in `plan.json` and `logs/`. Individual runs use the existing `scripts/run.ps1` and validation. Engine source and Build.cs files were not changed.

The measured project DLL, project source and collection scripts are preserved in `frozen/`. Renderer identity and unchanged-source checks are recorded by hash.
'''
    (OUT/'README.md').write_text(report,encoding='utf-8')
    print(table)
    print('30 runs validated; PNG, SVG, PDF, CSV and JSON saved.')

if __name__=='__main__':
    main()
