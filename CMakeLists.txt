cmake_minimum_required(VERSION 3.21)
project(TreeVisual LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(EXISTS "/nix/store")
    file(GLOB TREE_NIX_QT6_BASE_CONFIGS CONFIGURE_DEPENDS
         "/nix/store/*-qtbase-6*/lib/cmake/Qt6/Qt6Config.cmake")
    if(TREE_NIX_QT6_BASE_CONFIGS)
        list(GET TREE_NIX_QT6_BASE_CONFIGS 0 TREE_NIX_QT6_BASE_CONFIG)
        string(REGEX MATCH "-qtbase-([0-9]+\\.[0-9]+\\.[0-9]+)" TREE_NIX_QT6_VERSION_MATCH
               "${TREE_NIX_QT6_BASE_CONFIG}")
        set(TREE_NIX_QT6_VERSION "${CMAKE_MATCH_1}")
        file(GLOB TREE_NIX_QT6_DECLARATIVE_CONFIGS CONFIGURE_DEPENDS
             "/nix/store/*-qtdeclarative-${TREE_NIX_QT6_VERSION}/lib/cmake/Qt6/Qt6Config.cmake")
        if(NOT TREE_NIX_QT6_DECLARATIVE_CONFIGS)
            file(GLOB TREE_NIX_QT6_DECLARATIVE_CONFIGS CONFIGURE_DEPENDS
                 "/nix/store/*-qtdeclarative-${TREE_NIX_QT6_VERSION}/lib/cmake/Qt6Quick/Qt6QuickConfig.cmake")
        endif()
        if(TREE_NIX_QT6_DECLARATIVE_CONFIGS)
            list(GET TREE_NIX_QT6_DECLARATIVE_CONFIGS 0 TREE_NIX_QT6_DECLARATIVE_CONFIG)
            get_filename_component(TREE_NIX_QT6_BASE_CMAKE_DIR
                                   "${TREE_NIX_QT6_BASE_CONFIG}" DIRECTORY)
            get_filename_component(TREE_NIX_QT6_BASE_PREFIX
                                   "${TREE_NIX_QT6_BASE_CMAKE_DIR}/../../.." ABSOLUTE)
            get_filename_component(TREE_NIX_QT6_DECLARATIVE_CMAKE_DIR
                                   "${TREE_NIX_QT6_DECLARATIVE_CONFIG}" DIRECTORY)
            get_filename_component(TREE_NIX_QT6_DECLARATIVE_PREFIX
                                   "${TREE_NIX_QT6_DECLARATIVE_CMAKE_DIR}/../../.." ABSOLUTE)
            list(PREPEND CMAKE_PREFIX_PATH "${TREE_NIX_QT6_BASE_PREFIX}"
                 "${TREE_NIX_QT6_DECLARATIVE_PREFIX}")
        endif()
    endif()
    file(GLOB TREE_NIX_OPENGL_INCLUDE_DIRS CONFIGURE_DEPENDS
         "/nix/store/*-libglvnd-*-dev/include")
    file(GLOB TREE_NIX_OPENGL_LIBRARIES CONFIGURE_DEPENDS
         "/nix/store/*-libglvnd-*/lib/libOpenGL.so"
         "/nix/store/*-libglvnd-*/lib/libGLX.so")
    if(TREE_NIX_OPENGL_INCLUDE_DIRS)
        list(GET TREE_NIX_OPENGL_INCLUDE_DIRS 0 TREE_NIX_OPENGL_INCLUDE_DIR)
        set(OPENGL_INCLUDE_DIR "${TREE_NIX_OPENGL_INCLUDE_DIR}" CACHE PATH "" FORCE)
        set(OPENGL_GLX_INCLUDE_DIR "${TREE_NIX_OPENGL_INCLUDE_DIR}" CACHE PATH "" FORCE)
    endif()
    foreach(TREE_NIX_OPENGL_LIBRARY IN LISTS TREE_NIX_OPENGL_LIBRARIES)
        execute_process(COMMAND readelf -h "${TREE_NIX_OPENGL_LIBRARY}"
                        OUTPUT_VARIABLE TREE_NIX_OPENGL_HEADER ERROR_QUIET)
        if(TREE_NIX_OPENGL_HEADER MATCHES "Class:[ ]+ELF64")
            if(TREE_NIX_OPENGL_LIBRARY MATCHES "/libOpenGL\\.so$")
                set(OPENGL_opengl_LIBRARY "${TREE_NIX_OPENGL_LIBRARY}" CACHE FILEPATH "" FORCE)
            elseif(TREE_NIX_OPENGL_LIBRARY MATCHES "/libGLX\\.so$")
                set(OPENGL_glx_LIBRARY "${TREE_NIX_OPENGL_LIBRARY}" CACHE FILEPATH "" FORCE)
            endif()
        endif()
    endforeach()
endif()

find_package(Qt6 QUIET COMPONENTS Quick Qml)
if(Qt6_FOUND)
    set(TREE_QT_MAJOR 6)
    qt_standard_project_setup()
    if(COMMAND qt_policy)
        qt_policy(SET QTP0001 NEW)
        qt_policy(SET QTP0004 NEW)
    endif()
else()
    find_package(Qt5 REQUIRED COMPONENTS Quick Qml)
    set(TREE_QT_MAJOR 5)
    set(CMAKE_AUTOMOC ON)
endif()
if(Qt6_FOUND AND Qt6Qml_DIR)
    get_filename_component(TREE_QT_DECLARATIVE_CMAKE_DIR "${Qt6Qml_DIR}" ABSOLUTE)
    get_filename_component(TREE_QT_DECLARATIVE_PREFIX
                           "${TREE_QT_DECLARATIVE_CMAKE_DIR}/../../.." ABSOLUTE)
    set(TREE_QML_IMPORT_PATH "${TREE_QT_DECLARATIVE_PREFIX}/lib/qt-6/qml")
endif()
set(TREE_CORE_SOURCES
    src/core/treecontroller.cpp
    src/core/treecontroller_binary.cpp
    src/core/treecontroller_avl.cpp
    src/core/treecontroller_rb.cpp
    src/core/treecontroller_treap.cpp
    src/core/treecontroller_splay.cpp
    src/core/treecontroller_frames.cpp
    src/core/treecontroller_animation.cpp
    src/core/treecontroller_operations.cpp
    src/core/treecontroller_playback.cpp
    src/core/treecontroller.h
    src/core/treecontroller_btree.cpp
    src/core/treecontroller_btree_layout.cpp
)

if(TREE_QT_MAJOR EQUAL 6)
    qt_add_executable(TreeVisual src/app/main.cpp ${TREE_CORE_SOURCES})
    qt_add_qml_module(TreeVisual URI TreeVisual VERSION 1.0 QML_FILES qml/Main.qml)
else()
    qt5_add_resources(TREE_VISUAL_QML_RESOURCES qml/treevisual.qrc)
    add_executable(TreeVisual src/app/main.cpp ${TREE_CORE_SOURCES} ${TREE_VISUAL_QML_RESOURCES})
endif()
target_include_directories(TreeVisual PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
if(TREE_QML_IMPORT_PATH)
    target_compile_definitions(TreeVisual PRIVATE TREE_QML_IMPORT_PATH="${TREE_QML_IMPORT_PATH}")
endif()
set_target_properties(TreeVisual PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
target_link_libraries(TreeVisual PRIVATE Qt${TREE_QT_MAJOR}::Quick Qt${TREE_QT_MAJOR}::Qml)

if(TREE_QT_MAJOR EQUAL 6)
    qt_add_executable(TreeVisualUiCapture EXCLUDE_FROM_ALL scripts/ui_capture.cpp ${TREE_CORE_SOURCES})
else()
    qt5_add_resources(TREE_CAPTURE_QML_RESOURCES qml/treevisual.qrc)
    add_executable(TreeVisualUiCapture EXCLUDE_FROM_ALL scripts/ui_capture.cpp ${TREE_CORE_SOURCES}
                   ${TREE_CAPTURE_QML_RESOURCES})
endif()
target_include_directories(TreeVisualUiCapture PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
if(TREE_QML_IMPORT_PATH)
    target_compile_definitions(TreeVisualUiCapture PRIVATE TREE_QML_IMPORT_PATH="${TREE_QML_IMPORT_PATH}")
endif()
if(TREE_QT_MAJOR EQUAL 6)
    qt_add_resources(TreeVisualUiCapture ui_capture_qml PREFIX "/" FILES qml/Main.qml)
endif()
target_link_libraries(TreeVisualUiCapture PRIVATE Qt${TREE_QT_MAJOR}::Quick Qt${TREE_QT_MAJOR}::Qml)

add_executable(TreeVisualSmoke EXCLUDE_FROM_ALL scripts/controller_smoke.cpp ${TREE_CORE_SOURCES})
target_include_directories(TreeVisualSmoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
target_link_libraries(TreeVisualSmoke PRIVATE Qt${TREE_QT_MAJOR}::Core)

add_executable(TreapTraceViewer EXCLUDE_FROM_ALL scripts/treap_trace_viewer.cpp ${TREE_CORE_SOURCES})
target_include_directories(TreapTraceViewer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
target_link_libraries(TreapTraceViewer PRIVATE Qt${TREE_QT_MAJOR}::Core Qt${TREE_QT_MAJOR}::Gui)

add_executable(TreeVisualFpsBenchmark EXCLUDE_FROM_ALL scripts/fps_benchmark.cpp ${TREE_CORE_SOURCES})
target_include_directories(TreeVisualFpsBenchmark PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/core")
if(TREE_QML_IMPORT_PATH)
    target_compile_definitions(TreeVisualFpsBenchmark PRIVATE TREE_QML_IMPORT_PATH="${TREE_QML_IMPORT_PATH}")
endif()
target_link_libraries(TreeVisualFpsBenchmark PRIVATE Qt${TREE_QT_MAJOR}::Quick Qt${TREE_QT_MAJOR}::Qml)
