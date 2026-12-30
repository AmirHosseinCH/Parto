# Parto

A small GPU path tracer written in C++23, using OpenGL 4.6 compute shaders.

## Gallery

<p>
  <img src="screenshots/damaged-helmet-overcast-sky.png" alt="Damaged helmet under an overcast sky" width="49%">
  <img src="screenshots/chess-scene.png" alt="Marble pawn and king on a cracked chess board" width="49%">
</p>

## Features

- Progressive path tracing: the image keeps refining while the camera stays still
- Spheres and triangle meshes, placed as movable objects (one mesh can be placed many times), with BVHs built on the CPU
- Metallic-roughness materials (GGX microfacets with Smith shadowing and Schlick Fresnel), with base color, metallic, roughness, normal and emission textures
- Directional, point and spot lights, plus emissive spheres and triangles
- HDR environment maps (`.hdr`) with importance sampling
- Next event estimation with multiple importance sampling, for less noise from small, bright lights
- Exposure and tone mapping (Khronos PBR Neutral, AgX, or none)
- Final renders: stop at a sample count or a time limit and save the image as a PNG
- Loads glTF 2.0 (`.gltf`, `.glb`) and other formats [assimp](https://github.com/assimp/assimp) can read

## Requirements

- A GPU and driver with **OpenGL 4.6**. macOS is not supported, because its OpenGL stops at 4.1.
- CMake 3.23 or newer and a C++23 compiler (tested with GCC 13 and 14)
- [assimp](https://github.com/assimp/assimp) 5.3 or newer, for the model loader
- [GLFW](https://www.glfw.org/) 3.3 or newer, for the viewer window

## Build

```bash
git clone https://github.com/AmirHosseinCH/Parto.git
cd Parto
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

## Run the viewer

```bash
./build/examples/viewer/PartoViewer [model.glb] [sky.hdr] [--samples N] [--time SECONDS] [--clamp BRIGHTNESS] [--output render.png]
```

Everything is optional and can come in any order; a file ending in `.hdr` is used as the sky.
With no model you get a small demo scene, and with no `.hdr` file a sun and a plain sky.

| Option | What it does |
| --- | --- |
| `--samples N` | Stop after N samples per pixel (default 10000) |
| `--time SECONDS` | Stop after this many seconds, if that comes first |
| `--clamp BRIGHTNESS` | Cap bounced light to remove fireflies; 10 is a good start |
| `--output render.png` | Save the image when the render stops; missing folders are created |

Moving the camera starts the render over, and it is saved again when it stops.

[DamagedHelmet](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/DamagedHelmet) from the Khronos glTF Sample Assets is a good first model,
and [Poly Haven](https://polyhaven.com/hdris) has free `.hdr` skies.

| Control | Action |
| --- | --- |
| Hold right mouse button and move | Look around |
| W A S D | Move forward, left, back, right |
| E / Q | Move up / down |
| + / - | Exposure up / down |
| 0 | Reset exposure |
| 1 / 2 / 3 | Tone mapping: none / AgX / PBR Neutral |
| Esc | Quit |

## Use it as a library

Parto is three libraries:

| Target | What it is | Needs |
| --- | --- | --- |
| `Parto::Parto` | The scene and the renderer; works in any OpenGL 4.6 context | nothing |
| `Parto::Loader` | Reads models and `.hdr` images, writes PNGs | assimp |
| `Parto::RenderJob` | Opens a window and renders a scene in it, with camera controls | GLFW |

Built inside another project, only `Parto::Parto` is on by default; turn the others on with
`PARTO_BUILD_LOADER` and `PARTO_BUILD_RENDER_JOB`:

```cmake
include(FetchContent)
FetchContent_Declare(Parto
    GIT_REPOSITORY https://github.com/AmirHosseinCH/Parto.git
    GIT_TAG main)
set(PARTO_BUILD_LOADER ON)
set(PARTO_BUILD_RENDER_JOB ON)
FetchContent_MakeAvailable(Parto)

target_link_libraries(my_app PRIVATE Parto::Parto Parto::Loader Parto::RenderJob)
```

A scene in a window:

```cpp
#include <parto/renderjob.h>
#include <parto/scene.h>

int main() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 1, 4}, .lookAt = {0, 0, 0}, .verticalFov = 50});

    const auto red = scene.addMaterial({.baseColor = {0.8f, 0.1f, 0.1f}, .roughness = 0.3f});
    const auto ground = scene.addMaterial({.baseColor = {0.5f, 0.5f, 0.5f}, .roughness = 0.9f});
    scene.addSphere({.center = {0, 0, 0}, .radius = 1, .material = red});
    scene.addSphere({.center = {0, -1001, 0}, .radius = 1000, .material = ground});
    scene.addLight({.type = Parto::LightType::Directional, .intensity = 3, .direction = {0.5f, -1, -0.5f}});

    Parto::RenderJob job{{.width = 1280, .height = 720, .title = "Parto"}};
    job.setScene(&scene);
    job.run();
}
```

In your own OpenGL 4.6 context (Qt, SDL, GLFW...), give `RenderEngine` your toolkit's function loader and draw into any framebuffer:

```cpp
Parto::RenderEngine engine{loadFunction};   // e.g. glfwGetProcAddress
engine.setScene(&scene);

// Every frame:
engine.resize(width, height);
engine.render();                             // adds one sample per pixel
engine.present(framebuffer, width, height);  // 0 is the window's own framebuffer

// When engine.isFinished(), save what it shows (needs Parto::Loader):
Parto::saveImage("render.png", engine.readImage());
```

The [documentation](docs/README.md) covers the whole API: building scenes, loading models and skies,
driving `RenderEngine` yourself (in Qt Quick too) and `RenderJob`'s settings.

## Tests

```bash
ctest --test-dir build
```

- `scene` and `loader` need nothing special. `engine`, `render` and `renderjob` need OpenGL 4.6, and show as
  skipped without it.
- `render` renders small scenes and compares them with the pictures in `tests/references`. When one doesn't
  match, it saves `NAME-actual.png` and `NAME-difference.png` in `build/tests`.
- If you changed how things look on purpose and the new pictures are right, replace the references, look
  at them, and commit them with your change:

```bash
./build/tests/PartoRenderTest --update
```

GitHub Actions builds Parto and runs every test on each pull request and each push to `main`, using software
OpenGL ([.github/workflows/ci.yml](.github/workflows/ci.yml)).

## Third-party code

- [glad](https://github.com/Dav1dde/glad) 0.1.36 (`src/third_party/glad`): the generated loader is public domain; `khrplatform.h` is under the Khronos license in its header.
- [stb_image](https://github.com/nothings/stb) 2.30 and stb_image_write 1.19 (`src/loader/third_party/stb`): MIT or public domain.
- assimp (BSD 3-Clause) and GLFW (zlib) are used from your system, not included.

## License

MIT, see [LICENSE](LICENSE).

The screenshot is not covered by the MIT license. It shows
[DamagedHelmet](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/DamagedHelmet) from the Khronos glTF Sample Assets:
© 2018 ctxwing (rebuild and conversion to glTF, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)),
based on "Battle Damaged Sci-fi Helmet - PBR" © 2016 theblueturtle_ ([CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/)).
The sky is [Overcast Soil (Pure Sky)](https://polyhaven.com/a/overcast_soil_puresky) by Sergej Majboroda and Jarod Guest, from Poly Haven (CC0).
