# Building

Needs the same tools as wax-core: Visual Studio 2022 (or its Build Tools) with *Desktop development with C++*, and Git.
A graphics driver with Vulkan is needed to run it.

| Script | Does |
|---|---|
| `build.bat` | Builds Release. `build.bat run` starts it afterwards |
| `build2.bat` | Pulls, builds, then asks whether to run |
| `build3.bat` | The same but stays open: Space rebuilds, R runs, T runs the tests, Q closes |

The first build downloads SDL3, Dear ImGui, FreeType and Clipper2, so it needs the internet once and takes some minutes.

Without the scripts:

    cmake -S . -B build
    cmake --build build --config Release --parallel
    build\Release\archstruct-tests.exe

`-DAPP=OFF` builds only the core and its tests, with no window.

After changing a shader in `src/shaders`, run `python src/shaders/compile.py` (needs `glslangValidator` from the Vulkan SDK).
