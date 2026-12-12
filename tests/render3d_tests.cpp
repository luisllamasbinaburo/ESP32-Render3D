#include "Render3D.h"
#include "AdaptiveResolution.h"
#include <cstdio>
#include <algorithm>
#include <vector>
using namespace render3d;
#define CHECK(x) do { if(!(x)) { std::fprintf(stderr,"Failure at line %d: %s\n",__LINE__,#x); return 1; } } while(0)
int main() {
    Renderer r; CHECK(!r.begin(0,0)); CHECK(r.begin(160,90));
    OwnedMesh sphere,torus; CHECK(!sphere.sphere(2,2)); CHECK(sphere.sphere(20,32)); CHECK(torus.torus());
    Settings s; s.shadow=false;
    for(int m=0;m<3;m++) { s.shading=static_cast<Shading>(m); CHECK(r.draw(sphere.view(),.7f,.4f,s)); CHECK(r.stats().pixels>500); CHECK(r.stats().culled>0); }
    // The front-facing normal must receive more light than the background.
    s.light={0,0,1}; s.shading=Shading::Phong; CHECK(r.draw(sphere.view(),0,0,s));
    CHECK((r.pixels()[42*160+80]&31) > (r.pixels()[0]&31));
    s.light={-.45f,.75f,1.f};
    CHECK(r.draw(torus.view(),.7f,.4f,s)); CHECK(r.stats().pixels>300);
    // Occlusion must be independent of triangle submission order.
    Vertex overlap[]={{{-.7f,-.7f,0},{0,0,1}},{{.7f,-.7f,0},{0,0,1}},{{0,.7f,0},{0,0,1}},
                      {{-.7f,-.7f,.4f},{0,1,0}},{{.7f,-.7f,.4f},{0,1,0}},{{0,.7f,.4f},{0,1,0}}};
    Triangle nearFirst[]={{3,4,5},{0,1,2}}, farFirst[]={{0,1,2},{3,4,5}};
    Mesh first={overlap,6,nearFirst,2}, second={overlap,6,farFirst,2};
    s.cullBackfaces=false; s.shading=Shading::Phong;
    CHECK(r.draw(first,0,0,s)); std::vector<uint16_t> result(r.pixels(),r.pixels()+160*90);
    CHECK(r.draw(second,0,0,s)); CHECK(std::equal(result.begin(),result.end(),r.pixels()));
    CHECK(r.draw(sphere.view(),.7f,.4f,s)); result.assign(r.pixels(),r.pixels()+160*90);
    s.shadow=true; CHECK(r.draw(sphere.view(),.7f,.4f,s));
    CHECK(!std::equal(result.begin(),result.end(),r.pixels())); CHECK(r.stats().pixels>500);
    s.softShadow=true;
    CHECK(r.draw(sphere.view(),.7f,.4f,s));
    CHECK(!std::equal(result.begin(),result.end(),r.pixels()));
    CHECK(r.pixels()[42*160+80]==result[42*160+80]);
    OwnedMesh knot;
    CHECK(knot.knot());
    CHECK(knot.view().triangleCount==1600);
    CHECK(r.draw(knot.view(),0,.3f,s));
    CHECK(r.stats().pixels>1000);
    result.assign(r.pixels(),r.pixels()+160*90);
    s.fillRGB={80,60,20};
    CHECK(r.draw(knot.view(),0,.3f,s));
    CHECK(!std::equal(result.begin(),result.end(),r.pixels()));
    CHECK(r.memoryBytes()<=160u*90u*4u+800u*32u);
    // Two instances share one mesh and must occlude independently of order.
    Instance pair[2];
    for(auto& o:pair) {
        o.mesh={overlap,3,farFirst,1};
        o.material.ambient=1; o.material.specular=o.material.diffuse=0;
        o.material.red=o.material.green=o.material.blue=255;
        o.material.softShadow=true;
    }
    const UV uv[]={{0,0},{1,0},{.5f,1}};
    const uint16_t texels[]={0xf800,0x07e0};
    pair[0].translation.z=.25f;
    pair[0].uv=uv;
    pair[0].texture={texels,2,1};
    CHECK(r.drawScene(pair,2));
    CHECK(r.pixels()[42*160+75]==0xf800);
    CHECK(r.pixels()[42*160+85]==0x07e0);
    result.assign(r.pixels(),r.pixels()+160*90);
    std::swap(pair[0],pair[1]);
    CHECK(r.drawScene(pair,2));
    CHECK(std::equal(result.begin(),result.end(),r.pixels()));
    pair[1].uv=nullptr;
    CHECK(!r.drawScene(pair,2));
    CHECK(!r.drawScene(nullptr,0));
    Instance metal;
    metal.mesh={overlap,3,farFirst,1};
    metal.material.shading=Shading::Phong;
    metal.material.light={0,0,1};
    metal.material.shadow=false;
    const uint16_t normalPixels[]={0x841f,0x841f,0x841f,0x841f};
    metal.normalMap={normalPixels,2,2};
    CHECK(!r.drawScene(&metal,1));
    metal.uv=uv;
    CHECK(r.drawScene(&metal,1));
    const auto bright=r.pixels()[42*160+80];
    metal.material.reflection=1;
    CHECK(r.drawScene(&metal,1));
    CHECK(bright!=r.pixels()[42*160+80]);
    metal.material.reflection=0;
    metal.yaw=1.f;
    CHECK(r.drawScene(&metal,1));
    CHECK(bright>r.pixels()[42*160+80]);

    AdaptiveResolution quality;
    for(int i=0;i<23;i++) CHECK(!quality.observe(45000));
    CHECK(quality.observe(45000) && quality.width()==128);
    for(int i=0;i<48;i++) quality.observe(45000);
    CHECK(quality.width()==96 && quality.height()==54);
    for(int i=0;i<47;i++) CHECK(!quality.observe(15000));
    CHECK(quality.observe(15000) && quality.width()==128);
    for(int i=0;i<96;i++) CHECK(!quality.observe(32000));
    quality.reset();
    CHECK(quality.width()==160 && quality.height()==90);
    Vertex v[3]={{{0,0,0},{0,0,1}},{{.5f,0,0},{0,0,1}},{{0,.5f,0},{0,0,1}}};
    Triangle bad[]={{0,1,3}}; Mesh invalid={v,3,bad,1}; CHECK(!r.draw(invalid,0,0,s));
    CHECK(r.memoryBytes()>=160u*90u*4u);
}
