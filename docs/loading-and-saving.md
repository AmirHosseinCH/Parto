# Loading and saving files

`Parto::Loader` (`#include <parto/modelloader.h>`) reads models and `.hdr` skies and writes PNGs.
Turn it on with `PARTO_BUILD_LOADER` and link `Parto::Loader`. It uses assimp to read models.

| Function | Does | Throws |
| --- | --- | --- |
| `Model loadModel(path)` | Reads a model file | `std::runtime_error` if it can't be read or has no triangles |
| `Object addModel(Scene&, Model)` | Adds a loaded model's textures, materials and meshes to a scene, and returns an object that holds its meshes | `std::invalid_argument` if the model's indices are wrong or the scene has no room for its textures |
| `HdrImage loadHdrImage(path)` | Reads an image as linear floats, for `Scene::setEnvironment` | `std::runtime_error` if it can't be read |
| `void saveImage(path, image)` | Writes an `Image` as a PNG | `std::invalid_argument` for a bad image or a name not ending in `.png`; `std::runtime_error` if it can't be written |

All of them take a `std::filesystem::path`, so non-ASCII file names work.

## Models

```cpp
Parto::Model model = Parto::loadModel("model.glb");
for (const std::string& warning : model.warnings) {
    std::cerr << warning << '\n';   // for example a texture file that's missing
}
scene.addObject(Parto::addModel(scene, std::move(model)));
```

`loadModel` reads any format assimp reads; glTF 2.0 (`.gltf`, `.glb`) works best, because its materials
match Parto's.
It returns a `Model`:

```cpp
struct Model {
    std::vector<Image> textures;
    std::vector<Material> materials;   // texture indices point into textures
    std::vector<Mesh> meshes;          // material indices point into materials
    std::vector<std::string> warnings; // problems that didn't stop the loading
};
```

`addModel` adds the textures, materials and meshes to the scene and fixes up the indices, so a model can
go into a scene that already has other things in it. It returns an [object](scene.md#objects) that holds the
model's meshes at the origin, but doesn't place it: nothing is drawn until you pass the object to `scene.addObject`.

What is read from the file:

- Triangles, normals and the first set of texture coordinates. Broken normals are worked out from the
  triangles; a mesh with no normals at all is shaded flat.
- The model's node transforms, applied to the positions, so every mesh is in the model's own space.
- Materials: base colour, metallic, roughness, normal map and its scale, emission and its strength
  (`KHR_materials_emissive_strength`), each with its texture. Older formats without metallic-roughness get
  their diffuse colour and a roughness guessed from shininess.
- Textures embedded in the file or in files next to it.

Everything else is left out: cameras, lights, animation, transparency and other material extensions.
A texture that can't be read is left out with a warning, and the material keeps its plain colour.

### Placing a model

The model keeps the units and position it was made with, which may not suit your scene. Give its object a
transform before placing it. This helper works out a transform that scales a model to a given size and
stands it on a point:

```cpp
#include <parto/modelloader.h>

#include <algorithm>
#include <limits>

// Scales the model so its largest side is `size` long, and moves it so the middle of its
// bottom sits on `bottomCenter`.
Parto::Transform placement(const Parto::Model& model, Parto::Vec3 bottomCenter, float size) {
    Parto::Vec3 low{std::numeric_limits<float>::infinity()};
    Parto::Vec3 high{-std::numeric_limits<float>::infinity()};
    for (const Parto::Mesh& mesh : model.meshes) {
        for (const Parto::Vec3& position : mesh.positions) {
            low = Parto::min(low, position);
            high = Parto::max(high, position);
        }
    }

    const Parto::Vec3 extent = high - low;
    const float widest = std::max({extent.x, extent.y, extent.z});
    const float scale = widest > 0.0f ? size / widest : 1.0f;
    const Parto::Vec3 anchor{(low.x + high.x) / 2.0f, low.y, (low.z + high.z) / 2.0f};
    return {.position = bottomCenter - anchor * scale, .scale = Parto::Vec3{scale}};
}
```

```cpp
const Parto::Transform transform = placement(model, {0, 0, 0}, 2);
Parto::Object object = Parto::addModel(scene, std::move(model));
object.transform = transform;
scene.addObject(object);
```

To show the same model several times, add it once and place its object again with other transforms:

```cpp
Parto::Object pawn = Parto::addModel(scene, Parto::loadModel("pawn.glb"));
for (int i = 0; i < 8; ++i) {
    pawn.transform.position = {i - 3.5f, 0, 2.5f};
    scene.addObject(pawn);
}
```

## HDR skies

```cpp
scene.setEnvironment(Parto::loadHdrImage("sky.hdr"));
```

`loadHdrImage` returns an `HdrImage`: 3 linear floats per pixel, top row first. It is meant for
equirectangular `.hdr` files, the usual format for HDR skies.
It also reads ordinary images like PNG and JPEG, converting them to linear light, but those can't hold
the real brightness of the sun, so they make dull lighting.

You can build an `HdrImage` yourself too. This one is a plain sky that is brighter at the top:

```cpp
Parto::HdrImage gradient;
gradient.width = 64;
gradient.height = 32;
for (std::uint32_t y = 0; y < gradient.height; ++y) {
    const float up = 1.0f - static_cast<float>(y) / static_cast<float>(gradient.height - 1);   // 1 at the top row
    for (std::uint32_t x = 0; x < gradient.width; ++x) {
        gradient.pixels.insert(gradient.pixels.end(), {0.3f + up, 0.4f + up, 0.6f + up});
    }
}
scene.setEnvironment(std::move(gradient));
```

## Saving PNGs

```cpp
Parto::saveImage("renders/final.png", engine.readImage());
```

`saveImage` writes any `Image` (8-bit RGBA, top row first) as a PNG. It creates missing folders, and it
only writes files ending in `.png` (any capitals), so a typo like `final.jpg` fails at once instead of
writing a PNG with the wrong name. `RenderEngine::readImage()` gives you the rendered picture; see
[Rendering](rendering.md#reading-the-image).
