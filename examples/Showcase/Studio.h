// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <Render3D.h>
#include "Teapot.h"
#include <cmath>

namespace studio {
using namespace render3d;
constexpr int count=4;
inline const char* name(int id) {
    static const char* names[]={"knot","teapot","torus","sphere"};
    return names[id];
}
inline Mesh select(OwnedMesh& storage,int id) {
    if(id==1) return Teapot;
    if(id==0) storage.knot();
    if(id==2) storage.torus(40,20);
    if(id==3) storage.sphere(24,36);
    return storage.view();
}
inline float pose(Settings& s,int id,float angle) {
    static const uint8_t colors[][3]={{250,107,48},{45,193,186},{174,105,245},{61,136,250}};
    s.red=colors[id][0]; s.green=colors[id][1]; s.blue=colors[id][2];
    s.light={-.65f+.48f*sinf(angle),.95f,.65f+.35f*cosf(angle)};
    s.fillRGB={44,74,128};
    s.rim=.24f; s.gloss=5; s.specular=.92f; s.ambient=.21f;
    s.zoom=id==1?1.32f:id==2?1.04f:1.f;
    if(id==1) return .28f;
    if(id==2) return .85f+.43f*sinf(angle);
    return .35f+.32f*sinf(2*angle);
}
}
