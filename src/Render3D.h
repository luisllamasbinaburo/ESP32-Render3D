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
};
struct UV { float u,v; };
struct Texture {
    const uint16_t* pixels;
    uint16_t width,height;
};
struct Instance {
    Mesh mesh{};
    Settings material{};
    Vec3 translation={0,0,0};
    float scale=1, yaw=0, pitch=0, roll=0;
    const UV* uv=nullptr; // One pair per vertex. Texture coordinates repeat.
    Texture texture{};
    Texture normalMap{}; // RGB565 object-space normals, Phong only
};
struct Stats { uint32_t triangles=0, culled=0, pixels=0; };

// Software renderer. Camera is at (0,0,3.5), looking towards the origin.
// Models must fit inside a sphere of radius 1.15 for the fixed near plane.
class Renderer {
public:
    bool begin(int width,int height);
    bool draw(const Mesh& mesh,float yaw,float pitch,const Settings& settings);
    bool drawScene(const Instance* objects,size_t count);
    const uint16_t* pixels() const { return color_.data(); }
    int width() const { return width_; }
    int height() const { return height_; }
    size_t memoryBytes() const;
    Stats stats() const { return stats_; }
private:
    struct Projected { float x,y,invz; Vec3 attr; float sx,sy; };
    int width_=0,height_=0;
    std::vector<uint16_t> color_,depth_;
    std::vector<Projected> transformed_;
    Vec3 key_,half_,fill_;
    Vec3 shade(Vec3 n,const Settings& s) const;
    Stats stats_;
    void clearFrame();
    void blurShadow();
    bool render(const Instance& object,bool receiverOnly,bool opaqueOnly);
    Texture texture_{},normalMap_{};
    Vec3 axes_[3];
    void triangle(const Projected& a,const Projected& b,const Projected& c,const Settings& s,bool shadow);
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
