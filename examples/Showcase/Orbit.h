// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <Render3D.h>
#include <cmath>

namespace studio {
using namespace render3d;
class Orbit {
    static constexpr int N=64, W=64, H=64;
    Vertex ring[4*N];
    Triangle faces[6*N];
    UV coords[4*N], globe[17*25];
    uint16_t clouds[W*H], bands[32];
    OwnedMesh moon;
    static uint16_t rgb(int r,int g,int b) {
        return uint16_t((r>>3)<<11 | (g>>2)<<5 | (b>>3));
    }
public:
    void begin() {
        moon.sphere(7,10);
        for(int i=0;i<N;i++) {
            float a=6.2831853f*i/N;
            for(int j=0;j<4;j++) {
                float radius=.58f+.14f*j;
                uint16_t p=4*i+j,q=(p+4)%(4*N);
                ring[p]={{radius*cosf(a),0,radius*sinf(a)},{0,1,0}};
                coords[p]={j*.3333f,0};
                if(j==3) continue;
                faces[6*i+2*j]={p,q,uint16_t(p+1)};
                faces[6*i+2*j+1]={uint16_t(p+1),q,uint16_t(q+1)};
            }
        }
        for(int i=0;i<32;i++) {
            int v=180+(i*43)%76;
            if(i==21 || i==22 || i==5) v=42;
            bands[i]=rgb(v,v*9/10,v*3/4);
        }
        for(int i=0;i<17;i++) for(int j=0;j<25;j++)
            globe[i*25+j]={j/24.f,(i+.1f)/16.2f};
        for(int y=0;y<H;y++) for(int x=0;x<W;x++) {
            float u=6.2831853f*x/W;
            float v=y+.5f*sinf(u*3+y*.23f)+.28f*sinf(7*u+y);
            float stripe=.5f+.31f*sinf(v*.84f)+.13f*cosf(v*2)+.06f*sinf(4*v+u);
            clouds[y*W+x]=rgb(172+80*stripe,80+145*stripe,41+147*stripe);
        }
    }
    bool draw(Renderer& r,Mesh sphere,float angle,const Settings& base,bool textured) {
        Instance objects[4];
        float tilt=.30f+.09f*sinf(angle), roll=.29f;
        for(auto& o:objects) {
            o.material=base;
            auto& m=o.material;
            m.zoom=.91f; m.shadow=false; m.light={-.85f,.74f,.64f};
            m.red=m.green=m.blue=255;
            m.specular=.13f; m.rim=.24f; m.ambient=.15f; m.diffuse=.93f;
            m.fillRGB={10,29,79};
        }
        auto& planet=objects[0];
        planet.mesh=sphere; planet.scale=.71f; planet.yaw=angle;
        planet.pitch=tilt; planet.roll=roll;
        auto& disk=objects[1];
        disk.mesh={ring,4*N,faces,6*N}; disk.scale=1.48f;
        disk.pitch=tilt; disk.roll=roll;
        disk.material.cullBackfaces=false;
        disk.material.ambient=.31f;
        if(textured) {
            planet.texture={clouds,W,H}; planet.uv=globe;
            disk.texture={bands,32,1}; disk.uv=coords;
        }
        for(int i=2;i<4;i++) {
            auto& m=objects[i];
            m.mesh=moon.view(); m.scale=i==2?.115f:.083f;
            float a=i==2?angle:2*angle+2.4f;
            float x=1.53f*cosf(a),z=1.53f*sinf(a);
            float y=-z*sinf(tilt)+(i==2?.12f:-.035f);
            m.translation={x*cosf(roll)-y*sinf(roll),x*sinf(roll)+y*cosf(roll),z*cosf(tilt)};
            m.material.red=166; m.material.green=203;
        }
        return r.drawScene(objects,4);
    }
};
}
