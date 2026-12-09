#!/usr/bin/env python3
"""Compare synchronous Qt Quick frame throughput using two QML revisions.

Example: ./scripts/benchmark_fps.py --baseline /tmp/old-Main.qml --nodes 511
The default baseline is HEAD:qml/Main.qml. Results include input processing and
window capture, without display synchronization; they are not display FPS.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
INJECTION = '''
    function benchmarkPrepare(mode) {
        fitCanvas()
        fitTimer.stop()
        fitGeometryTimer.stop()
        fitCenterTimer.stop()
        fitInProgress = false
        cameraChanging = true
        cameraStableTimer.stop()
        if (mode === "scroll") {
            zoomAt(3, canvas.width / 2, canvas.height / 2)
            applyPendingZoomCamera()
        }
    }
    function benchmarkStep(mode, step) {
        if (mode === "zoom") {
            zoomAt(step % 2 === 0 ? 1.015 : 1 / 1.015,
                   canvas.width / 2, canvas.height / 2)
            applyPendingZoomCamera()
        } else {
            canvas.contentX += step % 2 === 0 ? 35 : -35
            canvas.contentY += step % 2 === 0 ? 12 : -12
        }
    }
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', type=Path, help='previous Main.qml (default: git HEAD)')
    parser.add_argument('--nodes', type=int, default=511)
    parser.add_argument('--frames', type=int, default=80)
    parser.add_argument('--runs', type=int, default=3)
    parser.add_argument('--platform', default='offscreen')
    parser.add_argument('--backend', default='software')
    parser.add_argument('--skip-build', action='store_true')
    args = parser.parse_args()
    if not args.skip_build:
        subprocess.run(['cmake', '--build', 'build', '--target', 'TreeVisualFpsBenchmark', '-j2'], cwd=ROOT, check=True)
    original = args.baseline.read_text() if args.baseline else subprocess.check_output(
        ['git', 'show', 'HEAD:qml/Main.qml'], cwd=ROOT, text=True)
    versions = [('baseline', original), ('current', (ROOT / 'qml/Main.qml').read_text())]
    env = os.environ.copy()
    env['QT_QPA_PLATFORM'] = args.platform
    env['QT_QUICK_BACKEND'] = args.backend
    with tempfile.TemporaryDirectory(prefix='treevisual-fps-') as tmp:
        for name, content in versions:
            if content.count('    id: app\n') != 1:
                raise ValueError(f'{name}: ApplicationWindow id not found')
            Path(tmp, f'{name}.qml').write_text(content.replace('    id: app\n', '    id: app\n' + INJECTION, 1))
        print(f'platform={args.platform} backend={args.backend} nodes={args.nodes}', flush=True)
        for mode in ('zoom', 'scroll'):
            for run in range(args.runs):
                # Alternate order to reduce systematic warm-up bias.
                for name, _ in versions[::1 if run % 2 == 0 else -1]:
                    result = subprocess.run([str(ROOT / 'build/TreeVisualFpsBenchmark'), str(Path(tmp, f'{name}.qml')),
                                             str(args.nodes), mode, str(args.frames)], env=env, text=True,
                                            stdout=subprocess.PIPE, check=True)
                    print(f'{name} run={run + 1} {result.stdout.strip()}', flush=True)


if __name__ == '__main__':
    main()
