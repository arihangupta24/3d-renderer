cmake_minimum_required(VERSION 3.16)
project(CPP3DRenderer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ENABLE_QT   "Build Qt viewer"   ON)
option(ENABLE_SFML "Build SFML viewer/cli" ON)

# ----- core library (no GUI deps)
add_library(core
        src/core/Math.h
        src/core/Mesh.h
        src/core/Geometry.h
        src/core/ObjLoader.h  src/core/ObjLoader.cpp
        src/core/Camera.h
        src/core/Renderer.h   src/core/Renderer.cpp
)
target_include_directories(core PUBLIC src)

# ----- SFML (optional; supports 2.x or 3.x)
set(SFML_FOUND FALSE)
if (ENABLE_SFML)
    # Try SFML 3 first (Homebrew on macOS installs 3.x)
    find_package(SFML 3 QUIET COMPONENTS Graphics Window System)
    if (SFML_FOUND)
        set(SFML_LIBS SFML::Graphics SFML::Window SFML::System)
    else()
        # Fall back to SFML 2.x (Ubuntu apt installs 2.6)
        find_package(SFML 2 QUIET COMPONENTS graphics window system)
        if (SFML_FOUND)
            set(SFML_LIBS sfml-graphics sfml-window sfml-system)
        endif()
    endif()
endif()

# ----- Qt (optional; we only use Widgets)
set(QT_FOUND FALSE)
if (ENABLE_QT)
    find_package(QT NAMES Qt6 Qt5 QUIET COMPONENTS Widgets)
    if (QT_FOUND)
        find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)
    endif()
endif()

# ----- apps
# CLI (needs SFML for image saving)
if (SFML_FOUND)
    add_executable(render-cli src/apps/render_cli.cpp)
    target_link_libraries(render-cli PRIVATE core ${SFML_LIBS})
    target_include_directories(render-cli PRIVATE src)
endif()

# SFML viewer (if you keep it)
if (SFML_FOUND)
    add_executable(render-gui src/apps/render_gui.cpp)
    target_link_libraries(render-gui PRIVATE core ${SFML_LIBS})
    target_include_directories(render-gui PRIVATE src)
endif()

# Qt viewer
if (QT_FOUND)
    add_executable(render-qt src/apps/render_qt.cpp)
    target_link_libraries(render-qt PRIVATE core Qt${QT_VERSION_MAJOR}::Widgets)
    target_include_directories(render-qt PRIVATE src)
    if (APPLE)
        # Better runtime lookup of frameworks
        set_target_properties(render-qt PROPERTIES
                MACOSX_BUNDLE YES
                BUILD_WITH_INSTALL_RPATH YES
                INSTALL_RPATH "@executable_path/../Frameworks"
        )
    endif()
endif()

# Friendly messages when things are missing
if (ENABLE_SFML AND NOT SFML_FOUND)
    message(STATUS "SFML not found (2.x or 3.x). Skipping SFML targets (render-gui, render-cli).")
endif()
if (ENABLE_QT AND NOT QT_FOUND)
    message(STATUS "Qt (Widgets) not found. Skipping render-qt.")
endif()
