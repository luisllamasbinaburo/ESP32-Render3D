// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <vector>

namespace render3d {
struct Vec3 { float x,y,z; };
struct Vertex { Vec3 position, normal; };
struct Triangle { uint16_t a,b,c; };
struct Mesh { const Vertex* vertices; size_t vertexCount; const Triangle* triangles; size_t triangleCount; };
enum class Shading { Flat, Gouraud, Phong };
struct Settings {
    Shading shading=Shading::Gouraud;
    Vec3 light={-0.45f,0.75f,1.0f};
    float ambient=0.16f, diffuse=0.75f, specular=0.7f;
    uint8_t red=80, green=165, blue=240;
    bool shadow=true, cullBackfaces=true;
    Vec3 fillLight={1,.35f,-.65f}, fillRGB={0,0,0};
    float rim=0, zoom=1;
    bool softShadow=false;
    uint8_t gloss=4; // exponent 2^gloss
    float reflection=0; // 0..1, procedural studio environment
    uint16_t shadowMapSize=0; // 0 disables self-shadowing, otherwise 16..256
    float shadowBias=.008f; // fraction of the light depth range
};
struct Camera {
    Vec3 eye={0,0,3.5f}, target={0,0,0}, up={0,1,0};
    float nearPlane=.5f, farPlane=80;
    float verticalFov=0; // Degrees. Zero keeps the original short-axis framing.
};
struct UV { float u,v; };
struct Texture {
    const uint16_t* pixels;
    uint16_t width,height;
};
// Ordered from the largest to the smallest projected radius threshold.
struct LodLevel { Mesh mesh; float minPixels; const UV* uv; };
struct Instance {
    Mesh mesh{};
    Settings material{};
    Vec3 translation={0,0,0};
    float scale=1, yaw=0, pitch=0, roll=0;
    const UV* uv=nullptr; // One pair per vertex. Texture coordinates repeat.
    Texture texture{};
    Texture normalMap{}; // RGB565 object-space normals, Phong only
    const LodLevel* levels=nullptr;
    size_t levelCount=0;
    float radius=1.15f; // local bound for LOD and the orthographic light volume
};
struct Stats { uint32_t triangles=0, culled=0, pixels=0, clipped=0, tiles=0, workerTiles=0, inputTriangles=0, shadowPixels=0; };

class Renderer {
public:
    Renderer()=default;
    ~Renderer();
    Renderer(const Renderer&)=delete;
    Renderer& operator=(const Renderer&)=delete;
    bool setCamera(const Camera& camera);
    // Post-process visible silhouettes and creases. Zero strength disables it.
    bool setEdges(float strength,unsigned width=1,float threshold=.008f);
    bool setTiles(unsigned size, bool dualCore=false); // 0, 8, 16, 32 or 64
    bool begin(int width,int height);
    bool draw(const Mesh& mesh,float yaw,float pitch,const Settings& settings);
    bool drawScene(const Instance* objects,size_t count);
    const uint16_t* pixels() const { return color_.data(); }
    int width() const { return width_; }
    int height() const { return height_; }
    size_t memoryBytes() const;
    Stats stats() const { return stats_; }
private:
    struct Projected { int32_t x,y; float invz; Vec3 attr; float sx,sy; };
    int width_=0,height_=0;
    std::vector<uint16_t> color_,depth_;
    std::vector<Projected> transformed_;
    struct Clip { Vec3 p,attr; float u,v; };
    enum class Pass { Floor, Light, Opaque };
    struct Worker;
    Worker* worker_=nullptr;
    unsigned tile_=0;
    bool dual_=false;
    std::vector<std::vector<uint32_t>> bins_;
    std::vector<Projected> clipped_;
    std::vector<uint16_t> map_;
    Camera camera_;
    Vec3 right_={1,0,0},up_={0,1,0},back_={0,0,1};
    Vec3 lightU_,lightV_,center_;
    float focal_,ox_,oy_,lightScale_,depthScale_;
    int columns_,rows_,tw_,th_;
    Pass pass_;
    void parallel(void (*job)(void*,int),void* data);
    Vec3 view(Vec3 v) const;
    Projected project(const Clip& p,const Settings& s) const;
    unsigned clip(Clip* polygon) const;
    float plane(Vec3 p,int side) const;
    float visibility(int x,int y,float iz,const Settings& s) const;
    Vec3 key_,half_,fill_;
    Vec3 shade(Vec3 n,const Settings& s) const;
    Stats stats_;
    float edgeStrength_=0,edgeThreshold_=.008f;
    int edgeWidth_=1;
    void shadeEdges();
    void clearFrame();
    void blurShadow();
    bool render(Instance object,Pass pass);
    Texture texture_{},normalMap_{};
    Vec3 axes_[3];
    void submit(const Projected& a,const Projected& b,const Projected& c,const Settings& s,uint32_t id);
    void triangle(const Projected& a,const Projected& b,const Projected& c,const Settings& s,int left,int top,int right,int bottom,Stats& stats);
};

// Procedural meshes use unit sphere bounds and indexed, smooth normals.
class OwnedMesh {
public:
    bool sphere(unsigned rings=20,unsigned segments=32);
    bool knot(unsigned rings=80,unsigned sides=10);
    bool torus(unsigned rings=32,unsigned sides=16);
    Mesh view() const { return {vertices_.data(),vertices_.size(),triangles_.data(),triangles_.size()}; }
private:
    std::vector<Vertex> vertices_;
    std::vector<Triangle> triangles_;
};
}
