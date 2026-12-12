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
Vec3 mul(Vec3 a,float k) { return {a.x*k,a.y*k,a.z*k}; }
Vec3 sub(Vec3 a,Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
uint16_t sampleMap(Texture t,float u,float v) {
    unsigned x=unsigned(u*t.width)%t.width;
    unsigned y=unsigned(v*t.height)%t.height;
    return t.pixels[y*t.width+x];
}
// Interpolate before normalising to keep glints stable as UVs move.
Vec3 smoothNormal(Texture t,float u,float v) {
    float x=u*t.width-.5f,y=v*t.height-.5f;
    int i=int(floorf(x)),j=int(floorf(y));
    float a=x-i,b=y-j;
    if(i<0) i=t.width-1;
    if(j<0) j=t.height-1;
    int k=i+1==t.width?0:i+1,l=j+1==t.height?0:j+1;
    auto read=[&](int col,int row) {
        uint16_t c=t.pixels[size_t(row)*t.width+col];
        return Vec3{float(c>>11),float((c>>5)&63),float(c&31)};
    };
    auto mix=[](Vec3 p,Vec3 q,float f) { return sub(p,mul(sub(p,q),f)); };
    Vec3 n=mix(mix(read(i,j),read(k,j),a),mix(read(i,l),read(k,l),a),b);
    return {n.x*(2.f/31)-1,n.y*(2.f/63)-1,n.z*(2.f/31)-1};
}
uint16_t pack(Vec3 c) { return rgb(c.x,c.y,c.z); }
}

Vec3 Renderer::shade(Vec3 n,const Settings& s) const {
    float diff=std::max(0.f,dot(n,key_));
    float h=diff>0?std::max(0.f,dot(n,half_)):0;
    for(unsigned i=0;i<s.gloss && i<7;i++) h*=h;
    float intensity=s.ambient+s.diffuse*diff;
    float edge=1.f-std::min(1.f,fabsf(n.z));
    float white=255*(s.specular*h+s.rim*edge*edge*edge);
    float fill=std::max(0.f,dot(n,fill_));
    Vec3 lit={s.red*intensity+white+s.fillRGB.x*fill,
            s.green*intensity+white+s.fillRGB.y*fill,
            s.blue*intensity+white+s.fillRGB.z*fill};
    if(s.reflection<=0) return lit;
    // Reflect the view ray against the normal. Analytic sky, floor and two strip lights.
    Vec3 ray=mul(n,2*n.z);
    ray.z-=1;
    float sky=clamp(5*ray.y+.5f,0,1);
    float horizon=clamp(1-10*fabsf(ray.y-.12f),0,1);
    float panel=clamp(2-14*fabsf(fabsf(ray.x)-.68f),0,1)*clamp(4*ray.y+1,0,1);
    float band=clamp(1-7*fabsf(ray.y+.43f),0,1);
    float env=22+sky*(55+85*ray.y)+horizon*105+panel*185+band*85;
    float k=clamp(s.reflection,0,1);
    return {lit.x*(1-k)+k*env*(.2f+s.red/300.f),
            lit.y*(1-k)+k*env*(.2f+s.green/300.f),
            lit.z*(1-k)+k*env*(.2f+s.blue/300.f)+k*sky*18};

}

bool Renderer::begin(int w,int h) {
    if(w<16||h<16||w>512||h>512) return false;
    width_=w; height_=h; color_.assign(size_t(w)*h,0); depth_.assign(size_t(w)*h,0); return true;
}
size_t Renderer::memoryBytes() const {
    return (color_.capacity()+depth_.capacity())*2+transformed_.capacity()*sizeof(Projected);
}

bool Renderer::draw(const Mesh& mesh,float yaw,float pitch,const Settings& s) {
    Instance object;
    object.mesh=mesh; object.material=s; object.yaw=yaw; object.pitch=pitch;
    clearFrame();
    return render(object,false,false);
}

// Render all receivers first so that shadows cannot overwrite nearer objects.
// Sharing the scratch array keeps peak storage proportional to the largest mesh.
bool Renderer::drawScene(const Instance* objects,size_t count) {
    if(!objects || !count || !width_) return false;
    clearFrame();
    bool blur=false;
    for(size_t i=0;i<count;i++) {
        const auto& s=objects[i].material;
        if(!s.shadow) continue;
        if(!render(objects[i],true,false)) return false;
        blur|=s.softShadow;
    }
    if(blur) blurShadow();
    for(size_t i=0;i<count;i++)
        if(!render(objects[i],false,true)) return false;
    return true;
}

bool Renderer::render(const Instance& object,bool receiverOnly,bool opaqueOnly) {
    const auto& mesh=object.mesh;
    const auto& s=object.material;
    float yaw=object.yaw,pitch=object.pitch;
    texture_=object.texture;
    if(texture_.pixels && (!object.uv || !texture_.width || !texture_.height)) return false;
    normalMap_=s.shading==Shading::Phong?object.normalMap:Texture{};
    if(normalMap_.pixels && (!object.uv || !normalMap_.width || !normalMap_.height)) return false;
    if(!(object.scale>0 && object.scale<=4)) return false;
    if (!width_ || !mesh.vertices || !mesh.triangles || !mesh.vertexCount ||
        mesh.vertexCount>65536 || !(s.zoom>0 && s.zoom<=2)) return false;
    for(size_t t=0;t<mesh.triangleCount;t++) {
        const Triangle& f=mesh.triangles[t];
        if(f.a>=mesh.vertexCount||f.b>=mesh.vertexCount||f.c>=mesh.vertexCount) return false;
    }
    if(mesh.vertexCount>transformed_.capacity()) transformed_.reserve(mesh.vertexCount);
    transformed_.resize(mesh.vertexCount);
    key_=normal(s.light);
    half_=normal({key_.x,key_.y,key_.z+1});
    fill_=normal(s.fillLight);
    bool shadow=!opaqueOnly && s.shadow && key_.y>.15f;
    if(receiverOnly && !shadow) return true;
    float sy=sinf(yaw),cy=cosf(yaw),sx=sinf(pitch),cx=cosf(pitch);
    float sr=sinf(object.roll),cr=cosf(object.roll);
    auto orient=[&](Vec3 v) {
        Vec3 a=rotate(v,sy,cy,sx,cx);
        if(object.roll==0) return a;
        return Vec3{cr*a.x-sr*a.y,sr*a.x+cr*a.y,a.z};
    };
    if(normalMap_.pixels) {
        axes_[0]=orient({1,0,0}); axes_[1]=orient({0,1,0}); axes_[2]=orient({0,0,1});
    }
    float focal=std::min(width_,height_)*1.48f*s.zoom;
    float ox=width_*.5f,oy=height_*.47f;
    float floorY=-1.05f/s.zoom;
    float slopeX=shadow?key_.x/key_.y:0, slopeZ=shadow?key_.z/key_.y:0;
    for(size_t i=0;i<mesh.vertexCount;i++) {
        const Vertex& v=mesh.vertices[i];
        Vec3 p=orient(v.position);
        if(!(dot(p,p)<1.33f)) return false;
        p={p.x*object.scale+object.translation.x,p.y*object.scale+object.translation.y,
           p.z*object.scale+object.translation.z};
        if(!(p.z<=2.45f && p.z>=-64 && fabsf(p.x)<=64 && fabsf(p.y)<=64)) return false;
        Projected& q=transformed_[i];
        if(!receiverOnly) {
            q.invz=1.f/(3.5f-p.z);
            q.x=ox+p.x*focal*q.invz;
            q.y=oy-p.y*focal*q.invz;
            // Only one attribute is live in each shading mode.
            if(s.shading==Shading::Flat) q.attr=p;
            else {
                Vec3 n=orient(v.normal);
                q.attr=s.shading==Shading::Gouraud?shade(normal(n),s):mul(n,q.invz);
            }
            // Shadow coordinates and UVs have disjoint lifetimes in drawScene.
            if(texture_.pixels || normalMap_.pixels) {
                if(!std::isfinite(object.uv[i].u) || !std::isfinite(object.uv[i].v)) return false;
                q.sx=object.uv[i].u*q.invz;
                q.sy=object.uv[i].v*q.invz;
            }
        }
        if(shadow) {
            float t=std::max(0.f,p.y-floorY);
            float k=focal/std::max(.6f,3.5f-p.z+t*slopeZ);
            q.sx=ox+(p.x-t*slopeX)*k;
            q.sy=oy-floorY*k;
        }
    }
    auto pass=[&](bool receiver) {
        for(size_t i=0;i<mesh.triangleCount;i++) {
            Triangle f=mesh.triangles[i];
            triangle(transformed_[f.a],transformed_[f.b],transformed_[f.c],s,receiver);
        }
    };
    if(shadow) {
        pass(true);
        if(s.softShadow) {
            if(!receiverOnly) blurShadow();
        }
    }
    if(!receiverOnly) pass(false);
    return true;
}

void Renderer::clearFrame() {
    stats_={};
    for(int y=0;y<height_;y++) {
        float v=float(y)/height_;
        uint16_t c=rgb(9+20*v,14+23*v,27+26*v);
        std::fill_n(color_.data()+y*width_,width_,c);
    }
    std::fill(depth_.begin(),depth_.end(),0);
}

void Renderer::blurShadow() {
    // Low byte holds coverage, high byte the horizontal blur.
    // Reuse the depth buffer before drawing the opaque mesh.
    int first=std::max(0,int(height_*.47f)-1);
    for(int y=first;y<height_;y++) {
        auto* row=depth_.data()+width_*y;
        for(int x=1;x<width_-1;x++)
            row[x]|=((row[x-1]&255)+2*row[x]+row[x+1])<<8;
    }
    for(int y=first;y<height_;y++) {
        int i=y*width_;
        for(int x=0;x<width_;x++,i++) {
            int a=(depth_[i-width_]>>8)+2*(depth_[i]>>8);
            if(y+1<height_) a+=depth_[i+width_]>>8;
            if(a) {
                auto c=color_[i];
                color_[i]=rgb((c>>11)*8-a,((c>>5)&63)*4-1.6f*a,(c&31)*8-2.1f*a);
            }
        }
    }
    std::fill(depth_.begin()+first*width_,depth_.end(),0);
}

void Renderer::triangle(const Projected& a,const Projected& b,const Projected& c,const Settings& s,bool shadow) {
    float ax=shadow?a.sx:a.x, ay=shadow?a.sy:a.y;
    float bx=shadow?b.sx:b.x, by=shadow?b.sy:b.y;
    float cx=shadow?c.sx:c.x, cy=shadow?c.sy:c.y;
    float area=(bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
    if(fabsf(area)<.0001f || (!shadow && s.cullBackfaces && area>=0)) {
        if(!shadow) stats_.culled++;
        return;
    }
    int x0=std::max(0,int(std::min(ax,std::min(bx,cx))+.5f));
    int x1=std::min(width_-1,int(std::max(ax,std::max(bx,cx))-.5f));
    int y0=std::max(0,int(std::min(ay,std::min(by,cy))+.5f));
    int y1=std::min(height_-1,int(std::max(ay,std::max(by,cy))-.5f));
    if(x0>x1 || y0>y1) return;
    if(!shadow) stats_.triangles++;
    uint16_t flat=0;
    if(!shadow && s.shading==Shading::Flat)
        flat=pack(shade(normal(cross(sub(b.attr,a.attr),sub(c.attr,a.attr))),s));
    // Incremental edge functions sampled at pixel centres.
    float inv=1.f/area;
    float du=(by-cy)*inv, dv=(cy-ay)*inv;
    for(int y=y0;y<=y1;y++) {
        float u=((cx-bx)*(y+.5f-by)-(cy-by)*(x0+.5f-bx))*inv;
        float v=((ax-cx)*(y+.5f-cy)-(ay-cy)*(x0+.5f-cx))*inv;
        int index=y*width_+x0;
        for(int x=x0;x<=x1;x++,index++,u+=du,v+=dv) {
            float w=1-u-v;
            if(u<-.00001f || v<-.00001f || w<-.00001f) continue;
            if(shadow) {
                if(s.softShadow) depth_[index]=1;
                else color_[index]=rgb(4,6,9);
                continue;
            }
            float iz=u*a.invz+v*b.invz+w*c.invz;
            uint16_t z=uint16_t(iz*65535.f);
            if(z<=depth_[index]) continue;
            depth_[index]=z; stats_.pixels++;
            uint16_t tint=0xffff;
            if(texture_.pixels || normalMap_.pixels) {
                float k=1.f/iz;
                float tu=(u*a.sx+v*b.sx+w*c.sx)*k;
                float tv=(u*a.sy+v*b.sy+w*c.sy)*k;
                tu-=floorf(tu); tv-=floorf(tv);
                if(texture_.pixels) tint=sampleMap(texture_,tu,tv);
                if(normalMap_.pixels) {
                    Vec3 local=smoothNormal(normalMap_,tu,tv);
                    Vec3 n=sub(sub(mul(axes_[0],local.x),mul(axes_[1],-local.y)),mul(axes_[2],-local.z));
                    Vec3 lit=shade(normal(n),s);
                    color_[index]=rgb(lit.x*(tint>>11)/31,lit.y*((tint>>5)&63)/63,lit.z*(tint&31)/31);
                    continue;
                }
            }
            auto modulate=[tint](uint16_t color) -> uint16_t {
                if(tint==0xffff) return color;
                return uint16_t((((color>>11)*(tint>>11)+15)/31)<<11 |
                    ((((color>>5)&63)*((tint>>5)&63)+31)/63)<<5 |
                    ((color&31)*(tint&31)+15)/31);
            };
            if(s.shading==Shading::Flat) { color_[index]=modulate(flat); continue; }
            Vec3 attr={u*a.attr.x+v*b.attr.x+w*c.attr.x,
                       u*a.attr.y+v*b.attr.y+w*c.attr.y,
                       u*a.attr.z+v*b.attr.z+w*c.attr.z};
            // For Phong, normalisation cancels the common perspective divisor.
            color_[index]=modulate(pack(s.shading==Shading::Phong?shade(normal(attr),s):attr));
        }
    }
}

bool OwnedMesh::knot(unsigned rings,unsigned sides) {
    if(rings<12 || sides<3 || rings>200 || sides>200) return false;
    vertices_.clear(); triangles_.clear();
    vertices_.reserve(rings*sides); triangles_.reserve(2*rings*sides);
    for(unsigned i=0;i<rings;i++) {
        float t=2*PI*i/rings, u=2*t, v=3*t;
        float r=.58f+.23f*cosf(v),dr=-.69f*sinf(v);
        Vec3 p={r*cosf(u),r*sinf(u),.31f*sinf(v)};
        Vec3 tangent=normal({dr*cosf(u)-2*r*sinf(u),dr*sinf(u)+2*r*cosf(u),.93f*cosf(v)});
        Vec3 a=normal(cross(tangent,{0,0,1})),b=cross(tangent,a);
        for(unsigned j=0;j<sides;j++) {
            float angle=2*PI*j/sides;
            Vec3 n=sub(mul(a,cosf(angle)),mul(b,-sinf(angle)));
            vertices_.push_back({sub(p,mul(n,-.155f)),n});
            uint16_t x=i*sides+j,y=i*sides+(j+1)%sides;
            uint16_t z=(x+sides)%(rings*sides),q=(y+sides)%(rings*sides);
            triangles_.push_back({x,y,z}); triangles_.push_back({y,q,z});
        }
    }
    return true;
}

bool OwnedMesh::sphere(unsigned rings,unsigned segments) {
    if(rings<3||segments<3||rings>200||segments>200) return false;
    vertices_.clear(); triangles_.clear();
    vertices_.reserve((rings+1)*(segments+1)); triangles_.reserve(rings*segments*2);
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
    vertices_.reserve((rings+1)*(sides+1)); triangles_.reserve(rings*sides*2);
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
