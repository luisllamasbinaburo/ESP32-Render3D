// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#include "Render3D.h"
#include <algorithm>
#include <cmath>

namespace render3d {
namespace {
constexpr float PI=3.14159265359f;
float dot(Vec3 a,Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec3 normal(Vec3 v) { float n=sqrtf(dot(v,v)); return n>1e-8f?Vec3{v.x/n,v.y/n,v.z/n}:Vec3{0,0,1}; }
Vec3 cross(Vec3 a,Vec3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
Vec3 rotate(Vec3 v,float sy,float cy,float sx,float cx) {
    float x=cy*v.x+sy*v.z, z=-sy*v.x+cy*v.z;
    return {x,cx*v.y-sx*z,sx*v.y+cx*z};
}
float clamp(float x,float low,float high) { return std::max(low,std::min(high,x)); }
uint16_t rgb(float r,float g,float b) {
    return uint16_t((int(clamp(r,0,255))>>3)<<11 | (int(clamp(g,0,255))>>2)<<5 | (int(clamp(b,0,255))>>3));
}
void lighting(Vec3 n,Vec3 light,float& diff,float& spec) {
    n=normal(n); diff=std::max(0.f,dot(n,light));
    // Blinn-Phong. Camera direction is approximated by a constant for speed.
    Vec3 half=normal(Vec3{light.x,light.y,light.z+1});
    float h=std::max(0.f,dot(n,half));
    h*=h; h*=h; h*=h; h*=h; // shininess 16
    spec=diff>0?h:0;
}
}

bool Renderer::begin(int w,int h) {
    if(w<16||h<16||w>512||h>512) return false;
    width_=w; height_=h; color_.assign(size_t(w)*h,0); depth_.assign(size_t(w)*h,0); return true;
}
size_t Renderer::memoryBytes() const { return (color_.capacity()+depth_.capacity())*2+transformed_.capacity()*sizeof(Projected)+shadow_.capacity()*sizeof(Vec3); }

bool Renderer::draw(const Mesh& mesh,float yaw,float pitch,const Settings& s) {
    if (!width_||!height_||!mesh.vertices||!mesh.triangles||!mesh.vertexCount) return false;
    for(size_t t=0;t<mesh.triangleCount;t++) {
        const Triangle& f=mesh.triangles[t];
        if(f.a>=mesh.vertexCount||f.b>=mesh.vertexCount||f.c>=mesh.vertexCount) return false;
    }
    stats_={}; transformed_.resize(mesh.vertexCount);
    Vec3 light=normal(s.light);
    float sy=sinf(yaw),cy=cosf(yaw),sx=sinf(pitch),cx=cosf(pitch);
    float focal=std::min(width_,height_)*1.48f;
    auto project=[&](Vec3 p,Vec3 n) {
        float inv=1.f/(3.5f-p.z);
        Projected q={width_*.5f+p.x*focal*inv,height_*.47f-p.y*focal*inv,inv,p,n,0,0};
        lighting(n,light,q.diffuse,q.specular); return q;
    };
    for(int y=0;y<height_;y++) for(int x=0;x<width_;x++) {
        float v=float(y)/height_;
        color_[size_t(y)*width_+x]=rgb(9+10*v,14+13*v,25+16*v);
    }
    std::fill(depth_.begin(),depth_.end(),0);
    for(size_t i=0;i<mesh.vertexCount;i++) {
        Vec3 p=rotate(mesh.vertices[i].position,sy,cy,sx,cx);
        if(p.z>=3.0f) return false;
        transformed_[i]=project(p,normal(rotate(mesh.vertices[i].normal,sy,cy,sx,cx)));
    }
    if(s.shadow && light.y>0.15f) {
        // Project geometry onto the horizontal receiver plane y=-1.05.
        // A low-cost hard shadow, without shadow maps or self-shadowing.
        shadow_.resize(mesh.vertexCount);
        for(size_t i=0;i<mesh.vertexCount;i++) {
            Vec3 p=rotate(mesh.vertices[i].position,sy,cy,sx,cx);
            float t=std::max(0.f,(p.y+1.05f)/light.y);
            p.x-=light.x*t; p.z-=light.z*t; p.y=-1.05f;
            p.z=std::min(p.z,2.9f);
            Projected q=project(p,{0,1,0}); shadow_[i]={q.x,q.y,q.invz};
        }
        for(size_t i=0;i<mesh.triangleCount;i++) {
            Triangle f=mesh.triangles[i];
            auto point=[&](uint16_t n) { Vec3 p=shadow_[n]; return Projected{p.x,p.y,p.z,{}, {},0,0}; };
            triangle(point(f.a),point(f.b),point(f.c),s,light,true);
        }
    }
    for(size_t i=0;i<mesh.triangleCount;i++) {
        Triangle f=mesh.triangles[i]; triangle(transformed_[f.a],transformed_[f.b],transformed_[f.c],s,light,false);
    }
    return true;
}

void Renderer::triangle(Projected a,Projected b,Projected c,const Settings& s,Vec3 light,bool shadow) {
    float area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
    if(fabsf(area)<0.001f || (!shadow&&s.cullBackfaces&&area>=0)) { if(!shadow) stats_.culled++; return; }
    if(area<0) { std::swap(b,c); area=-area; }
    int x0=std::max(0,int(floorf(std::min(a.x,std::min(b.x,c.x))))), x1=std::min(width_-1,int(ceilf(std::max(a.x,std::max(b.x,c.x)))));
    int y0=std::max(0,int(floorf(std::min(a.y,std::min(b.y,c.y))))), y1=std::min(height_-1,int(ceilf(std::max(a.y,std::max(b.y,c.y)))));
    if(x0>x1||y0>y1) return;
    if(!shadow) stats_.triangles++;
    float fd=0,fs=0;
    if(!shadow && s.shading==Shading::Flat) {
        Vec3 ab={b.position.x-a.position.x,b.position.y-a.position.y,b.position.z-a.position.z};
        Vec3 ac={c.position.x-a.position.x,c.position.y-a.position.y,c.position.z-a.position.z};
        lighting(cross(ac,ab),light,fd,fs);
    }
    const float invArea=1.f/area;
    for(int y=y0;y<=y1;y++) for(int x=x0;x<=x1;x++) {
        float px=x+.5f,py=y+.5f;
        float u=((c.x-b.x)*(py-b.y)-(c.y-b.y)*(px-b.x))*invArea;
        float v=((a.x-c.x)*(py-c.y)-(a.y-c.y)*(px-c.x))*invArea;
        float w=1-u-v;
        if(u<0||v<0||w<0) continue;
        size_t index=size_t(y)*width_+x;
        if(shadow) { color_[index]=rgb(4,6,9); continue; }
        float iz=u*a.invz+v*b.invz+w*c.invz;
        uint16_t z=uint16_t(clamp(iz*65535.f,1,65535));
        if(z<=depth_[index]) continue;
        depth_[index]=z; stats_.pixels++;
        float d=fd,sp=fs;
        if(s.shading==Shading::Gouraud) { d=u*a.diffuse+v*b.diffuse+w*c.diffuse; sp=u*a.specular+v*b.specular+w*c.specular; }
        if(s.shading==Shading::Phong) {
            // Perspective-correct interpolated normals, normalised per fragment.
            float ua=u*a.invz/iz, vb=v*b.invz/iz, wc=w*c.invz/iz;
            Vec3 n={ua*a.normal.x+vb*b.normal.x+wc*c.normal.x,ua*a.normal.y+vb*b.normal.y+wc*c.normal.y,ua*a.normal.z+vb*b.normal.z+wc*c.normal.z};
            lighting(n,light,d,sp);
        }
        float intensity=s.ambient+s.diffuse*d, white=255*s.specular*sp;
        color_[index]=rgb(s.red*intensity+white,s.green*intensity+white,s.blue*intensity+white);
    }
}

bool OwnedMesh::sphere(unsigned rings,unsigned segments) {
    if(rings<3||segments<3||rings>200||segments>200) return false;
    vertices_.clear(); triangles_.clear();
    for(unsigned i=0;i<=rings;i++) { float v=PI*i/rings;
        for(unsigned j=0;j<=segments;j++) { float u=2*PI*j/segments;
            Vec3 p={sinf(v)*cosf(u),cosf(v),sinf(v)*sinf(u)}; vertices_.push_back({p,p});
        }
    }
    for(unsigned i=0;i<rings;i++) for(unsigned j=0;j<segments;j++) {
        uint16_t a=i*(segments+1)+j,b=a+segments+1;
        triangles_.push_back({a,uint16_t(a+1),b}); triangles_.push_back({uint16_t(a+1),uint16_t(b+1),b});
    }
    return true;
}
bool OwnedMesh::torus(unsigned rings,unsigned sides) {
    if(rings<3||sides<3||rings>200||sides>200) return false;
    vertices_.clear(); triangles_.clear();
    for(unsigned i=0;i<=rings;i++) { float u=2*PI*i/rings;
        for(unsigned j=0;j<=sides;j++) { float v=2*PI*j/sides;
            Vec3 n={cosf(v)*cosf(u),sinf(v),cosf(v)*sinf(u)};
            Vec3 p={(.7f+.3f*cosf(v))*cosf(u),.3f*sinf(v),(.7f+.3f*cosf(v))*sinf(u)}; vertices_.push_back({p,n});
        }
    }
    for(unsigned i=0;i<rings;i++) for(unsigned j=0;j<sides;j++) {
        uint16_t a=i*(sides+1)+j,b=a+sides+1;
        triangles_.push_back({a,uint16_t(a+1),b}); triangles_.push_back({uint16_t(a+1),uint16_t(b+1),b});
    }
    return true;
}
}
