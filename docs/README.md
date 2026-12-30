# Parto documentation

How to use Parto's API. Start with **Getting started**, then read the page for the part you use.

| Page | What it covers |
| --- | --- |
| [Getting started](getting-started.md) | Add Parto to a CMake project, show a scene in a window, save a render as a PNG |
| [Scenes](scene.md) | The camera, materials, textures, spheres, meshes and objects, lights and the sky |
| [Loading and saving files](loading-and-saving.md) | Models, `.hdr` skies and PNG output (`Parto::Loader`) |
| [Rendering](rendering.md) | `RenderEngine` in your own OpenGL context: the frame loop, settings, finishing and reading the image back, Qt and SDL |
| [RenderJob](render-job.md) | A ready-made window with camera controls (`Parto::RenderJob`) |

## The three libraries

| Target | Header | What it gives you | Depends on |
| --- | --- | --- | --- |
| `Parto::Parto` | `parto/scene.h`, `parto/renderengine.h` | `Scene` and `RenderEngine` | OpenGL 4.6, nothing else |
| `Parto::Loader` | `parto/modelloader.h` | `loadModel`, `addModel`, `loadHdrImage`, `saveImage` | assimp |
| `Parto::RenderJob` | `parto/renderjob.h` | `RenderJob`, a window that renders a scene | GLFW |

Everything is in the `Parto` namespace.

## Conventions used everywhere

- **Coordinates:** right-handed, with **+y up**. The sky and `.hdr` maps assume +y is up. The default camera looks down **−z**.
- **Units:** any unit you like, as long as you use the same one everywhere. Point and spot lights fade with the square of the distance, so their `intensity` depends on your unit.
- **Colours** in `Material` and `Light` are **linear**, not sRGB. `baseColor` is between 0 and 1; `emission`, light colours and intensities can be any non-negative value.
- **Angles** are in **degrees** (`Camera::verticalFov`, spot light cones, `Transform::rotation`).
- **Images:** `Image` holds 8-bit RGBA, 4 bytes per pixel. `HdrImage` holds 3 floats (linear RGB) per pixel. In both, the **top row comes first**.
- **Errors:** a bad argument throws `std::invalid_argument`; a failure outside your control, such as a file that can't be read or no OpenGL 4.6 context, throws `std::runtime_error`. The message names the function and the problem.
