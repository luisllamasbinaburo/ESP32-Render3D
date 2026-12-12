// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <Render3D.h>
#include "Teapot.h"

using namespace render3d;
constexpr int RENDER_W=160, RENDER_H=90, STRIP_ROWS=8;
Renderer renderer;
OwnedMesh sphere,torus;
Settings settings;
uint16_t* strips[2]={nullptr,nullptr};
int outW=0,outH=0,offsetY=0,model=0;
bool ready=false;
float yaw=0;
uint32_t lastMs=0,reportMs=0,frames=0;
uint64_t renderUs=0,displayUs=0;

Mesh currentMesh() { return model==0?sphere.view():model==1?torus.view():Teapot; }
const char* modelName() { return model==0?"sphere":model==1?"torus":"teapot"; }
const char* modeName() { return settings.shading==Shading::Flat?"flat":settings.shading==Shading::Gouraud?"gouraud":"phong"; }

void setup() {
    auto cfg=M5.config(); M5.begin(cfg); Serial.begin(115200);
    M5.Display.setRotation(1); M5.Display.fillScreen(TFT_BLACK);
    outW=M5.Display.width(); outH=outW*RENDER_H/RENDER_W;
    if(outH>M5.Display.height() || !renderer.begin(RENDER_W,RENDER_H) || !sphere.sphere(24,36) || !torus.torus(40,20)) {
        Serial.println("Display dimensions or allocation failed"); return;
    }
    offsetY=(M5.Display.height()-outH)/2;
    for(auto& p:strips) {
        p=static_cast<uint16_t*>(heap_caps_malloc(outW*STRIP_ROWS*sizeof(uint16_t),MALLOC_CAP_DMA|MALLOC_CAP_8BIT));
        if(!p) { Serial.println("DMA strip allocation failed"); return; }
    }
    Serial.println("A: model, B: flat / Gouraud / Phong. Hold B: shadow on/off");
    lastMs=reportMs=millis(); ready=true;
}
void pushFrame() {
    const uint16_t* src=renderer.pixels(); int buffer=0;
    M5.Display.startWrite();
    for(int y=0;y<outH;y+=STRIP_ROWS) {
        int rows=std::min(STRIP_ROWS,outH-y); uint16_t* dst=strips[buffer]; buffer^=1;
        for(int j=0;j<rows;j++) for(int x=0;x<outW;x++) {
            uint16_t c=src[((y+j)*RENDER_H/outH)*RENDER_W+x*RENDER_W/outW];
            *dst++=uint16_t((c<<8)|(c>>8));
        }
        M5.Display.pushImageDMA(0,offsetY+y,outW,rows,reinterpret_cast<const lgfx::swap565_t*>(strips[buffer^1]));
    }
    M5.Display.waitDMA(); M5.Display.endWrite();
}
void loop() {
    M5.update(); if(!ready) { delay(100); return; }
    if(M5.BtnA.wasClicked()) model=(model+1)%3;
    if(M5.BtnB.wasClicked()) settings.shading=static_cast<Shading>((static_cast<int>(settings.shading)+1)%3);
    if(M5.BtnB.wasHold()) settings.shadow=!settings.shadow;
    uint32_t now=millis(),dt=now-lastMs; lastMs=now;
    yaw+=std::min(dt,100u)*0.0007f;
    if(yaw>6.2831853f) yaw-=6.2831853f;
    uint32_t t=micros(); renderer.draw(currentMesh(),yaw,-.35f,settings); renderUs+=micros()-t;
    t=micros(); pushFrame(); displayUs+=micros()-t; frames++;
    if(now-reportMs>=3000) {
        Mesh mesh=currentMesh(); Stats stats=renderer.stats();
        Serial.printf("%s %s shadow=%d: %.1f FPS, render %.1f ms, display %.1f ms, %u vertices, %u triangles, %u visible, %u pixels, renderer %u bytes, free heap %u\n",
          modelName(),modeName(),settings.shadow,frames*1000.f/(now-reportMs),renderUs/(frames*1000.f),displayUs/(frames*1000.f),
          unsigned(mesh.vertexCount),unsigned(mesh.triangleCount),unsigned(stats.triangles),unsigned(stats.pixels),unsigned(renderer.memoryBytes()),unsigned(ESP.getFreeHeap()));
        frames=0; renderUs=displayUs=0; reportMs=now;
    }
}
