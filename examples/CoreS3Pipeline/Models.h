#pragma once
#include <Render3D.h>

render3d::OwnedMesh storage[3];
render3d::Mesh models[3];
bool initModels() {
    const unsigned rings[]={120,80,48}, sides[]={16,10,8};
    for(int i=0;i<3;i++) {
        if(!storage[i].knot(rings[i],sides[i])) return false;
        models[i]=storage[i].view();
    }
    return true;
}
