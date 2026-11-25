#!/usr/bin/env python3
"""Static UI regression checks for the Tree Visualizer QML layout.

The script intentionally checks layout invariants that caused previous regressions:
responsive header flow, mutually exclusive catalog/detail views, and a padded
scrollable canvas.
"""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
QML = ROOT / "qml" / "Main.qml"


def fail(message: str) -> None:
    print(f"FAIL: {message}")
    raise SystemExit(1)


text = QML.read_text(encoding="utf-8")
checks = {
    "responsive header": "header: Rectangle" in text and "RowLayout { visible: detailTreeId === 0" in text,
    "detail action bar": "Flickable { visible: detailTreeId > 0" in text and "id: actionRow" in text,
    "padded canvas": "contentWidth: requiredContentWidth()" in text and "canvasPadding" in text,
    "padded canvas height": "contentHeight: requiredContentHeight()" in text and "canvasPadding" in text,
    "catalog/detail isolation": "visible: detailTreeId === 0; x: catalogCardX(index)" in text,
    "split overlay requires two trees": "splitHasTwoTrees()" in text and "ctl.splitPivot !== \"\"" in text,
    "stable node model": "model: visualNodes" in text,
    "stable edge model": "model: visualEdges" in text,
    "touchpad pinch": "PinchHandler" in text and "zoomAt(factor" in text,
    "touchpad rotation disabled": "minimumRotation: 0" in text and "maximumRotation: 0" in text,
    "visible dense edges": "Math.max(1.8, 2.4 * treeScale())" in text,
    "card context menu": "acceptedButtons: Qt.LeftButton | Qt.RightButton" in text and "Преобразовать в другой тип" in text,
    "B-tree key selection": "property string pageKey" in text and "Удалить ключ" in text,
    "B-tree conversion degree": "targetDegree" in text and "Минимальная степень t" in text,
    "theme palette": "button: darkTheme" in text and "highlightedText" in text,
}
for name, passed in checks.items():
    if not passed:
        fail(name)
    print(f"PASS: {name}")

if "--build" in sys.argv:
    result = subprocess.run(["cmake", "--build", "build", "-j2"], cwd=ROOT)
    if result.returncode:
        fail("cmake build")
    print("PASS: cmake build")

if "--capture" in sys.argv:
    result = subprocess.run(["cmake", "--build", "build", "--target", "TreeVisualUiCapture", "-j2"], cwd=ROOT)
    if result.returncode:
        fail("UI capture target build")
    capture_dir = Path(os.environ.get("TREE_VISUAL_CAPTURE_DIR", "/tmp/treevisual-ui"))
    import_path = os.environ.get(
        "QML_IMPORT_PATH",
        "/nix/store/44pw8bw5ada58qp39nrrncj572cw12f2-qtdeclarative-6.11.1/lib/qt-6/qml",
    )
    environment = os.environ.copy()
    environment.update({"QT_QPA_PLATFORM": "offscreen", "QT_QUICK_BACKEND": "software", "QML_IMPORT_PATH": import_path})
    result = subprocess.run([str(ROOT / "build" / "TreeVisualUiCapture"), str(capture_dir)], cwd=ROOT, env=environment, timeout=40)
    if result.returncode:
        fail("UI capture")
    print(f"PASS: UI capture in {capture_dir}")
