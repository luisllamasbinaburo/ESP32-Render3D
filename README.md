# ESP32-Render3D

A small software triangle renderer for ESP32 displays, with a desktop simulator and a showcase for M5Stack devices. It renders depth-tested solid meshes with flat, Gouraud or per-pixel Phong shading, a key light, a coloured fill light and a projected floor shadow.

<p align="center"><img src="docs/images/metal.gif" width="480" alt="Rotating polished gold torus with helical highlights"></p>

Metal renders the same 1,024 triangles with three finishes. From left to right, the comparison shows Phong lighting, studio reflections, and reflections with a helical normal map.

![Material comparison](docs/images/materials.png)

## Reflective materials

Set `Settings::reflection` from zero to one to blend direct lighting with a procedural studio environment. The reflected view direction samples a sky gradient, horizon and strip lights. The environment is fixed in camera space. Other meshes do not appear in the reflection.

For Phong shading, assign `Instance::normalMap` an RGB565 texture and supply one UV per vertex. Encode object-space X, Y and Z in the red, green and blue channels, mapping −1 to 0 and +1 to the channel maximum. The renderer filters four samples, rotates the normal with the object and normalises it before lighting. The map replaces the interpolated normal. Flat and Gouraud ignore the normal map. [Metal.h](examples/Showcase/Metal.h) generates a 96 × 48 map at startup using 9,216 bytes plus 4,488 bytes of UVs.

Run `./build/render3d_sim tools/simulator/frames --metal` for the host comparison. Each finish uses the same camera path for 240 frames before exporting images. The 120-frame GIF plays at 20 FPS.

## Orbit

<p align="center"><img src="docs/images/orbit.gif" width="480" alt="A striped gas giant with rings and two orbiting moons"></p>

The Orbit scene in version 0.3.0 draws four objects with a shared depth buffer and two procedural RGB565 textures. The planet and rings rotate in 3D while the moons pass in front and behind. See [Orbit.h](examples/Showcase/Orbit.h).

<p align="center"><img src="docs/images/demo.gif" width="480" alt="A copper trefoil knot, teal teapot, violet torus and blue sphere rotating above projected shadows"></p>

![Models](docs/images/models.png)

## Features

- RGB565 framebuffer and 16-bit inverse-depth buffer.
- Perspective projection, indexed triangles and back-face culling.
- Ambient and diffuse lighting, plus a Blinn-Phong specular highlight.
- Flat lighting per triangle, Gouraud lighting per vertex, and Phong lighting from a perspective-correct interpolated normal per pixel.
- Hard or softened projected shadows. The soft filter reuses the depth buffer before the opaque pass.
- Procedural trefoil knot, sphere and torus, plus an OBJ converter and the Utah teapot.
- M5Unified showcase with button controls, DMA strip output and serial timing.
- The core is plain C++11 and has no Arduino or display dependency.

## Try it on an M5Stack

Install the M5Stack ESP32 board package and the M5Unified and M5GFX libraries. Open [Showcase.ino](examples/Showcase/Showcase.ino). The sketch was compiled with m5stack:esp32 2.0.8, M5Unified 0.3.1 and M5GFX 0.3.1 for M5StickC Plus and Core2. Physical hardware, frame rate and DMA behaviour remain to be tested.

Button A cycles through Metal, knot, teapot, torus, sphere and Orbit. Button B steps through the three finishes in Metal and cycles Flat, Gouraud and Phong in other scenes. Hold B to toggle textures in Orbit or floor shadows in the studio scenes.

Hold A to start or stop a fixed 160 × 90 benchmark. It runs 30 combinations of shading and shadows or textures followed by three Metal finishes. A complete run prints 33 reports in about 99 seconds. Metal effect 0 is Phong, 1 adds reflections and 2 also enables normal mapping.

The animation uses elapsed time, so it rotates at the same speed even when rendering slows down.

Interactive mode starts at **160 × 90**. Send `r` over serial to toggle adaptive rendering. By default the example targets 30 FPS, stepping down to 128 × 72 and 96 × 54 after 24 frames averaging above 36.7 ms. Two consecutive 24-frame windows below 20 ms restore one step. The policy reduces fragment work while keeping the display transfer size and mesh counts constant. It retains allocated memory. The target frame rate is not guaranteed. The sketch scales the result to the display width in eight-row DMA strips and centres it vertically. On the StickC Plus, the image occupies 240 × 135. On the Core2, it occupies 320 × 180 with black borders.

The serial monitor at 115200 baud reports FPS over three seconds, mean render time, mean display-transfer time, vertex and triangle counts, visible triangles, shaded fragments, renderer memory and free heap. FPS includes rendering, display transfer and loop overhead. Desktop timings do not predict ESP32 performance. Capture a serial report on the target board to select the best mode.

From a checkout, the example can also be compiled with Arduino CLI, using local library copies and an already-installed M5Stack board package.

```sh
git clone --depth 1 -b 0.3.1 https://github.com/m5stack/M5GFX.git build/M5GFX
git clone --depth 1 -b 0.3.1 https://github.com/m5stack/M5Unified.git build/M5Unified
arduino-cli compile --fqbn m5stack:esp32:stickc_plus --library . --library build/M5GFX --library build/M5Unified examples/Showcase
arduino-cli compile --fqbn m5stack:esp32:core2 --library . --library build/M5GFX --library build/M5Unified examples/Showcase
```

## Using the renderer

```cpp
#include <Render3D.h>
using namespace render3d;

Renderer renderer;
OwnedMesh sphere;
Settings material;

void setupScene() {
    renderer.begin(160, 90);
    sphere.sphere(24, 36);
    material.shading = Shading::Phong;
    material.light = {-0.45f, 0.75f, 1.0f};
    material.shadow = true;
}

const uint16_t* drawScene(float yawRadians, float pitchRadians) {
    renderer.draw(sphere.view(), yawRadians, pitchRadians, material);
    return renderer.pixels(); // width() * height() RGB565 pixels
}
```

`Mesh` also accepts arrays of `Vertex` and `Triangle` directly. Vertex positions and normals are floats, indices are 16-bit. Front faces use counter-clockwise winding when viewed from outside. Normals should point outwards. Keep the model within a radius of 1.15 around the origin. The fixed camera sits at z=3.5 and uses a fixed field of view. There is no general near-plane clipping, and malformed or out-of-range face indices make `draw` return false.

Settings expose material RGB, ambient/diffuse/specular strength, directional light, shading mode, shadow and culling. Light and camera direction are in camera coordinates. Specular lighting uses a fixed camera direction and a shininess exponent of 2 raised to `gloss` (default 4, maximum 7). The receiver plane sits at y=-1.05 / zoom. The key light casts a shadow when its normalised Y component exceeds 0.15. Enable `softShadow` for a 3 × 3 weighted filter. It does not provide self-shadowing, shadows on arbitrary surfaces, or a shadow map. Materials are opaque.

At 160 × 90, the color and depth buffers occupy 57,600 bytes. With the 925-vertex sphere and shadows enabled, the renderer reports about 87,200 bytes including projected-vertex storage. The procedural meshes, DMA strips, library objects and system allocations need additional RAM. `memoryBytes()` reports renderer-owned capacity, not total application memory. Rendering allocates or grows working buffers when a larger mesh is selected, and retains that capacity.

The optional fill light adds diffuse colour. Set `fillLight` to its direction and `fillRGB` to its contribution in 0–255 channel units. Set `rim` to add a white grazing highlight and `zoom` to adjust the focal length (0 < zoom ≤ 2). The showcase shares its animated materials with the simulator through [Studio.h](examples/Showcase/Studio.h).

## Drawing multiple objects

```cpp
// After setupScene(), keep both the texture and vertex arrays alive until drawScene returns.
bool drawPair(float angle) {
    render3d::Instance pair[2];
    for (int i=0; i<2; ++i) {
        pair[i].mesh=sphere.view();
        pair[i].material=material;
        pair[i].scale=.57f;
        pair[i].translation={i?.46f:-.46f,0,i?.35f:0.f};
        pair[i].yaw=angle;
    }
    pair[1].material.red=240;
    return renderer.drawScene(pair,2);
}
```

The renderer applies uniform scale, yaw, pitch and roll in radians, then translation. Use the same zoom for objects sharing a camera. The mesh must fit the local radius limit before scaling. Scale must be positive and at most 4. Transformed Z must stay between −64 and 2.45. X and Y must remain within ±64. An invalid scene returns false and may leave an incomplete frame.

Set an instance's `texture` to `{pixels, width, height}` and `uv` to one UV per vertex. Supply RGB565 words in row-major order with the origin at the top left. The colour sampler uses perspective-correct interpolation, repeats in both axes and selects the nearest texel. Duplicate vertices at UV seams. The OBJ converter still imports geometry only. The texture modulates the final lit colour, including highlights.

The scene pass draws all floor shadows before the opaque meshes. Screen-space shadow coordinates and texture coordinates reuse the same storage. A fresh 160 × 90 renderer uses 71,200 bytes for Orbit's buffers and scratch space, excluding the geometry, texture arrays, and DMA buffers. A renderer that has drawn a larger mesh retains its capacity.

Run `./build/render3d_sim tools/simulator/frames --orbit` to measure the six Orbit combinations on the host and export 120 frames. The exported Phong animation plays at 20 FPS. Measure display performance separately on the board.

## Performance

Historical median milliseconds per frame on the development PC, GCC 12.1 Release, five alternating runs of 120 frames at 160 × 90 with the original hard shadow and one light. These measurements exclude image export and DMA. The studio demo adds a moving key, fill light, rim and shadow filtering.

| Phong | 0.1.0 | 0.2.0 |
|---|---:|---:|
| Sphere | 0.544 | 0.268 |
| Torus | 0.419 | 0.159 |
| Teapot | 0.193 | 0.094 |

The renderer transforms each vertex once and stores only the attribute needed by the selected shading mode. The showcase reuses one procedural mesh across all four scenes. Use the serial sweep for target performance. At 30 FPS the complete frame budget is 33.3 ms including display transfer.

## Models

| Model | Vertices | Triangles |
|---|---:|---:|
| Trefoil knot | 800 | 1,600 |
| Sphere | 925 | 1,728 |
| Torus | 861 | 1,600 |
| Utah teapot | 301 | 552 |

Convert an OBJ with vertex positions and faces into a header.

```sh
python tools/models/obj2mesh.py model.obj examples/Showcase/MyModel.h --name MyModel
```

The converter welds identical positions and calculates smooth area-weighted normals. Faces are triangulated as a fan, so triangulate non-convex faces in a modelling tool before exporting. Vertex colors, materials, texture coordinates and explicit OBJ normals are ignored. Sharp edges are smoothed. The mesh is centred and normalised to unit radius. `--flip-y` reflects the source and reverses the winding.

The included Utah teapot derives from the mesh in [ESP32-Wireframe](https://github.com/luisllamasbinaburo/ESP32-Wireframe), based on Martin Newell's Utah teapot. Regenerate its header with:

```sh
python tools/models/obj2mesh.py tools/models/teapot.obj examples/Showcase/Teapot.h --name Teapot --flip-y
```

## Simulator and tests

The simulator runs the same renderer at 160 × 90 and measures 120 frames per model and shading mode, excluding file output. The default benchmark writes 40 PPM frames per original model. Append `--studio` to render 60 frames of each showcase scene instead. The number reported is CPU render time on the host, without a display transfer or ESP32 emulation.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
./build/render3d_sim tools/simulator/frames
```

For MinGW, configure with `-G "MinGW Makefiles"`. On Windows, `./tools/simulator/make_images.ps1` builds the simulator and creates the GIF and montage, with ImageMagick 7 on PATH. The tests check generated meshes, triangle index validation, depth order, rendering modes, shadows and buffer sizes.

## License

[Apache License 2.0](LICENSE). Made by [Luis Llamas](https://www.luisllamas.es).
