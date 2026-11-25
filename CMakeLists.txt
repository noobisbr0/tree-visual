cmake_minimum_required(VERSION 3.21)
project(TreeVisual LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Quick Qml)
qt_standard_project_setup()
set(TREE_CORE_SOURCES
    src/core/treecontroller.cpp
    src/core/treecontroller.h
    src/core/btree.cpp
)

qt_add_executable(TreeVisual src/app/main.cpp ${TREE_CORE_SOURCES})
target_include_directories(TreeVisual PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
qt_add_qml_module(TreeVisual URI TreeVisual VERSION 1.0 QML_FILES qml/Main.qml)
set_target_properties(TreeVisual PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
target_link_libraries(TreeVisual PRIVATE Qt6::Quick Qt6::Qml)

qt_add_executable(TreeVisualUiCapture EXCLUDE_FROM_ALL scripts/ui_capture.cpp ${TREE_CORE_SOURCES})
target_include_directories(TreeVisualUiCapture PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
qt_add_resources(TreeVisualUiCapture ui_capture_qml PREFIX "/" FILES qml/Main.qml)
target_link_libraries(TreeVisualUiCapture PRIVATE Qt6::Quick Qt6::Qml)

qt_add_executable(TreeVisualSmoke EXCLUDE_FROM_ALL scripts/controller_smoke.cpp ${TREE_CORE_SOURCES})
target_include_directories(TreeVisualSmoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
target_link_libraries(TreeVisualSmoke PRIVATE Qt6::Core)

qt_add_executable(TreapTraceViewer EXCLUDE_FROM_ALL scripts/treap_trace_viewer.cpp ${TREE_CORE_SOURCES})
target_include_directories(TreapTraceViewer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
target_link_libraries(TreapTraceViewer PRIVATE Qt6::Core Qt6::Gui)
