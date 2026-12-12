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
};
struct Stats { uint32_t triangles=0, culled=0, pixels=0; };

// Software renderer. Camera is at (0,0,3.5), looking towards the origin.
// Models must fit inside a sphere of radius 1.15 for the fixed near plane.
class Renderer {
public:
    bool begin(int width,int height);
    bool draw(const Mesh& mesh,float yaw,float pitch,const Settings& settings);
    const uint16_t* pixels() const { return color_.data(); }
    int width() const { return width_; }
    int height() const { return height_; }
    size_t memoryBytes() const;
    Stats stats() const { return stats_; }
private:
    struct Projected { float x,y,invz; Vec3 position,normal; float diffuse,specular; };
    int width_=0,height_=0;
    std::vector<uint16_t> color_,depth_;
    std::vector<Projected> transformed_;
    std::vector<Vec3> shadow_;
    Stats stats_;
    void triangle(Projected a,Projected b,Projected c,const Settings& s,Vec3 light,bool shadow);
};

// Procedural meshes use unit sphere bounds and indexed, smooth normals.
class OwnedMesh {
public:
    bool sphere(unsigned rings=20,unsigned segments=32);
    bool torus(unsigned rings=32,unsigned sides=16);
    Mesh view() const { return {vertices_.data(),vertices_.size(),triangles_.data(),triangles_.size()}; }
private:
    std::vector<Vertex> vertices_;
    std::vector<Triangle> triangles_;
};
}
