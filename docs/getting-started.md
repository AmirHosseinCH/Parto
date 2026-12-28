# Getting started

## Add Parto to your project

Parto builds with CMake 3.23 or newer and needs a C++23 compiler and a GPU with OpenGL 4.6.
The easiest way in is `FetchContent`:

```cmake
include(FetchContent)
FetchContent_Declare(Parto
    GIT_REPOSITORY https://github.com/AmirHosseinCH/Parto.git
    GIT_TAG main)
set(PARTO_BUILD_LOADER ON)       # loadModel, loadHdrImage, saveImage (needs assimp)
set(PARTO_BUILD_RENDER_JOB ON)   # RenderJob, a ready-made window (needs GLFW)
FetchContent_MakeAvailable(Parto)

target_link_libraries(my_app PRIVATE Parto::Parto Parto::Loader Parto::RenderJob)
```

If Parto is already on disk, `add_subdirectory(path/to/Parto)` works the same way.

| Option | Default when Parto is your top project | Default inside another project |
| --- | --- | --- |
| `PARTO_BUILD_LOADER` | `ON` | `OFF` |
| `PARTO_BUILD_RENDER_JOB` | `ON` | `OFF` |
| `PARTO_BUILD_EXAMPLES` | `ON` (needs the two above) | `OFF` |

`Parto::Parto` alone has no dependencies besides OpenGL, so turn on only what you use.

## A scene in a window

`RenderJob` opens a window, renders the scene into it and lets you fly around with the mouse and WASD.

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

    Parto::RenderJob job{{.width = 1280, .height = 720, .title = "My first scene"}};
    job.setScene(&scene);
    job.run();   // returns when the window is closed
}
```

The image starts noisy and gets cleaner every frame. Moving the camera starts it over.

## A model under a sky

With `Parto::Loader` you can load a glTF model and an `.hdr` sky:

```cpp
Parto::Model model = Parto::loadModel("model.glb");
Parto::addModel(scene, std::move(model));
scene.setEnvironment(Parto::loadHdrImage("sky.hdr"));
```

The sky lights the scene too, so with a good `.hdr` you may not need any other light.
See [Loading and saving files](loading-and-saving.md) for placing and scaling models.

## Save a render as a PNG, without a window

`RenderEngine` works in any OpenGL 4.6 context. Here an invisible GLFW window provides one,
the engine renders 256 samples per pixel, and `saveImage` writes the result:

```cpp
#include <parto/modelloader.h>
#include <parto/renderengine.h>
#include <parto/scene.h>

#include <GLFW/glfw3.h>

#include <exception>
#include <iostream>

int main() {
    if (!glfwInit()) {
        return 1;
    }
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);   // only here for its OpenGL context
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(64, 64, "", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);

    try {
        Parto::Scene scene;
        scene.setCamera({.position = {0, 1, 4}, .lookAt = {0, 0, 0}, .verticalFov = 50});
        const auto gold = scene.addMaterial({.baseColor = {1.0f, 0.71f, 0.29f}, .metallic = 1, .roughness = 0.3f});
        const auto ground = scene.addMaterial({.baseColor = {0.5f, 0.5f, 0.5f}, .roughness = 0.9f});
        scene.addSphere({.center = {0, 0, 0}, .radius = 1, .material = gold});
        scene.addSphere({.center = {0, -1001, 0}, .radius = 1000, .material = ground});
        scene.addLight({.type = Parto::LightType::Directional, .intensity = 3, .direction = {0.5f, -1, -0.5f}});

        Parto::RenderEngine engine{glfwGetProcAddress};
        engine.setScene(&scene);
        engine.resize(1280, 720);
        engine.setMaxSamples(256);
        while (!engine.isFinished()) {
            engine.render();
            if (engine.getSampleCount() % 32 == 0) {
                glFinish();   // let the GPU catch up; see "Rendering in a loop" in rendering.md
            }
        }
        Parto::saveImage("render.png", engine.readImage());
        std::cout << "Saved render.png\n";
    }
    catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }

    glfwDestroyWindow(window);   // after the engine is gone: it frees its GPU memory in this context
    glfwTerminate();
}
```

This program uses GLFW and the system OpenGL library directly, so link those too:

```cmake
find_package(glfw3 3.3 REQUIRED)
find_package(OpenGL REQUIRED)
target_link_libraries(my_app PRIVATE Parto::Parto Parto::Loader glfw OpenGL::GL)
```

## Where next

- [Scenes](scene.md): everything you can put in a scene.
- [Rendering](rendering.md): driving `RenderEngine` yourself, for example inside a Qt app.
- [RenderJob](render-job.md): all the window's settings and controls.
