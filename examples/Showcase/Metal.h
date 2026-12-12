// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <Render3D.h>
#include <cmath>

namespace studio {
using namespace render3d;
class Metal {
    static constexpr int W=96,H=48;
    UV uv[33*17];
    uint16_t normals[W*H];
public:
    void begin() {
        for(int i=0;i<=32;i++) for(int j=0;j<=16;j++)
            uv[i*17+j]={i/32.f,j/16.f};
        // Tilt the tube normals along a helical pattern. Positions stay fixed.
        for(int y=0;y<H;y++) for(int x=0;x<W;x++) {
            float u=(x+.5f)*6.2831853f/W,v=(y+.5f)*6.2831853f/H;
            float wave=sinf(8*u+3*v);
            float a=u+.19f*wave,b=v+.24f*wave;
            unsigned r=unsigned(16+15.49f*cosf(a)*cosf(b));
            unsigned g=unsigned(32+31.49f*sinf(b));
            unsigned blue=unsigned(16+15.49f*sinf(a)*cosf(b));
            normals[y*W+x]=uint16_t(r<<11 | g<<5 | blue);
        }
    }
    bool draw(Renderer& r,Mesh mesh,float angle,int effect) const {
        Instance o;
        o.mesh=mesh; o.yaw=angle; o.pitch=.75f+.36f*sinf(angle);
        o.roll=.42f*cosf(angle);
        auto& m=o.material;
        m.shading=Shading::Phong; m.softShadow=true;
        m.red=255; m.green=183; m.blue=82;
        m.rim=.24f; m.specular=.92f; m.gloss=5;
        m.reflection=effect? .77f:0;
        if(effect==2) { o.uv=uv; o.normalMap={normals,W,H}; }
        return r.drawScene(&o,1);
    }
};
}
