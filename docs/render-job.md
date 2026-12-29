# RenderJob

`Parto::RenderJob` (`#include <parto/renderjob.h>`) is the quickest way to look at a scene: it opens a window,
renders the scene into it and lets you move the camera. Turn it on with `PARTO_BUILD_RENDER_JOB`
and link `Parto::RenderJob`. It uses GLFW.

```cpp
Parto::RenderJob job{{.width = 1280, .height = 720, .title = "Preview"}};
job.setScene(&scene);
job.run();
```

| Function | What it does |
| --- | --- |
| `RenderJob(settings)` | Creates the window, hidden until `run()`, and the engine. Throws `std::runtime_error` if there is no display or no OpenGL 4.6, and `std::invalid_argument` for a bad setting. |
| `setScene(Scene*)` | Picks the scene to render. The camera controls change this scene's camera, so it isn't `const`. The scene must stay alive while the job runs. |
| `onFinished(callback)` | Calls `callback(image)` when the render finishes (see below). |
| `run()` | Shows the window and renders until it is closed, then returns. |

## Settings

`RenderJobSettings` is filled with designated initialisers. Leave out what you don't need, but keep the rest
**in this order**, or the compiler will refuse it:

| Setting | Default | Meaning |
| --- | --- | --- |
| `width`, `height` | `1280`, `720` | The window's size. You can resize the window while it runs. |
| `title` | empty | Shown at the start of the window title |
| `allowCameraControl` | `true` | `false` turns off mouse and WASD control of the camera |
| `moveSpeed` | `5` | Scene units per second for W/A/S/D/E/Q |
| `lookSpeed` | `0.15` | Degrees of turn per pixel of mouse movement |
| `maxSamples` | `Parto::defaultMaxSamples` (10000) | Stop after this many samples per pixel |
| `timeLimit` | none | Stop after this long, as a `Parto::Seconds` |
| `maxDepth` | `Parto::defaultMaxDepth` (8) | Bounces of light; see [Rendering](rendering.md#settings) |
| `fireflyClamp` | none | Cap on bounced light, to remove fireflies; see [Rendering](rendering.md#settings) |
| `exposure` | `0` | In stops; you can change it while it runs |
| `toneMapping` | `ToneMapping::PbrNeutral` | You can change it while it runs |

The window title shows what's happening, for example
`Preview - 340/1024 samples - PBR Neutral, exposure +0.0`, with `, finished` added when the render is done.

## Controls

| Input | Action |
| --- | --- |
| Hold the right mouse button and move | Look around |
| W / S | Move forward / back |
| A / D | Move left / right |
| E / Q | Move up / down |
| `+` / `-` | Exposure up / down by half a stop |
| `0` | Exposure back to 0 |
| `1` / `2` / `3` | No tone mapping / AgX / PBR Neutral |
| Esc | Close the window |

Moving the camera starts the picture over; exposure and tone mapping don't.
With `allowCameraControl = false` only the camera keys and mouse stop working.

## Saving the result

A render finishes when it reaches `maxSamples` or `timeLimit`. `onFinished` gets the finished image, ready
for [`saveImage`](loading-and-saving.md#saving-pngs):

```cpp
#include <parto/modelloader.h>
#include <parto/renderjob.h>
#include <parto/scene.h>

#include <exception>
#include <iostream>

int main() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 1, 4}, .lookAt = {0, 0, 0}, .verticalFov = 50});
    const auto white = scene.addMaterial({});
    scene.addSphere({.center = {0, 0, 0}, .radius = 1, .material = white});

    Parto::RenderJob job{{.title = "Final render", .maxSamples = 1024, .timeLimit = std::chrono::minutes{2}}};
    job.setScene(&scene);
    job.onFinished([](const Parto::Image& image) {
        try {
            Parto::saveImage("render.png", image);
            std::cout << "Saved render.png\n";
        }
        catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
        }
    });
    job.run();
}
```

- The callback runs on the window's thread, in the middle of a frame, so the window waits while it runs.
- The window stays open after the render finishes, until the user closes it.
- If the render starts over after finishing, for example because the camera moved, the callback is called
  again when it finishes again.
- An exception thrown from the callback comes out of `run()`. Catch it inside, as above, to keep the window open.

## The viewer

The `PartoViewer` example ([examples/viewer/main.cpp](../examples/viewer/main.cpp)) is a small program
built on `RenderJob`. It's a good starting point for your own:

```bash
PartoViewer model.glb sky.hdr --samples 1024 --time 60 --output render.png
```

See the [main README](../README.md#run-the-viewer) for its options.
