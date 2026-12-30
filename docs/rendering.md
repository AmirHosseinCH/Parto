# Rendering

`Parto::RenderEngine` (`#include <parto/renderengine.h>`) renders a `Scene` with the GPU. It doesn't open
windows: it works in any OpenGL 4.6 context you already have, from GLFW, Qt, SDL or anything else. If you just
want a window, [RenderJob](render-job.md) does all of this for you.

## Creating an engine

Make your OpenGL 4.6 context current on this thread, then pass the engine your toolkit's function loader:

```cpp
Parto::RenderEngine engine{glfwGetProcAddress};
```

The loader is a function that takes an OpenGL function name and returns its address, such as
`glfwGetProcAddress`, or `QOpenGLContext::getProcAddress` wrapped in a lambda (see [Qt Quick](#qt-quick)).
The constructor throws `std::invalid_argument` for a null loader, and `std::runtime_error` if no context is
current or the context is older than OpenGL 4.6.

## The frame loop

Rendering is progressive. Each `render()` call adds **one sample per pixel** and averages it in, so the
picture starts noisy and gets cleaner the longer it stays still. A typical loop with GLFW:

```cpp
#include <parto/renderengine.h>
#include <parto/scene.h>

#include <GLFW/glfw3.h>

int main() {
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(1280, 720, "Parto", nullptr, nullptr);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    Parto::Scene scene;
    // ... fill the scene ...

    {
        Parto::RenderEngine engine{glfwGetProcAddress};
        engine.setScene(&scene);

        while (!glfwWindowShouldClose(window)) {
            int width = 0, height = 0;
            glfwGetFramebufferSize(window, &width, &height);
            if (width > 0 && height > 0) {
                engine.resize(width, height);          // does nothing if the size didn't change
                engine.render();                       // one more sample, if not finished
                engine.present(0, width, height);      // 0 is the window's own framebuffer
            }
            glfwSwapBuffers(window);
            glfwPollEvents();
        }
    }   // the engine frees its GPU memory here, while the context still exists

    glfwDestroyWindow(window);
    glfwTerminate();
}
```

| Function | What it does |
| --- | --- |
| `setScene(const Scene*)` | Picks the scene to render. `nullptr` renders black. The scene must stay alive while the engine uses it. |
| `resize(width, height)` | Sets the image size in pixels (at least 1×1). A new size starts the picture over. Nothing is rendered until the first `resize`. |
| `render()` | Uploads any scene changes, then adds one sample, unless the render [is finished](#finishing-a-render). It returns without waiting for the sample, but waits while the GPU is more than two samples behind, so work never piles up. |
| `present(framebuffer, width, height)` | Copies the image into an OpenGL framebuffer, stretched to `width × height` with smooth filtering. It doesn't render anything. |
| `getSampleCount()` | Samples per pixel so far. |

Scene changes are picked up by the next `render()`, which starts the picture over; see
[Changing a scene](scene.md#changing-a-scene) for what each change costs.

## Settings

| Setting | Default | Allowed | Starts the picture over? |
| --- | --- | --- | --- |
| `setMaxSamples(n)` | `Parto::defaultMaxSamples` (10000) | 1 or more | No: it stops at `n`, and raising it carries on |
| `setTimeLimit(seconds)` | none (`std::nullopt`) | more than 0, or `std::nullopt` | No |
| `setMaxDepth(n)` | `Parto::defaultMaxDepth` (8) | 1 or more | Yes |
| `setFireflyClamp(brightness)` | none (`std::nullopt`) | more than 0, or `std::nullopt` | Yes |
| `setExposure(stops)` | `0` | −20 to +20 (`Parto::maxExposure`) | No |
| `setToneMapping(mode)` | `ToneMapping::PbrNeutral` | `PbrNeutral`, `Agx`, `None` | No |

Each has a matching getter (`getMaxSamples()`, ...). Values outside the allowed range throw
`std::invalid_argument`.

- **Max depth** is how many surfaces one light path may hit. 1 shows direct light only; each step up adds one
  more bounce of light bouncing off other surfaces. 8 is plenty for most scenes; lower is faster.
- **Firefly clamp** removes fireflies: single pixels that flash very bright when a rare light path is found,
  such as light that bounces off a shiny surface onto a rough one. It caps how bright one sample of bounced
  light can be, in the scene's light units before exposure; 10 is a good start. Only light that has bounced off
  two or more surfaces is capped, so lights, the sky, direct lighting and mirror images of lights stay exact.
  Bounced light comes out a little darker than it should, more so the lower the cap.
- **Exposure** is in stops: +1 doubles the brightness, −1 halves it.
- **Tone mapping** turns the rendered light, which can be far brighter than a screen can show, into
  displayable colours. `PbrNeutral` keeps colours close to the material colours. `Agx` is more filmic and
  handles very bright light more gracefully. `None` just cuts off everything above white.

Exposure and tone mapping only change how the samples are displayed, so you can adjust them during or after
a render without losing any work. The new look appears at the next `render()`.

## Finishing a render

A render is finished when it reaches the sample limit or the time limit, whichever comes first:

```cpp
engine.setMaxSamples(1024);
engine.setTimeLimit(std::chrono::seconds{30});   // Parto::Seconds is std::chrono::duration<double>
// ...
if (engine.isFinished()) {
    // save it, show a message, ...
}
```

- After that, `render()` adds no more samples, but it still applies exposure and tone mapping changes.
- The time counts from the first sample after the picture last started over. Moving the camera or any other
  scene change, a new size or a new max depth all start the picture and the clock over at the next `render()`.
  `isFinished()` turns `false` as soon as you make the change, so a `while (!engine.isFinished())` loop
  renders the new picture.
- Raising the sample limit, or lifting the time limit with `setTimeLimit(std::nullopt)`, carries on from where
  it stopped.

## Reading the image

```cpp
const Parto::Image image = engine.readImage();
Parto::saveImage("render.png", image);   // saveImage is in Parto::Loader
```

`readImage()` returns the same picture `present()` shows: the result of the last `render()`, with exposure
and tone mapping applied. It is the size given to `resize()`, 8-bit RGBA with alpha always 255, top row first.
Before the first `resize()` it is empty (width 0); after a `resize()` and before a `render()` it is black.

After changing exposure or tone mapping, call `render()` once before `readImage()` to get the new look.

## Threads and contexts

- Call the engine only on a thread where its OpenGL context is current, and destroy it before the context.
- `render()` reads the scene. Don't change the scene from another thread while `render()` runs.
- `present()` and `readImage()` leave your framebuffer bindings alone, but `render()` changes OpenGL state
  such as the bound program and textures. If you draw with OpenGL yourself afterwards, set your state again.

## Qt Quick

A `QQuickFramebufferObject` puts Parto in a QML scene. The engine lives in the renderer, which Qt creates and
uses on its render thread with the context current.

```cpp
#include <parto/renderengine.h>
#include <parto/scene.h>

#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QQuickFramebufferObject>

class PartoView : public QQuickFramebufferObject {
    Q_OBJECT
public:
    PartoView() { setMirrorVertically(true); }   // OpenGL images start at the bottom row, Qt Quick's at the top

    Renderer* createRenderer() const override;

    const Parto::Scene* scene = nullptr;   // set it from the GUI thread, then call update()
};

class PartoRenderer : public QQuickFramebufferObject::Renderer {
public:
    PartoRenderer()
        : engine{[](const char* name) { return QOpenGLContext::currentContext()->getProcAddress(name); }} {}

    QOpenGLFramebufferObject* createFramebufferObject(const QSize& size) override {
        engine.resize(size.width(), size.height());
        return new QOpenGLFramebufferObject(size);
    }

    // Runs while the GUI thread waits: the one safe moment to look at GUI-side data.
    void synchronize(QQuickFramebufferObject* item) override {
        const auto* view = static_cast<PartoView*>(item);
        if (view->scene != scene) {
            scene = view->scene;
            engine.setScene(scene);
        }
    }

    void render() override {
        engine.render();
        const QOpenGLFramebufferObject* target = framebufferObject();
        engine.present(target->handle(), target->width(), target->height());
        if (!engine.isFinished()) {
            update();   // ask Qt for another frame
        }
    }

private:
    Parto::RenderEngine engine;
    const Parto::Scene* scene = nullptr;
};

inline QQuickFramebufferObject::Renderer* PartoView::createRenderer() const {
    return new PartoRenderer;
}
```

Before creating the `QGuiApplication`, ask Qt for OpenGL 4.6. On Windows Qt Quick uses Direct3D unless told otherwise.

```cpp
QSurfaceFormat format;
format.setVersion(4, 6);
format.setProfile(QSurfaceFormat::CoreProfile);
QSurfaceFormat::setDefaultFormat(format);
QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
```

Then register it with `qmlRegisterType<PartoView>("Parto", 1, 0, "PartoView")` and use `PartoView { }` in QML.

Things to watch:

- **Call `update()` on the item after you change the scene.** Once a render is finished the renderer stops
  asking for frames, and `Scene` doesn't tell anyone it changed.
- **Threads:** Qt Quick usually renders on its own thread, and `render()` reads the scene there. Change the
  scene only while that thread can't be reading it: inside `synchronize()`, where the GUI thread is blocked,
  or with the environment variable `QSG_RENDER_LOOP=basic`, which puts rendering on the GUI thread.
- **Frame rate:** each frame waits for one sample. For a big scene at a large size, one sample can take longer
  than a frame, and the whole QML window slows down with it.

macOS can't run Parto, because its OpenGL stops at version 4.1.

## SDL

SDL's loader returns a different pointer type, so wrap it in a lambda:

```cpp
Parto::RenderEngine engine{[](const char* name) {
    return reinterpret_cast<Parto::GLFunction>(SDL_GL_GetProcAddress(name));
}};
```
