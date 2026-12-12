# ESP32-Render3D

A small software triangle renderer for ESP32 displays, with a desktop simulator and a showcase for M5Stack devices. It renders a depth-tested solid mesh with flat, Gouraud or per-pixel Phong shading, a key light, a coloured fill light and a projected floor shadow.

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

Button A changes between knot, teapot, torus and sphere. Button B cycles flat, Gouraud and Phong shading. Hold B to toggle shadows. Hold A to start or stop a benchmark sweep. Each of the four models runs for three seconds in each shading mode with shadows off and on. Leave the controls alone for about 72 seconds to capture all 24 reports. The animation uses elapsed time, so it rotates at the same speed even when rendering slows down.

The renderer works at **160 × 90**. The sketch scales the result to the display width in eight-row DMA strips and centres it vertically. On the StickC Plus, the image occupies 240 × 135. On the Core2, it occupies 320 × 180 with black borders.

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

Settings expose material RGB, ambient/diffuse/specular strength, directional light, shading mode, shadow and culling. Light and camera direction are in camera coordinates. Specular lighting uses a fixed camera direction and a shininess exponent of 2 raised to `gloss` (default 4, maximum 7). The receiver plane sits at y=-1.05 / zoom. The key light casts a shadow when its normalised Y component exceeds 0.15. Enable `softShadow` for a 3 × 3 weighted filter. It does not provide self-shadowing, shadows on arbitrary surfaces, or a shadow map. Transparent materials, textures and shadow maps are not implemented.

At 160 × 90, the color and depth buffers occupy 57,600 bytes. With the 925-vertex sphere and shadows enabled, the renderer reports about 87,200 bytes including projected-vertex storage. The procedural meshes, DMA strips, library objects and system allocations need additional RAM. `memoryBytes()` reports renderer-owned capacity, not total application memory. Rendering allocates or grows working buffers when a larger mesh is selected, and retains that capacity.

The optional fill light adds diffuse colour. Set `fillLight` to its direction and `fillRGB` to its contribution in 0–255 channel units. Set `rim` to add a white grazing highlight and `zoom` to adjust the focal length (0 < zoom ≤ 2). The showcase shares its animated materials with the simulator through [Studio.h](examples/Showcase/Studio.h).

## Performance

Median milliseconds per frame on the development PC, GCC 12.1 Release, five alternating runs of 120 frames at 160 × 90 with the original hard shadow and one light. These measurements exclude image export and DMA. The studio demo adds a moving key, fill light, rim and shadow filtering.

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
