// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#include "Render3D.h"
#include <chrono>
#include <cmath>
#include "../../examples/CoreS3Pipeline/Knot.h"
#include "../../examples/CoreS3Pipeline/Model.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include "../../examples/Showcase/Studio.h"
#include "../../examples/Showcase/Orbit.h"
#include "../../examples/Showcase/Metal.h"
using namespace render3d;
static void save(const char* path,const Renderer& r) {
    std::ofstream out(path,std::ios::binary);
    out<<"P6\n"<<r.width()<<' '<<r.height()<<"\n255\n";
    for(int i=0;i<r.width()*r.height();i++) {
        uint16_t c=r.pixels()[i]; char rgb[]={char((c>>11)*255/31),char(((c>>5)&63)*255/63),char((c&31)*255/31)};
        out.write(rgb,3);
    }
    if(!out) throw std::runtime_error("Image write failed");
}
// Separate high-resolution captures keep the board-sized benchmarks unchanged.
static bool gallery(const char* dir,Renderer& r) {
    auto capture=[&](const char* name,int i) {
        char path[512];
        std::snprintf(path,sizeof(path),"%s/%s-%03d.ppm",dir,name,i);
        save(path,r);
    };
    if(!r.begin(384,320)) return false;
    OwnedMesh storage;
    for(int id=0;id<studio::count;id++) {
        Mesh mesh=studio::select(storage,id);
        if(id==0) {
            if(!storage.knot(120,16)) return false;
            mesh=storage.view();
        }
        Settings s;
        s.shading=Shading::Phong;
        s.softShadow=true;
        s.reflection=id==2?.32f:.12f;
        r.setEdges(id==1?.44f:0.f,1,.006f);
        for(int i=0;i<(id==3?1:120);i++) {
            float a=i*.05235988f;
            float pitch=studio::pose(s,id,a);
            s.light={-.30f+.28f*sinf(a),1.25f,1.01f+.15f*cosf(a)};
            s.zoom*=.91f;
            if(!r.draw(mesh,a,pitch,s)) return false;
            capture(studio::name(id),i);
        }
    }
    if(!r.begin(512,320)) return false;
    Settings hull;
    hull.shading=Shading::Phong;
    hull.fillRGB={44,74,128};
    hull.rim=.24f;
    hull.zoom=1.48f;
    hull.shadow=false;
    r.setEdges(.72f,2,.005f);
    for(int i=0;i<120;i++) {
        float a=.58f+i*.05235988f;
        if(!r.draw(SampleMesh,a,.58f+.23f*sinf(2*a),hull)) return false;
        capture("spacecraft",i);
    }
    r.setEdges(0);
    studio::Metal metal;
    metal.begin();
    if(!storage.torus(32,16)) return false;
    for(int effect=0;effect<3;effect++) {
        for(int i=0;i<(effect==2?120:1);i++) {
            if(!metal.draw(r,storage.view(),i*.05235988f,effect)) return false;
            capture(effect==2?"metal2":effect?"metal1":"metal0",i);
        }
    }
    studio::Orbit orbit;
    orbit.begin();
    if(!storage.sphere(16,24)) return false;
    Settings s;
    s.shading=Shading::Phong;
    for(int i=0;i<120;i++) {
        if(!orbit.draw(r,storage.view(),i*.05235988f,s,true)) return false;
        capture("orbit",i);
    }
    return true;
}
int main(int argc,char** argv) {
    const char* dir=argc>1?argv[1]:"frames"; std::filesystem::create_directories(dir);
    Renderer renderer; if(!renderer.begin(160,90)) return 1;
    if(argc>2 && std::string(argv[2])=="--gallery") return gallery(dir,renderer)?0:2;
    if(argc>2 && std::string(argv[2])=="--pipeline") {
        if(!initModels() || !renderer.begin(320,240) || !renderer.setTiles(32,true)) return 2;
        LodLevel levels[]={{models[0],118,nullptr},{models[1],83,nullptr},{models[2],0,nullptr}};
        Instance item;
        item.levels=levels;
        item.levelCount=3;
        item.material.shading=Shading::Phong;
        item.material.shadow=false;
        item.material.zoom=1.12f;
        item.material.softShadow=true;
        item.material.shadowMapSize=192;
        item.material.shadowBias=.018f;
        item.material.rim=.24f;
        item.material.reflection=.16f;
        item.material.fillRGB={44,74,128};
        renderer.setEdges(.55f,1,.005f);
        Camera camera;
        uint32_t previous=0;
        for(int i=0;i<120;i++) {
            float a=i*.05235988f;
            camera.eye={sinf(a),.3f,4.98f-1.24f*cosf(a)};
            item.yaw=a;
            item.pitch=.58f+.23f*sinf(2*a);
            if(!renderer.setCamera(camera) || !renderer.drawScene(&item,1)) return 2;
            auto st=renderer.stats();
            if(previous!=st.inputTriangles) {
                std::printf("frame=%d triangles=%u worker=%u/%u\n",i,st.inputTriangles,st.workerTiles,st.tiles);
                previous=st.inputTriangles;
            }
            char path[512];
            std::snprintf(path,sizeof(path),"%s/pipeline-%03d.ppm",dir,i);
            save(path,renderer);
        }
        return 0;
    }
    if(argc>2 && std::string(argv[2])=="--metal") {
        studio::Metal metal;
        metal.begin();
        OwnedMesh torus;
        torus.torus(32,16);
        for(int effect=0;effect<3;effect++) {
            auto t=std::chrono::steady_clock::now();
            for(int i=0;i<240;i++)
                if(!metal.draw(renderer,torus.view(),i*.05235988f,effect)) return 2;
            double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/240;
            std::printf("Metal effect=%d %.3f ms %zu bytes\n",effect,ms,renderer.memoryBytes());
            for(int i=0;i<(effect==2?120:1);i++) {
                if(!metal.draw(renderer,torus.view(),i*.05235988f,effect)) return 2;
                char path[512];
                std::snprintf(path,sizeof(path),"%s/metal%d-%03d.ppm",dir,effect,i);
                save(path,renderer);
            }
        }
        return 0;
    }
    if(argc>2 && std::string(argv[2])=="--orbit") {
        studio::Orbit orbit;
        orbit.begin();
        OwnedMesh globe;
        globe.sphere(16,24);
        Settings s;
        for(int mode=0;mode<3;mode++) for(int texture=0;texture<2;texture++) {
            s.shading=static_cast<Shading>(mode);
            auto t=std::chrono::steady_clock::now();
            for(int i=0;i<120;i++)
                if(!orbit.draw(renderer,globe.view(),i*.05235988f,s,texture)) return 2;
            double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/120;
            std::printf("Orbit mode=%d texture=%d %.3f ms %zu bytes\n",mode,texture,ms,renderer.memoryBytes());
        }
        for(int i=0;i<120;i++) {
            if(!orbit.draw(renderer,globe.view(),i*.05235988f,s,true)) return 2;
            char path[512];
            std::snprintf(path,sizeof(path),"%s/orbit-%03d.ppm",dir,i);
            save(path,renderer);
        }
        return 0;
    }
    if(argc>2 && std::string(argv[2])=="--studio") {
        OwnedMesh storage;
        Settings s; s.shading=Shading::Phong; s.softShadow=true;
        for(int id=0;id<studio::count;id++) {
            Mesh mesh=studio::select(storage,id);
            for(int i=0;i<60;i++) {
                float angle=i*.104719755f;
                float pitch=studio::pose(s,id,angle);
                if(!renderer.draw(mesh,angle,pitch,s)) return 2;
                char path[512];
                std::snprintf(path,sizeof(path),"%s/%s-%03d.ppm",dir,studio::name(id),i);
                save(path,renderer);
            }
        }
        return 0;
    }
    OwnedMesh sphere,torus; sphere.sphere(24,36); torus.torus(40,20);
    Settings s; constexpr int frames=120;
    for(int shape=0;shape<3;shape++) for(int mode=0;mode<3;mode++) {
        s.shading=static_cast<Shading>(mode);
        const Mesh mesh=shape==0?sphere.view():shape==1?torus.view():Teapot;
        const char* name=shape==0?"sphere":shape==1?"torus":"teapot";
        auto t=std::chrono::steady_clock::now();
        for(int i=0;i<frames;i++) {
            if(!renderer.draw(mesh,i*.05236f,-.35f,s)) return 2;
        }
        double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/frames;
        std::printf("%s %s: %.2f ms/frame, %.1f FPS, %zu vertices, %zu triangles, %zu bytes renderer\n",name,mode==0?"flat":mode==1?"gouraud":"phong",ms,1000/ms,mesh.vertexCount,mesh.triangleCount,renderer.memoryBytes());
        if(mode==2) for(int i=0;i<40;i++) {
            renderer.draw(mesh,i*.1570796f,-.35f,s);
            char path[512]; std::snprintf(path,sizeof(path),"%s/%s-%03d.ppm",dir,name,i); save(path,renderer);
        }
    }
}
