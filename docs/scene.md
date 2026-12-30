# Scenes

`Parto::Scene` (`#include <parto/scene.h>`) holds everything that is rendered: the camera, textures,
materials, spheres, meshes and the objects that place them, lights and the sky. It is plain data: no OpenGL, and you can build it before any
window exists.

```cpp
Parto::Scene scene;   // default camera at the origin looking down -z, the default sky, nothing else
```

Values are copied into the scene. Functions that add something you will refer to later return its **index**:
`addTexture` returns a texture index for materials, `addMaterial` returns a material index for spheres and meshes,
and `addMesh` returns a mesh index for objects.

## Camera

```cpp
scene.setCamera({
    .position = {0, 2, 6},      // where the camera is
    .lookAt = {0, 1, 0},        // the point it looks at
    .up = {0, 1, 0},            // which way is up in the picture
    .verticalFov = 45,          // top-to-bottom field of view, in degrees
});
```

| Field | Default | Rule |
| --- | --- | --- |
| `position` | `{0, 0, 0}` | finite |
| `lookAt` | `{0, 0, -1}` | finite, not equal to `position` |
| `up` | `{0, 1, 0}` | not zero, not parallel to the view direction |
| `verticalFov` | `90` | between 0 and 180 degrees |

The horizontal field of view follows from the image's width and height.
To move the camera, read it, change it and set it again:

```cpp
Parto::Camera camera = scene.getCamera();
camera.position += camera.forward() * 0.5f;   // half a unit forward
camera.lookAt += camera.forward() * 0.5f;
scene.setCamera(camera);
```

`Camera::forward()` and `Camera::right()` give unit vectors for the view direction and the camera's right.

## Materials

Every surface has a material. Materials follow the metallic-roughness model used by glTF.

```cpp
const auto redPlastic = scene.addMaterial({.baseColor = {0.8f, 0.05f, 0.05f}, .roughness = 0.4f});
const auto gold = scene.addMaterial({.baseColor = {1.0f, 0.71f, 0.29f}, .metallic = 1, .roughness = 0.3f});
const auto mirror = scene.addMaterial({.baseColor = {0.95f, 0.95f, 0.95f}, .metallic = 1, .roughness = 0.02f});
const auto lamp = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = {8.0f, 6.0f, 4.0f}});
```

| Field | Default | Range | Meaning |
| --- | --- | --- | --- |
| `baseColor` | `{0.8, 0.8, 0.8}` | 0 to 1 | The surface colour; for metals, the colour of reflections |
| `metallic` | `0` | 0 to 1 | 0 is plastic, wood, stone…; 1 is metal |
| `roughness` | `0.5` | 0 to 1 | 0 is a perfect mirror, 1 is fully matte |
| `emission` | `{0, 0, 0}` | 0 or more | Light the surface gives off (see below) |
| `normalScale` | `1` | finite | Strength of the normal map |
| `baseColorTexture`, `metallicTexture`, `roughnessTexture`, `normalTexture`, `emissionTexture` | `Parto::noTexture` | a texture index | See [Textures](#textures) |

**Emissive materials are lights.** A sphere or mesh with `emission` above zero lights the rest of the scene,
and Parto aims rays at it on purpose, so even small bright ones give clean results. `emission` is the
brightness you see when you look at the surface: values above 1 are normal for lamps. Both sides of an
emissive triangle give off light.

Parto has no transparent or glass materials yet.

## Textures

A texture is an `Image`: 8-bit RGBA, 4 bytes per pixel, top row first. `addTexture` returns its index:

```cpp
Parto::Image checker;
checker.width = 64;
checker.height = 64;
checker.pixels.resize(64 * 64 * 4);
for (std::uint32_t y = 0; y < 64; ++y) {
    for (std::uint32_t x = 0; x < 64; ++x) {
        const std::uint8_t value = (x / 8 + y / 8) % 2 ? 230 : 40;
        std::uint8_t* pixel = &checker.pixels[(y * 64 + x) * 4];
        pixel[0] = pixel[1] = pixel[2] = value;
        pixel[3] = 255;
    }
}
const auto checkerTexture = scene.addTexture(std::move(checker));
const auto tiles = scene.addMaterial({.baseColor = {1, 1, 1}, .baseColorTexture = checkerTexture});
```

Each texture slot reads the texture in its own way. The texture **multiplies** the matching factor, so set
the factor to 1 (or white) to see the texture as it is.

| Slot | Channels used | Colour space | Multiplies |
| --- | --- | --- | --- |
| `baseColorTexture` | R, G, B | sRGB | `baseColor` |
| `emissionTexture` | R, G, B | sRGB | `emission` |
| `metallicTexture` | B | linear | `metallic` |
| `roughnessTexture` | G | linear | `roughness` |
| `normalTexture` | R, G, B | linear | tangent-space normal map, +Y up (glTF and OpenGL style), scaled by `normalScale` |

The metallic and roughness channels match glTF's packed "metallicRoughness" texture, so one texture can
fill both slots. The alpha channel is not used.

Things to know:

- Textures need texture coordinates: meshes need `uvs`, while spheres get them automatically.
- At most `Parto::maxTextureCount` (2048) textures, each at most `Parto::maxTextureSize` (16384) pixels wide and high.
- **All textures are stored at the size of the largest one.** One 8192×8192 texture next to many small ones
  makes every one of them cost 8192×8192×4 bytes of GPU memory. Keep sizes similar, or shrink big textures before adding them.

## Spheres

```cpp
scene.addSphere({.center = {0, 1, 0}, .radius = 1, .material = gold});
scene.addSphere({.center = {0, -1000, 0}, .radius = 1000, .material = redPlastic});   // a huge sphere makes a simple ground
```

`radius` must be above 0 and `material` an index from `addMaterial`. Spheres are exact, not made of triangles,
and they get texture coordinates that wrap around them like a globe.

## Meshes

A mesh is a list of triangles with one material. `addMesh` stores it and returns its index, but **a mesh
isn't drawn until an object places it** (see [Objects](#objects)):

```cpp
Parto::Mesh floor;
floor.positions = {{-5, 0, -5}, {5, 0, -5}, {5, 0, 5}, {-5, 0, 5}};
floor.normals = {{0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}};
floor.uvs = {{0, 0}, {4, 0}, {4, 4}, {0, 4}};   // repeats the texture 4 times each way
floor.indices = {0, 1, 2, 0, 2, 3};
floor.material = tiles;
const std::uint32_t floorMesh = scene.addMesh(std::move(floor));
scene.addObject({.meshes = {floorMesh}});   // draws it where it is
```

| Field | Rule | Meaning |
| --- | --- | --- |
| `positions` | finite | Corner positions |
| `indices` | 3 per triangle, each less than `positions.size()` | Which corners make each triangle |
| `normals` | empty, or one per position (finite, not zero) | Smooth shading; when empty, each triangle is flat |
| `uvs` | empty, or one per position (finite) | Texture coordinates; (0, 0) is the **bottom-left** of a texture, as in OpenGL and glTF loaders |
| `material` | an index from `addMaterial` | |

The order of a triangle's corners does not matter: both sides of every surface are shaded.
Normals don't have to be unit length; Parto normalises them.

To load meshes from files, see [Loading and saving files](loading-and-saving.md).

## Objects

An object places one or more meshes with a position, rotation and scale. A mesh can be placed by any number
of objects, and its triangles are stored only once:

```cpp
const std::uint32_t post = scene.addMesh(makePost(wood));   // a mesh of your own
for (int i = 0; i < 10; ++i) {
    scene.addObject({.meshes = {post}, .transform = {.position = {i * 2.0f, 0, 0}, .rotation = {0, i * 15.0f, 0}}});
}
```

| `Transform` field | Default | Rule | Meaning |
| --- | --- | --- | --- |
| `position` | (0, 0, 0) | finite | Where the meshes' origin goes |
| `rotation` | (0, 0, 0) | finite | Degrees around the x, y and z axes |
| `scale` | (1, 1, 1) | finite, not 0 on any axis | Size along each axis; a negative value mirrors |

The meshes are scaled first, then turned around x, then around y, then around z, and then moved to `position`.
Normals follow along, so a sphere scaled flat still shades smoothly.

`addObject` returns the object's index, and `setObjectTransform(index, transform)` moves the object later.
Moving objects is cheap: the meshes stay as they are, and only a small BVH over the objects is rebuilt.
An object may have no meshes; it draws nothing.

## Lights

```cpp
const auto sun = scene.addLight({
    .type = Parto::LightType::Directional,
    .color = {1.0f, 0.95f, 0.85f},
    .intensity = 3,
    .direction = {0.5f, -1, -0.5f},
});
scene.addLight({.type = Parto::LightType::Point, .intensity = 40, .position = {2, 3, 1}});
scene.addLight({
    .type = Parto::LightType::Spot,
    .intensity = 100,
    .position = {0, 5, 0},
    .direction = {0, -1, 0},
    .innerConeAngle = 15,
    .outerConeAngle = 30,
});
```

| Type | Uses | How bright a surface facing it gets |
| --- | --- | --- |
| `Directional` | `direction` | `color × intensity`, everywhere; like the sun |
| `Point` | `position` | `color × intensity / distance²` |
| `Spot` | `position`, `direction`, the two cone angles | like `Point` inside `innerConeAngle`, fading out to nothing at `outerConeAngle` |

- `direction` is the way the light **travels**: `{0, -1, 0}` shines straight down. It must not be zero, and it doesn't need to be unit length.
- Cone angles are measured from `direction` to the edge of the cone, in degrees: `0 <= innerConeAngle < outerConeAngle <= 90`.
- `color` and `intensity` can be any finite value of 0 or more.
- Lights themselves are invisible: you see their effect, not a bright dot. For a visible lamp, use an emissive sphere.

`addLight` returns an index, which `setLight` uses to change the light later:

```cpp
Parto::Light light = scene.getLights()[sun];
light.intensity = 5;
scene.setLight(sun, light);
```

## Sky and environment

With no environment map, the sky is a soft gradient from white at the horizon to light blue overhead,
and it lights the scene. `setSkyIntensity` scales it; 0 turns it off for a black background:

```cpp
scene.setSkyIntensity(0.5f);
```

For realistic light, use an HDR photo of real surroundings (an equirectangular `.hdr` file):

```cpp
scene.setEnvironment(Parto::loadHdrImage("sky.hdr"));   // loadHdrImage is in Parto::Loader
scene.setSkyIntensity(1.0f);                            // also scales the map
// scene.clearEnvironment();                            // back to the gradient
```

The map wraps around the scene with the **middle of the image toward −z**, the point three quarters of the
way across toward +x, and the **top row straight up**. Parto samples bright parts of the map, such as the sun, on purpose,
so outdoor maps render with little noise. `getEnvironment().width` is 0 when there is no map.

## Changing a scene

You can change a scene at any time between renders. The engine notices at the next `RenderEngine::render()`
and starts the picture over. How much work a change causes:

| Change | Functions | Cost |
| --- | --- | --- |
| Camera | `setCamera` | Small: fine to change every frame |
| Lights and sky brightness | `addLight`, `setLight`, `setSkyIntensity` | Small: fine to change every frame |
| Environment map | `setEnvironment`, `clearEnvironment` | Rebuilds the map's sampling tables; grows with the map's size, so a large map can cause a short pause |
| Objects | `addObject`, `setObjectTransform` | Small: rebuilds the BVH over the objects and the list of glowing triangles; fine to change every frame |
| Content | `addTexture`, `addMaterial`, `addSphere`, `addMesh` | Uploads everything again and rebuilds every mesh's BVH; grows with the number of triangles and textures, so batch your additions rather than adding one thing per frame |

Things that are not possible yet: removing anything, and changing a material, sphere or mesh after adding it.
An object can be moved, but not given other meshes.
To get rid of something, build a new `Scene` and pass it to `RenderEngine::setScene`.

The getters (`getCamera`, `getTextures`, `getMaterials`, `getSpheres`, `getMeshes`, `getObjects`, `getLights`,
`getSkyIntensity`, `getEnvironment`) return what you added. `getCameraVersion`, `getContentVersion`,
`getObjectVersion`, `getLightVersion` and `getEnvironmentVersion` return numbers that change every time that part changes,
which tells you whether anything changed since you last looked.

**Lifetime and threads:** the engine keeps a pointer to the scene, so the scene must live as long as the
engine uses it. `render()` reads the scene, so don't change it from another thread while `render()` runs.
