# Fractal Flight — version 2026

A rewrite of the 2016 Game Lab project (one folder up, left as it was) in modern C++ that runs in any browser, phones included.

You fly through a tube that follows a Koch snowflake of level n, roll around the tube wall and shoot the spinning mines. Two versions, both starting at n = 5:

- **Survive**: every crash into a mine shrinks the snowflake (n − 1). Crash at n = 0 and you are thrown out into space: game over.
- **Escape**: every mine you shoot shrinks it (n − 1), a crash grows it back (n + 1, up to 5). Shoot a mine at n = 0 to break out into space: you win.

Two snowflakes to fly through, picked on the start screen:

- **Koch 3D** (default): at every level the bumps are turned 90° around their segment, alternately one way and the other, so they go sideways, then up/down, then sideways… Turning the same way every level makes the tube run into itself from n = 3; the alternating rule keeps every part of the tube at least one segment (1111 units) from the rest, the same as the flat one. The tests check this for n = 1..5.
- **Koch flat · 2016**: the flat snowflake of the original.

Moving between levels keeps your place in the lap: at n − 1 four segments merge into one. The tube radius (120) and the straight pieces stay the same size at every level, so each level is about 4× longer than the one below. n = 3 is exactly the 2016 world (edge 30 000).

## What changed from 2016

| 2016 | 2026 |
|---|---|
| Win32 window + WGL, Windows only | Runs in any browser with WebGL2 (desktop, iOS, Android) |
| OpenGL 3.1 + GLEW, GLSL 1.50 | WebGL2 / GLSL ES 3.00, one instanced draw call for all objects |
| Geometry, game logic and GL calls mixed together | `src/core` is pure C++20 with no graphics API; the renderer is separate |
| Old glm (angles in degrees), FreeType, nvImage, DLLs in the repo | glm 1.0.1 (radians) fetched by CMake; no other libraries |
| Speed tied to the frame rate | Time-based simulation (units per second) |
| Whole snowflake built as one vertex list (fixed n = 3) | The heading of any segment comes from a formula on its number, so only the segments near the player are built: any n up to 10 (3.1 million corners) runs on a phone |
| Corners patched with fixed point sets | True circular fillets (in 3D), path resampled evenly; everything addressed by distance along the path |
| Camera "up" fixed to the world | A twist-free frame carried along the path (parallel transport), so the tube can climb and dive |
| Projectile flies straight until it hits the wall; obstacle hits commented out | Missiles follow the tube, swept collision tests (no tunnelling), hits and bumps counted |
| One fixed light, linear fog to white | Dark tube lit only by the craft (headlight cone + engine glow), missiles and explosions; each light glows in the fog (scattering integrated per pixel) |
| Keyboard only | Touch joystick + Fire button, keyboard still works |

Kept from 2016: the chase camera whose "up" follows your roll, the top view of the whole snowflake ("Map", 2016's View 2), obstacles spinning around the tube axis at random speeds, and the black-on-white wireframe look (the "2016" button).

The 2016 3D models (`*.obj`) were never committed (`.gitignore` excludes them), so the craft and mines are new: they are built from scaled spheres in code.

## Layout

```
src/core/flight_path.*   Koch snowflake, rounded corners, evenly sampled path
src/core/meshes.*        tube and sphere vertex/index arrays (no GL calls)
src/core/game.*          flight, missiles, mines, collisions, camera
src/web/wasm_api.cpp     C interface used by the page
web/index.html           WebGL2 renderer, touch and keyboard controls
tests/core_test.cpp      headless checks of the core
```

## Build

Web (the playable version):

```
pip install ziglang      # or install zig 0.13+
./build_web.sh           # -> build/index.html, one self-contained file (~100 KB)
```

Open `build/index.html` in a browser.

Core tests (any C++20 compiler):

```
cmake -B build-native && cmake --build build-native && ctest --test-dir build-native
```

## Controls

- Drag anywhere: left/right rolls around the tube, up/down changes speed.
- Fire: hold to shoot.
- Map / Fly: switch to the top view and back (at n ≥ 5 it shows the part of the snowflake that is built).
- 2016 / 2026: switch between the classic wireframe and the new look.
- Keyboard: A/D roll · W/S speed · Space fire · 1/2 view · C style · G n − 1 (test shortcut).
