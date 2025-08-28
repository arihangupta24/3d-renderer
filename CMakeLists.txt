cmake_minimum_required(VERSION 3.15)
project(ThreeDRenderer LANGUAGES CXX)

# ---- C++ + config ----
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Release or Debug" FORCE)
endif()

option(ENABLE_QT "Build Qt viewer (Qt5/Qt6 Widgets)" ON)

# ---- core library (ONE definition) ----
add_library(core
        src/core/Math.h
        src/core/Mesh.h
        src/core/Geometry.h
        src/core/ObjLoader.h  src/core/ObjLoader.cpp
        src/core/Camera.h
        src/core/Renderer.h   src/core/Renderer.cpp
        src/core/Image.h      src/core/Image.cpp
)
target_include_directories(core PUBLIC src)

if(MSVC)
    target_compile_options(core PRIVATE /W4 /permissive- $<$<CONFIG:Release>:/O2>)
    target_compile_definitions(core PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(core PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter)
    target_compile_options(core PRIVATE $<$<CONFIG:Release>:-O3 -ffast-math -fno-omit-frame-pointer>)
endif()

# ---- render-to-file (CLI) ----
# Make sure you actually have this file: src/apps/render-to-file.cpp
add_executable(render-to-file src/apps/render-to-file.cpp)
target_link_libraries(render-to-file PRIVATE core)
add_executable(render-cli ALIAS render-to-file) # back-compat

# ---- render-gui (Qt viewer) ----
if(ENABLE_QT)
    # Accept common filenames; change/add here if yours differs
    set(RENDER_QT_SRC "")
    foreach(candidate
            "${CMAKE_SOURCE_DIR}/src/apps/render_qt.cpp"
            "${CMAKE_SOURCE_DIR}/src/apps/render-gui.cpp"
            "${CMAKE_SOURCE_DIR}/src/apps/render_gui.cpp"
    )
        if(EXISTS "${candidate}")
            set(RENDER_QT_SRC "${candidate}")
            break()
        endif()
    endforeach()

    if(RENDER_QT_SRC)
        set(CMAKE_AUTOMOC ON)
        find_package(Qt6 QUIET COMPONENTS Widgets)
        if(Qt6_FOUND)
            add_executable(render-gui "${RENDER_QT_SRC}")
            target_include_directories(render-gui PRIVATE src)
            target_link_libraries(render-gui PRIVATE core Qt6::Widgets)
            add_executable(render-qt ALIAS render-gui)
        else()
            find_package(Qt5 QUIET COMPONENTS Widgets)
            if(Qt5_FOUND)
                add_executable(render-gui "${RENDER_QT_SRC}")
                target_include_directories(render-gui PRIVATE src)
                target_link_libraries(render-gui PRIVATE core Qt5::Widgets)
                add_executable(render-qt ALIAS render-gui)
            else()
                message(WARNING "Qt not found; skipping render-gui target.")
            endif()
        endif()
    else()
        message(WARNING "No GUI source found in src/apps; skipping render-gui.")
    endif()
endif()

