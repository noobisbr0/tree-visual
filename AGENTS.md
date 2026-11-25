# Repository Guidelines

## Project Structure

- `src/core/` contains the C++ tree model, operations, layout snapshots, and animation frames in `treecontroller.*` and `btree.cpp`.
- `src/app/main.cpp` starts the Qt application and registers the QML-facing controller.
- `qml/Main.qml` contains the Qt Quick interface, canvas, controls, dialogs, and animations.
- `scripts/` contains backend smoke checks, UI checks, and diagnostic helper programs.
- `CMakeLists.txt` defines the application, helper targets, include paths, and QML module.
- `README.md` documents the layout and build workflow.
- `build/` is generated output. Do not edit or commit generated files.
- `task.txt`, `task2.txt`, and `TODO` describe requested features and follow-up work.

## Build and Verification

Configure with Qt 6 and Ninja:

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/gcc_64
```

Build the application:

```sh
cmake --build build -j2
```

Run it locally:

```sh
./build/bin/TreeVisual
```

Run the backend smoke checks and UI checks:

```sh
./scripts/check_controller.py
./scripts/check_ui.py --build
```

After C++ or QML changes, rebuild before submitting. Manually exercise tree creation, insertion, deletion, balancing, rotations, split/merge, splay, conversion, zoom, scrolling, and animation controls.

## Coding Style

Use readable C++20 and Qt code with four-space indentation. Keep Qt types and signals idiomatic. Use camelCase for methods and properties, PascalCase for classes, and descriptive state names.

In QML, use four-space indentation, camelCase ids and properties, and keep UI logic close to the component it controls. Preserve stable node and edge identifiers used by animation frames.

## Tests and Changes

There is no dedicated automated test framework. Put new regression tests or diagnostic programs under `scripts/` until a test framework is introduced. Keep generated files and unrelated formatting changes out of commits.

Use imperative commit subjects. Pull requests should describe the behavioral change, affected files, verification commands, and any visible UI or animation changes.
