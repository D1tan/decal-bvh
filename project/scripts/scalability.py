"""Sequential, reproducible scaling matrix. Never run GPU/CPU benchmarks in parallel."""
import argparse, datetime, hashlib, json, os, subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'scalability'
PLAN = OUT / 'plan.json'
READ = lambda p: json.loads(p.read_text(encoding='utf-8-sig'))
SHA = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
NOW = lambda: datetime.datetime.now(datetime.timezone.utc).isoformat()

def save(plan):
    tmp = PLAN.with_suffix('.tmp')
    tmp.write_text(json.dumps(plan, indent=2), encoding='utf-8')
    tmp.replace(PLAN)

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--powershell', required=True)
    args = parser.parse_args()
    OUT.mkdir(exist_ok=True)
    (OUT / 'logs').mkdir(exist_ok=True)
    if PLAN.exists():
        plan = READ(PLAN)
    else:
        order = [[65536,524288,131072,1048576,262144],
                 [262144,1048576,65536,131072,524288],
                 [131072,262144,524288,65536,1048576]]
        runs = []
        for repeat, counts in enumerate(order, 1):
            for i, count in enumerate(counts):
                for mode in ([0,1] if (repeat+i)%2 else [1,0]):
                    runs.append(dict(name=f'scaling-d{count}-r{repeat:02d}-m{mode}',
                                     count=count, mode=mode, repeat=repeat, status='pending'))
        engine = ROOT.parents[5]
        demo = ROOT.parent / 'd-decal-run/S04DecalDemo'
        artifacts = [engine/'Engine/Binaries/Win64/UnrealEditor-Renderer.dll',
                     demo/'Binaries/Win64/UnrealEditor-S04DecalDemo.dll',
                     demo/'Source/S04DecalDemo/S04DecalScaleScene.cpp']
        plan = dict(status='running', created_utc=NOW(), samples=600, additional_warmup=300,
                    route_warmup=1000, runs=runs,
                    artifacts=[dict(path=str(p),sha256=SHA(p)) for p in artifacts],
                    method='Three independent processes per count/mode, sequential balanced mode order; no recording or HUD.')
        save(plan)
    for artifact in plan['artifacts']:
        assert SHA(Path(artifact['path'])) == artifact['sha256'], 'Active artifact changed'
    env = dict(os.environ)
    env.pop('PSModulePath', None)
    try:
        for index, run in enumerate(plan['runs'], 1):
            folder = ROOT / 'raw' / run['name']
            if run['status'] == 'completed':
                assert SHA(folder/'summary.json') == run['summary_sha256']
                continue
            assert not folder.exists(), f'Preserved incomplete run requires inspection: {folder}'
            run.update(status='running', started_utc=NOW())
            plan['status']='running'
            save(plan)
            print(f"[{index}/{len(plan['runs'])}] START D={run['count']} mode={run['mode']} repeat={run['repeat']}", flush=True)
            command = [args.powershell,'-NoProfile','-File',str(ROOT/'scripts/run.ps1'),
                       '-Mode',str(run['mode']),'-Count',str(run['count']),
                       '-Samples',str(plan['samples']),'-Warmup',str(plan['additional_warmup']),
                       '-Name',run['name']]
            with (OUT/'logs'/f"{run['name']}.log").open('w',encoding='utf-8') as log:
                completed = subprocess.run(command,stdout=log,stderr=subprocess.STDOUT,env=env)
            run.update(exit_code=completed.returncode, ended_utc=NOW())
            if completed.returncode:
                run['status']='failed'
                save(plan)
                raise RuntimeError(f"Failed run: {run['name']}; see scalability/logs")
            summary = READ(folder/'summary.json')
            run.update(status='completed',summary_sha256=SHA(folder/'summary.json'),
                       fps=summary['fps_from_mean_wall'],cpu_ms=summary['decal_cpu_ms']['mean'])
            save(plan)
            print(f"[{index}/{len(plan['runs'])}] DONE {run['fps']:.2f} FPS / {run['cpu_ms']:.6f} ms decal CPU",flush=True)
        plan.update(status='complete', ended_utc=NOW())
        save(plan)
    except BaseException:
        plan.update(status='interrupted_or_failed', updated_utc=NOW())
        save(plan)
        raise

if __name__ == '__main__':
    main()
