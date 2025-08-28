# C++ 3D Wireframe Renderer (OBJ)

Tiny C++17 project that loads a Wavefront **.obj** and renders it as a **wireframe** using pure CPU transforms (no OpenGL/Vulkan).

**Targets**
- `render-cli` — headless renderer that writes a PNG.
- `render-qt`  — interactive Qt viewer with orbit/pan/zoom and FPS HUD *(optional; only if Qt6 is installed and enabled)*.
- `render-gui` — optional SFML viewer *(only if `src/apps/render_gui.cpp` exists)*.

---

## Requirements
- C++17 compiler (GCC ≥ 9 / Clang ≥ 10 / MSVC ≥ 2019)
- CMake ≥ 3.15
- **Qt6 Widgets** *(only for `render-qt`)*  
  - Linux: `qt6-base-dev`  
  - macOS (Homebrew): `qt`  
  - Windows (MSYS2): `mingw-w64-x86_64-qt6-base`
- *(Optional)* SFML 2.6 dev headers for a separate SFML viewer  
  - Linux: `libsfml-dev`  
  - macOS (Homebrew): `sfml`  
  - Windows (MSYS2): `mingw-w64-x86_64-sfml`

---

## Build & Run

> Always run commands from the **project root** (folder with `CMakeLists.txt`, `src/`, `assets/`).

### Linux / WSL (Ubuntu/Debian)

```bash
# install deps
sudo apt update
sudo apt install -y g++ cmake qt6-base-dev            # Qt viewer
# (optional) sudo apt install -y libsfml-dev           # SFML viewer if you add src/apps/render_gui.cpp

# configure
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_QT=ON

# build everything (or specific targets)
cmake --build build -j
# or: cmake --build build -j --target render-cli
# or: cmake --build build -j --target render-qt
```

**Run**
```bash
# CLI (writes a PNG)
./build/render-cli assets/cube.obj out.png --size 1200 900 --perspective

# Qt viewer (interactive)
export QT_QPA_PLATFORM=xcb      # WSL tip: avoids Wayland plugin error
./build/render-qt assets/cube.obj
```

### macOS (Homebrew)

```bash
brew install cmake qt
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_QT=ON
cmake --build build -j

# run
./build/render-cli assets/cube.obj out.png --size 1200 900 --perspective
./build/render-qt  assets/cube.obj
```

### Windows (MSYS2 MinGW64 shell)

```bash
pacman -S --needed mingw-w64-x86_64-toolchain mingw-w64-x86_64-cmake mingw-w64-x86_64-qt6-base
cmake -G "MinGW Makefiles" -S . -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_QT=ON
cmake --build build -j

# run
./build/render-cli.exe assets/cube.obj out.png --size 1200 900 --perspective
./build/render-qt.exe  assets/cube.obj
```

> Visual Studio + vcpkg also works. Install `qtbase` (and optional `sfml`), then pass the vcpkg toolchain to CMake.

---

## Controls (Qt viewer)
- **Left‑drag**: orbit (yaw/pitch)  
- **Right‑drag**: pan (moves target)  
- **Wheel**: zoom (radius in perspective; scale in orthographic)  
- **Space**: toggle perspective/orthographic  
- **E**: toggle vertex‑color gradients (Extension 1)  
- **Q**: cycle simple palettes (rainbow / random)  
- **S**: toggle **position‑based gradient** style (the “shader” look)  
- **G**: toggle **optimized** ↔ **unoptimized** (LOD + cap vs. draw all)  

A compact HUD shows FPS, projection, optimization state, color mode, style, and the current LOD/cap values.

> If you removed the SFML viewer, only the Qt controls apply.

---

## CLI usage

```
render-cli <input.obj> <output.png>
           [--eye x y z]
           [--fov deg] [--size W H]
           [--perspective | --ortho scale]
           [--optimized] [--lod px] [--cap N]
```

**Examples**
```bash
# Default camera, 1000x800
./build/render-cli assets/cube.obj out.png

# Set camera by eye and target
./build/render-cli assets/cube.obj out.png --eye 3 2 4 --size 1600 1200 --fov 55 --perspective

# Orthographic output
./build/render-cli assets/cube.obj ortho.png --ortho 1.2 --size 1200 900

# Optimized PNG render (drop sub‑pixel lines; soft cap)
./build/render-cli assets/big.obj out_opt.png --perspective --optimized --lod 1.0 --cap 700000
```

---

## Project layout

```
.
├─ CMakeLists.txt
├─ assets/
│  ├─ cube.obj
│  └─ (your other .obj files)
└─ src/
   ├─ core/
   │  ├─ Math.h
   │  ├─ Mesh.h
   │  ├─ Geometry.h
   │  ├─ Camera.h
   │  ├─ ObjLoader.h / .cpp
   │  ├─ Renderer.h  / .cpp
   └─ apps/
      ├─ render_cli.cpp
      ├─ render_qt.cpp        # Qt viewer (requires Qt6)
      └─ render_gui.cpp       # optional SFML viewer — remove this file if unused
```

> If you delete `src/apps/render_gui.cpp`, either remove the `render-gui` target from `CMakeLists.txt` or guard it with `if(EXISTS ...)` so CMake won’t look for it.

---

## Notes
- Right‑handed camera; near‑plane clipping in clip space (z=0) before NDC.
- Orthographic volume is `[-s*aspect, s*aspect] × [-s, s]`, where `s = orthoScale`.
- Optimized mode keeps interaction smooth on large meshes; **unoptimized** always draws every edge.
