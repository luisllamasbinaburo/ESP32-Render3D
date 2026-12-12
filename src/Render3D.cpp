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
    size_t bytes=(color_.capacity()+depth_.capacity()+map_.capacity())*2+
        (transformed_.capacity()+clipped_.capacity())*sizeof(Projected)+bins_.capacity()*sizeof(bins_[0]);
    for(const auto& bin:bins_) bytes+=bin.capacity()*sizeof(uint32_t);
    return bytes;
}

bool Renderer::setCamera(const Camera& c) {
    Vec3 z=sub(c.eye,c.target), x=cross(c.up,z);
    if(!(std::isfinite(c.farPlane) && c.nearPlane>=.01f && c.farPlane>c.nearPlane && c.farPlane<=10000 &&
         (c.verticalFov==0 || (c.verticalFov>=1 && c.verticalFov<=175)) &&
         dot(z,z)>1e-10f && dot(x,x)>1e-10f && std::isfinite(dot(z,z)) && std::isfinite(dot(x,x)))) return false;
    camera_=c;
    right_=normal(x); back_=normal(z); up_=cross(back_,right_);
    return true;
}

Vec3 Renderer::view(Vec3 v) const { return {dot(v,right_),dot(v,up_),dot(v,back_)}; }

bool Renderer::draw(const Mesh& mesh,float yaw,float pitch,const Settings& s) {
    Instance object;
    object.mesh=mesh; object.material=s; object.yaw=yaw; object.pitch=pitch;
    return drawScene(&object,1);
}

bool Renderer::drawScene(const Instance* objects,size_t count) {
    if(!objects || !count || !width_) return false;
    clearFrame();
    bool blur=false;
    for(size_t i=0;i<count;i++) {
        const auto& s=objects[i].material;
        if(!s.shadow) continue;
        if(!render(objects[i],Pass::Floor)) return false;
        blur|=s.softShadow;
    }
    if(blur) blurShadow();
    for(size_t i=0;i<count;i++) {
        if(objects[i].material.shadowMapSize && !render(objects[i],Pass::Light)) return false;
        if(!render(objects[i],Pass::Opaque)) return false;
    }
    if(edgeStrength_>0) shadeEdges();
    return true;
}

bool Renderer::setEdges(float strength,unsigned width,float threshold) {
    if(!(strength>=0 && strength<=1 && width>=1 && width<=4 && threshold>0 && threshold<=1)) return false;
    edgeStrength_=strength;
    edgeWidth_=int(width);
    edgeThreshold_=threshold;
    return true;
}

void Renderer::shadeEdges() {
    // Inverse depth is affine across coplanar faces. Its second difference
    // rejects slopes and internal diagonals, regardless of mesh tessellation.
    auto rows=[&](int lane) {
        const int radius=edgeWidth_;
        const float offset=depthScale_/camera_.farPlane;
        for(int y=lane;y<height_;y+=dual_?2:1) for(int x=0;x<width_;x++) {
            int p=y*width_+x;
            int z=depth_[p];
            if(!z) continue;
            float limit=std::max(3.f,(z+offset)*edgeThreshold_);
            float edge=0;
            auto inspect=[&](int delta) {
                int a=depth_[p-delta],b=depth_[p+delta];
                if(!a || !b) {edge=1;return;}
                // Draw the near side of a depth step, not a halo on the far side.
                int curvature=2*z-a-b;
                if(curvature<0 && std::max(a,b)-z>4*limit) return;
                edge=std::max(edge,clamp((abs(curvature)-limit)/(2*limit),0,1));
            };
            for(int d=1;d<=radius && edge<1;d++) {
                if(x>=d && x+d<width_) inspect(d);
                if(y>=d && y+d<height_) inspect(d*width_);
            }
            if(edge>0) {
                int k=int(256*(1-edgeStrength_*edge)+.5f);
                uint16_t c=color_[p];
                color_[p]=uint16_t((((c>>11)*k+128)>>8)<<11 |
                    (((((c>>5)&63)*k+128)>>8)<<5) | (((c&31)*k+128)>>8));
            }
        }
    };
    parallel([](void* f,int i){(*static_cast<decltype(rows)*>(f))(i);},&rows);
}

// The camera looks along -Z. Test all six planes before the perspective divide.
float Renderer::plane(Vec3 p,int side) const {
    switch(side) {
        case 0: return -p.z-camera_.nearPlane;
        case 1: return camera_.farPlane+p.z;
        case 2: return focal_*p.x-ox_*p.z;
        case 3: return -focal_*p.x-(width_-ox_)*p.z;
        case 4: return -focal_*p.y-oy_*p.z;
        default:return focal_*p.y-(height_-oy_)*p.z;
    }
}

unsigned Renderer::clip(Clip* polygon) const {
    Clip scratch[10];
    Clip *in=polygon,*out=scratch;
    unsigned count=3;
    for(int side=0;side<6;side++) {
        unsigned n=0;
        Clip a=in[count-1];
        float da=plane(a.p,side);
        for(unsigned j=0;j<count;j++) {
            Clip b=in[j];
            float db=plane(b.p,side);
            if((da<0 && db>0)||(da>0 && db<0)) {
                float t=da/(da-db);
                out[n++]={sub(a.p,mul(sub(a.p,b.p),t)),sub(a.attr,mul(sub(a.attr,b.attr),t)),
                          a.u+t*(b.u-a.u),a.v+t*(b.v-a.v)};
            }
            if(db>=0) out[n++]=b;
            a=b; da=db;
        }
        if(n<3) return 0;
        count=n;
        std::swap(in,out);
    }
    return count; // Six swaps leave the result in polygon.
}

Renderer::Projected Renderer::project(const Clip& v,const Settings& s) const {
    float iz=-1.f/v.p.z;
    float k=focal_*iz;
    // 4 subpixel bits keep all edge products within signed 32 bits at 512².
    return {int32_t(clamp(ox_+v.p.x*k,0,width_)*16+.5f),
            int32_t(clamp(oy_-v.p.y*k,0,height_)*16+.5f),iz,
            s.shading==Shading::Phong?mul(v.attr,iz):v.attr,v.u*iz,v.v*iz};
}

static Vec3 applyAxes(const Vec3* m,Vec3 v) {
    return {m[0].x*v.x+m[1].x*v.y+m[2].x*v.z,
            m[0].y*v.x+m[1].y*v.y+m[2].y*v.z,
            m[0].z*v.x+m[1].z*v.y+m[2].z*v.z};
}

bool Renderer::render(Instance object,Pass pass) {
    pass_=pass;
    const auto& s=object.material;
    bool floorPass=pass==Pass::Floor, lightPass=pass==Pass::Light;
    const int size=s.shadowMapSize;
    if(!(s.zoom>0 && s.zoom<=2 && object.scale>0 && object.scale<=4 &&
         object.radius>0 && object.radius<=10000 && s.shadowBias>=0 && s.shadowBias<=1)
         || (size && (size<16 || size>256))) return false;
    Vec3 sun=normal(s.light);
    if(floorPass && sun.y<=.15f) return true;
    key_=view(sun);
    half_=normal({key_.x,key_.y,key_.z+1});
    fill_=view(normal(s.fillLight));
    focal_=s.zoom*(camera_.verticalFov?height_*.5f/tanf(camera_.verticalFov*PI/360):
                   std::min(width_,height_)*1.48f);
    ox_=width_*.5f; oy_=height_*(camera_.verticalFov?.5f:.47f);
    depthScale_=65534.f/(1.f/camera_.nearPlane-1.f/camera_.farPlane);
    center_=view(sub(object.translation,camera_.eye));
    if(object.levelCount) {
        if(!object.levels) return false;
        float pixels=focal_*object.scale*object.radius/std::max(camera_.nearPlane,-center_.z);
        size_t i=0;
        while(i+1<object.levelCount && pixels<object.levels[i].minPixels) ++i;
        object.mesh=object.levels[i].mesh;
        object.uv=object.levels[i].uv;
    }
    const Mesh& mesh=object.mesh;
    if(!mesh.vertices || !mesh.triangles || !mesh.vertexCount || mesh.vertexCount>65536 ||
       mesh.triangleCount>0x7fffffffu) return false;
    texture_=object.texture;
    normalMap_=s.shading==Shading::Phong?object.normalMap:Texture{};
    if(texture_.pixels && (!object.uv || !texture_.width || !texture_.height)) return false;
    if(normalMap_.pixels && (!object.uv || !normalMap_.width || !normalMap_.height)) return false;
    if(pass==Pass::Opaque) stats_.inputTriangles+=mesh.triangleCount;
    if(lightPass) {
        map_.assign(size*size,0);
        lightU_=normal(cross(fabsf(key_.y)<.95f?Vec3{0,1,0}:Vec3{1,0,0},key_));
        lightV_=cross(key_,lightU_);
        lightScale_=.5f/(object.scale*object.radius);
    }
    tw_=lightPass?size:width_; th_=lightPass?size:height_;
    if(tile_) {
        columns_=(tw_+tile_-1)/tile_; rows_=(th_+tile_-1)/tile_;
        int n=columns_*rows_;
        if(int(bins_.size())<n) bins_.resize(n);
        for(int i=0;i<n;++i) bins_[i].clear();
        clipped_.clear();
    }
    if(mesh.vertexCount>transformed_.capacity()) transformed_.reserve(mesh.vertexCount);
    transformed_.resize(mesh.vertexCount);
    float sy=sinf(object.yaw),cy=cosf(object.yaw),sx=sinf(object.pitch),cx=cosf(object.pitch);
    float sr=sinf(object.roll),cr=cosf(object.roll);
    auto orient=[&](Vec3 v) {
        Vec3 a=rotate(v,sy,cy,sx,cx);
        return Vec3{cr*a.x-sr*a.y,sr*a.x+cr*a.y,a.z};
    };
    Vec3 world[3]={orient({1,0,0}),orient({0,1,0}),orient({0,0,1})};
    for(int i=0;i<3;i++) axes_[i]=view(world[i]);
    float floorY=-1.05f/s.zoom;
    auto vertex=[&](size_t i) {
        const Vertex& v=mesh.vertices[i];
        Clip q{};
        if(floorPass) {
            Vec3 p=sub(object.translation,mul(applyAxes(world,v.position),-object.scale));
            float d=std::max(0.f,p.y-floorY)/sun.y;
            q.p=view(sub({p.x-d*sun.x,floorY,p.z-d*sun.z},camera_.eye));
        } else {
            Vec3 local=mul(applyAxes(axes_,v.position),object.scale);
            if(lightPass) { q.p=local; return q; }
            q.p=sub(center_,mul(local,-1));
            if(s.shading==Shading::Flat) q.attr=q.p;
            else {
                Vec3 n=applyAxes(axes_,v.normal);
                q.attr=s.shading==Shading::Gouraud?shade(normal(n),s):n;
            }
            if(texture_.pixels || normalMap_.pixels) {q.u=object.uv[i].u; q.v=object.uv[i].v;}
        }
        return q;
    };
    bool valid[2]={true,true};
    auto transform=[&](int lane) {
        size_t mid=dual_?mesh.vertexCount/2:mesh.vertexCount;
        for(size_t i=lane?mid:0;i<(lane?mesh.vertexCount:mid);i++) {
            Clip v=vertex(i);
            Vec3 p=v.p;
            if(!(dot(p,p)<1e16f) || !(dot(v.attr,v.attr)<1e30f) || !std::isfinite(v.u) || !std::isfinite(v.v)) {valid[lane]=false;return;}
            if(lightPass) {
                float k=16*size;
                transformed_[i]={int32_t(k*clamp(.5f+dot(lightU_,p)*lightScale_,0,1)+.5f),
                                 int32_t(k*clamp(.5f+dot(lightV_,p)*lightScale_,0,1)+.5f),
                                 clamp(.5f+dot(key_,p)*lightScale_,0,1),{},0,0};
                continue;
            }
            float d=-p.z, x=p.x*focal_, y=p.y*focal_;
            int mask=(d<camera_.nearPlane) | ((d>camera_.farPlane)<<1) |
                     ((x < -ox_*d)<<2) | ((x > (width_-ox_)*d)<<3) |
                     ((y > oy_*d)<<4) | ((y < -(height_-oy_)*d)<<5);
            // Keep the 32-byte vertex layout. Only boundary triangles need reconstruction.
            transformed_[i]=mask?Projected{mask,0,0,{},0,0}:project(v,s);
        }
    };
    parallel([](void* f,int i){(*static_cast<decltype(transform)*>(f))(i);},&transform);
    if(!valid[0] || !valid[1]) return false;
    for(uint32_t i=0;i<mesh.triangleCount;i++) {
        Triangle f=mesh.triangles[i];
        if(f.a>=mesh.vertexCount||f.b>=mesh.vertexCount||f.c>=mesh.vertexCount) return false;
        const Projected &a=transformed_[f.a],&b=transformed_[f.b],&c=transformed_[f.c];
        if(lightPass || (a.invz && b.invz && c.invz)) {
            submit(a,b,c,s,i);
            continue;
        }
        if(pass==Pass::Opaque) stats_.clipped++;
        if(!a.invz && !b.invz && !c.invz && (a.x&b.x&c.x)) continue;
        Clip poly[10]={vertex(f.a),vertex(f.b),vertex(f.c)};
        unsigned n=clip(poly);
        for(unsigned j=2;j<n;j++) {
            Projected tri[]={project(poly[0],s),project(poly[j-1],s),project(poly[j],s)};
            uint32_t id=0x80000000u|uint32_t(clipped_.size());
            if(tile_) clipped_.insert(clipped_.end(),tri,tri+3);
            submit(tri[0],tri[1],tri[2],s,id);
        }
    }
    if(!tile_) return true;
    Stats lanes[2];
    auto raster=[&](int lane) {
        Stats& st=lanes[lane];
        for(int y=0;y<rows_;y++) for(int x=dual_?(lane^(y&1)):0;x<columns_;x+=dual_?2:1) {
            const auto& bin=bins_[y*columns_+x];
            if(bin.empty()) continue;
            st.tiles++;
            int l=x*tile_,t=y*tile_,r=std::min(tw_,l+int(tile_)),bottom=std::min(th_,t+int(tile_));
            for(uint32_t id:bin) {
                if(id&0x80000000u) {
                    const auto* v=clipped_.data()+(id&0x7fffffffu);
                    triangle(v[0],v[1],v[2],s,l,t,r,bottom,st);
                } else {
                    Triangle f=mesh.triangles[id];
                    triangle(transformed_[f.a],transformed_[f.b],transformed_[f.c],s,l,t,r,bottom,st);
                }
            }
        }
    };
    parallel([](void* f,int i){(*static_cast<decltype(raster)*>(f))(i);},&raster);
    stats_.pixels+=lanes[0].pixels+lanes[1].pixels;
    stats_.shadowPixels+=lanes[0].shadowPixels+lanes[1].shadowPixels;
    stats_.tiles+=lanes[0].tiles+lanes[1].tiles;
    stats_.workerTiles+=lanes[1].tiles;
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
    for(int y=0;y<height_;y++) {
        auto* row=depth_.data()+width_*y;
        for(int x=1;x<width_-1;x++)
            row[x]|=((row[x-1]&255)+2*row[x]+row[x+1])<<8;
    }
    for(int y=0;y<height_;y++) {
        int i=y*width_;
        for(int x=0;x<width_;x++,i++) {
            int a=(y?(depth_[i-width_]>>8):0)+2*(depth_[i]>>8);
            if(y+1<height_) a+=depth_[i+width_]>>8;
            if(a) {
                auto c=color_[i];
                color_[i]=rgb((c>>11)*8-a,((c>>5)&63)*4-1.6f*a,(c&31)*8-2.1f*a);
            }
        }
    }
    std::fill(depth_.begin(),depth_.end(),0);
}

float Renderer::visibility(int x,int y,float iz,const Settings& s) const {
    // Reconstruct a camera-space fragment without storing three extra varyings.
    float d=1.f/iz, k=d/focal_;
    Vec3 p=sub({(x+.5f-ox_)*k,(oy_-y-.5f)*k,-d},center_);
    int n=s.shadowMapSize;
    float u=(.5f+dot(lightU_,p)*lightScale_)*n;
    float v=(.5f+dot(lightV_,p)*lightScale_)*n;
    float z=(.5f+dot(key_,p)*lightScale_+s.shadowBias)*65535.f;
    auto compare=[&](int i,int j) {
        return i>=0 && j>=0 && i<n && j<n && map_[j*n+i]>z?.35f:1.f;
    };
    if(!s.softShadow) return compare(int(floorf(u)),int(floorf(v)));
    u-=.5f; v-=.5f;
    int i=int(floorf(u)),j=int(floorf(v));
    u-=i; v-=j;
    return (1-v)*((1-u)*compare(i,j)+u*compare(i+1,j))+
                v*((1-u)*compare(i,j+1)+u*compare(i+1,j+1));
}

namespace {
struct Bounds {
    int l,t,r,b;
    template<class P> Bounds(const P& a,const P& c,const P& d) :
        l((std::min(a.x,std::min(c.x,d.x))+7)/16),
        t((std::min(a.y,std::min(c.y,d.y))+7)/16),
        r((std::max(a.x,std::max(c.x,d.x))+8)/16),
        b((std::max(a.y,std::max(c.y,d.y))+8)/16) {}
};
struct Edge {
    int dx,dy,origin,bias;
    template<class P> Edge(const P& a,const P& b,int sign) {
        dx=(a.y-b.y)*sign;
        dy=(b.x-a.x)*sign;
        origin=(8-a.x)*dx+(8-a.y)*dy;
        bias=(dx>0 || (dx==0 && dy>0))?0:-1;
        dx*=16; dy*=16;
    }
    int at(int x,int y) const {return origin+dx*x+dy*y;}
};
}

void Renderer::submit(const Projected& a,const Projected& b,const Projected& c,const Settings& s,uint32_t id) {
    int area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
    if(!area || (pass_==Pass::Opaque && s.cullBackfaces && area>0)) {
        if(pass_==Pass::Opaque) stats_.culled++;
        return;
    }
    Bounds box(a,b,c);
    if(box.l>=box.r || box.t>=box.b) return;
    if(pass_==Pass::Opaque) stats_.triangles++;
    if(!tile_) {
        triangle(a,b,c,s,0,0,tw_,th_,stats_);
        return;
    }
    // Preserve submission order within each tile, including equal-depth ties.
    int first=box.l/tile_,last=(box.r-1)/tile_;
    for(int y=box.t/tile_;y<=int((box.b-1)/tile_);y++)
        for(int x=first;x<=last;x++) bins_[y*columns_+x].push_back(id);
}

void Renderer::triangle(const Projected& a,const Projected& b,const Projected& c,const Settings& s,
                        int left,int top,int right,int bottom,Stats& stats) {
    Bounds box(a,b,c);
    int x0=std::max(left,box.l),x1=std::min(right,box.r);
    int y0=std::max(top,box.t),y1=std::min(bottom,box.b);
    int area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
    int sign=area>0?1:-1;
    Edge ea(b,c,sign),eb(c,a,sign),ec(a,b,sign);
    float inv=1.f/(area*sign);
    Vec3 flatColor{};
    if(pass_==Pass::Opaque && s.shading==Shading::Flat)
        flatColor=shade(normal(cross(sub(b.attr,a.attr),sub(c.attr,a.attr))),s);
    uint16_t flat=pack(flatColor);
    float farInv=1.f/camera_.farPlane;
    for(int y=y0;y<y1;y++) {
        int i=ea.at(x0,y),j=eb.at(x0,y),k0=ec.at(x0,y);
        int index=y*tw_+x0;
        for(int x=x0;x<x1;x++,index++,i+=ea.dx,j+=eb.dx,k0+=ec.dx) {
            if(((i+ea.bias)|(j+eb.bias)|(k0+ec.bias))<0) continue;
            if(pass_==Pass::Floor) {
                if(s.softShadow) depth_[index]=1;
                else color_[index]=rgb(4,6,9);
                continue;
            }
            float u=i*inv,v=j*inv,w=k0*inv;
            float iz=u*a.invz+v*b.invz+w*c.invz;
            if(pass_==Pass::Light) {
                uint16_t z=uint16_t(clamp(iz*65535.f,0,65535));
                if(z>map_[index]) { map_[index]=z; stats.shadowPixels++; }
                continue;
            }
            uint16_t z=uint16_t(clamp(1+(iz-farInv)*depthScale_,1,65535));
            if(z<=depth_[index]) continue;
            depth_[index]=z; stats.pixels++;
            float light=s.shadowMapSize?visibility(x,y,iz,s):1.f;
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
                    Vec3 lit=mul(shade(normal(n),s),light);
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
            if(s.shading==Shading::Flat) { color_[index]=modulate(light==1?flat:pack(mul(flatColor,light))); continue; }
            Vec3 attr={u*a.attr.x+v*b.attr.x+w*c.attr.x,
                       u*a.attr.y+v*b.attr.y+w*c.attr.y,
                       u*a.attr.z+v*b.attr.z+w*c.attr.z};
            // For Phong, normalisation cancels the common perspective divisor.
            color_[index]=modulate(pack(mul(s.shading==Shading::Phong?shade(normal(attr),s):attr,light)));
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
