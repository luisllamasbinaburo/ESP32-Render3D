#include "Render3D.h"
#include "ImuOrbit.h"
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
    // A clipped quad covers the whole viewport. Top-left ownership must leave
    // neither cracks nor changes in coverage at partial tile boundaries.
    Renderer pipeline;
    CHECK(pipeline.begin(127,95));
    Camera cam;
    cam.eye={0,0,0}; cam.target={0,0,-1}; cam.verticalFov=90;
    cam.nearPlane=1; cam.farPlane=8;
    CHECK(pipeline.setCamera(cam));
    cam.target=cam.eye; CHECK(!pipeline.setCamera(cam));
    cam.target={0,0,-1}; cam.up={0,0,1}; CHECK(!pipeline.setCamera(cam));
    cam.up={0,1,0};
    Vertex quad[]={{{-5,-5,-2},{0,0,1}},{{5,-5,-2},{0,0,1}},
                   {{5,5,-2},{0,0,1}},{{-5,5,-2},{0,0,1}}};
    Triangle faces[]={{0,1,2},{0,2,3}};
    Instance pane;
    pane.mesh={quad,4,faces,2};
    pane.material.shadow=false;
    CHECK(pipeline.drawScene(&pane,1));
    CHECK(pipeline.stats().pixels==127*95 && pipeline.stats().clipped==2);
    result.assign(pipeline.pixels(),pipeline.pixels()+127*95);
    CHECK(!pipeline.setEdges(2) && !pipeline.setEdges(1,0) && !pipeline.setEdges(1,1,0));
    CHECK(pipeline.setEdges(.8f,2) && pipeline.drawScene(&pane,1));
    CHECK(std::equal(result.begin(),result.end(),pipeline.pixels()));
    CHECK(pipeline.setEdges(0));
    CHECK(!pipeline.setTiles(15) && !pipeline.setTiles(0,true));
    CHECK(pipeline.setTiles(16,true));
    CHECK(pipeline.drawScene(&pane,1));
    CHECK(pipeline.stats().pixels==127*95 && pipeline.stats().workerTiles>0);
    for(auto& q:quad) q.position.z=-9;
    CHECK(pipeline.drawScene(&pane,1) && !pipeline.stats().pixels);
    for(auto& q:quad) q.position.z=2;
    CHECK(pipeline.drawScene(&pane,1) && !pipeline.stats().pixels);
    quad[0].position.z=-3; quad[1].position.z=-4;
    quad[2].position.z=-10;
    const UV coords[]={{0,0},{1,0},{1,1},{0,1}};
    pane.uv=coords; pane.texture={texels,2,1};
    CHECK(pipeline.drawScene(&pane,1) && pipeline.stats().pixels>0);
    result.assign(pipeline.pixels(),pipeline.pixels()+127*95);
    CHECK(pipeline.setTiles(0));
    CHECK(pipeline.drawScene(&pane,1));
    CHECK(std::equal(result.begin(),result.end(),pipeline.pixels()));

    // Camera motion alone changes the LOD. A zero threshold is the fallback.
    Instance item;
    LodLevel levels[]={{knot.view(),20,nullptr},{torus.view(),0,nullptr}};
    item.levels=levels; item.levelCount=2; item.material.shadow=false;
    item.translation={0,0,-2};
    CHECK(pipeline.drawScene(&item,1));
    CHECK(pipeline.stats().inputTriangles==knot.view().triangleCount);
    cam.eye={2,0,3}; cam.target=item.translation;
    CHECK(pipeline.setCamera(cam) && pipeline.drawScene(&item,1));
    CHECK(pipeline.stats().inputTriangles==torus.view().triangleCount);
    CHECK(pipeline.stats().pixels>0);

    // Independent occluder inside one mesh. Only the receiver beneath the
    // directional light's projection should change, with floor shadows off.
    CHECK(pipeline.setCamera(Camera{}));
    Vertex blocker[]={{{-.8f,-.7f,0},{0,0,1}},{{.8f,-.7f,0},{0,0,1}},{{0,.8f,0},{0,0,1}},
                      {{.15f,-.2f,.4f},{0,0,1}},{{.65f,-.2f,.4f},{0,0,1}},{{.4f,.3f,.4f},{0,0,1}}};
    Instance cast;
    cast.mesh={blocker,6,farFirst,2};
    cast.material.shadow=false; cast.material.light={1,0,1};
    cast.material.shading=Shading::Phong;
    CHECK(pipeline.drawScene(&cast,1));
    auto center=pipeline.pixels()[45*127+63];
    auto front=pipeline.pixels()[45*127+81];
    result.assign(pipeline.pixels(),pipeline.pixels()+127*95);
    CHECK(pipeline.setEdges(.8f,1) && pipeline.drawScene(&cast,1));
    CHECK(!std::equal(result.begin(),result.end(),pipeline.pixels()));
    CHECK(pipeline.pixels()[45*127+81]==front);
    CHECK(pipeline.pixels()[45*127+63]==center);
    CHECK(pipeline.setEdges(0));
    cast.material.shadowMapSize=96;
    CHECK(pipeline.drawScene(&cast,1));
    CHECK(pipeline.stats().shadowPixels>0);
    CHECK(pipeline.pixels()[45*127+63]<center);
    CHECK(pipeline.pixels()[45*127+81]==front);
    cast.material.shadowMapSize=512;
    CHECK(!pipeline.drawScene(&cast,1));
    cast.material.shadowMapSize=96;
    cast.mesh=knot.view(); cast.material.shadow=true; cast.material.softShadow=true;
    cast.material.light={-.4f,.7f,1};
    CHECK(pipeline.setEdges(.72f,2));
    for(int m=0;m<3;m++) {
        cast.material.shading=Shading(m);
        CHECK(pipeline.setTiles(0) && pipeline.drawScene(&cast,1));
        result.assign(pipeline.pixels(),pipeline.pixels()+127*95);
        for(unsigned size:{8u,16u,32u,64u}) {
            CHECK(pipeline.setTiles(size,true) && pipeline.drawScene(&cast,1));
            CHECK(pipeline.stats().workerTiles>0);
            CHECK(std::equal(result.begin(),result.end(),pipeline.pixels()));
        }
    }
    ImuOrbit orbit;
    CHECK(!orbit.recenter({0,0,0}));
    CHECK(orbit.recenter({0,1,0}));
    CHECK(!orbit.update({0,1,0},{0,60,0},1.f));
    for(int i=0;i<50;i++) CHECK(orbit.update({0,1,0},{0,30,0},.02f));
    Vec3 eye=orbit.eye(3.5f);
    CHECK(eye.x>3.30f && eye.z>1.f && eye.z<1.2f);
    CHECK(orbit.recenter({0,0,1}));
    for(int i=0;i<100;i++) CHECK(orbit.update({0,0,1},{.2f,.2f,0},.02f));
    CHECK(orbit.eye(3.5f).z>3.49f);
    for(int i=0;i<100;i++) CHECK(orbit.update({0,.5f,.8660254f},{0,0,0},.02f));
    CHECK(orbit.eye(3.5f).y< -2.f);
    CHECK(orbit.recenter({0,.5f,.8660254f}));
    CHECK(orbit.eye(3.5f).z==3.5f);
}
