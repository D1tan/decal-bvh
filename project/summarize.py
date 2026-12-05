"""Recompute the published scalability statistics without an Unreal checkout."""
import argparse
import csv
import json
import math
import statistics
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


def summarize(rows):
    result = []
    for count, mode in sorted({(int(r['count']), int(r['mode'])) for r in rows}):
        group = [r for r in rows if int(r['count']) == count and int(r['mode']) == mode]
        if sorted(int(r['repeat']) for r in group) != [1, 2, 3]:
            raise ValueError(f'Expected three independent repeats: count={count}, mode={mode}')
        cpu = [float(r['cpu_ms']) for r in group]
        wall = [float(r['wall_ms']) for r in group]
        fps = [float(r['fps']) for r in group]
        if not all(math.isfinite(x) and x > 0 for x in cpu + wall + fps):
            raise ValueError('Run means must be finite and positive')
        if not all(math.isclose(f, 1000 / w, rel_tol=1e-10) for f, w in zip(fps, wall)):
            raise ValueError('Run FPS disagrees with its wall-clock interval')
        result.append(dict(count=count, mode=mode, cpu_ms=statistics.fmean(cpu),
                           cpu_min_ms=min(cpu), cpu_max_ms=max(cpu),
                           fps=1000 / statistics.fmean(wall), fps_min=min(fps), fps_max=max(fps)))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runs', type=Path, default=REPO / 'assets/scalability-runs.csv')
    parser.add_argument('--reference', type=Path, default=REPO / 'assets/scalability-results.json')
    args = parser.parse_args()
    with args.runs.open(encoding='utf-8-sig', newline='') as handle:
        rows = list(csv.DictReader(handle))
    actual = summarize(rows)
    reference = json.loads(args.reference.read_text(encoding='utf-8'))['summaries']
    expected = {(r['count'], r['mode']): r for r in reference}
    if len(rows) != 30 or len(actual) != 10 or set(expected) != {(r['count'], r['mode']) for r in actual}:
        raise ValueError('Expected the published five-size, two-mode, three-repeat matrix')
    for row in actual:
        for key, value in row.items():
            if key not in ['count', 'mode'] and not math.isclose(value, expected[row['count'], row['mode']][key], rel_tol=1e-10, abs_tol=1e-12):
                raise ValueError(f'Published result mismatch: {row["count"]}/{row["mode"]}/{key}')
    writer = csv.DictWriter(sys.stdout, fieldnames=list(actual[0]), lineterminator='\n')
    writer.writeheader()
    writer.writerows(actual)
    print('Verified 30 run means against all 10 published summary rows.', file=sys.stderr)


if __name__ == '__main__':
    main()
