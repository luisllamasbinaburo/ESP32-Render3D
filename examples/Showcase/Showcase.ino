// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <Render3D.h>
#include "Studio.h"
#include "Orbit.h"
#include "Metal.h"
#include <AdaptiveResolution.h>

using namespace render3d;
constexpr int RENDER_W=160, RENDER_H=90, STRIP_ROWS=8;
Renderer renderer;
OwnedMesh storage;
Mesh current;
studio::Orbit orbit;
constexpr int ORBIT=studio::count;
constexpr int METAL=ORBIT+1;
studio::Metal metal;
int model=METAL,effect=2;
AdaptiveResolution resolution;
bool adaptive=true;
void selectScene() {
    if(model==METAL) { storage.torus(32,16); current=storage.view(); }
    else if(model==ORBIT) { storage.sphere(16,24); current=storage.view(); }
    else current=studio::select(storage,model);
}
bool benchmark=false;
int sample=0;
uint16_t sourceX[320];
Settings settings;
uint16_t* strips[2]={nullptr,nullptr};
int outW=0,outH=0,offsetY=0;
bool ready=false;
float yaw=0;
uint32_t lastMs=0,reportMs=0,frames=0;
uint64_t renderUs=0,displayUs=0;

const char* modeName() { return settings.shading==Shading::Flat?"flat":settings.shading==Shading::Gouraud?"gouraud":"phong"; }

void resizeCanvas() {
    renderer.begin(resolution.width(),resolution.height());
    for(int x=0;x<outW;x++) sourceX[x]=x*renderer.width()/outW;
}

void setup() {
    auto cfg=M5.config(); M5.begin(cfg); Serial.begin(115200);
    M5.Display.setRotation(1); M5.Display.fillScreen(TFT_BLACK);
    outW=M5.Display.width(); outH=outW*RENDER_H/RENDER_W;
    if(outW>320 || outH>M5.Display.height() || !renderer.begin(RENDER_W,RENDER_H)) {
        Serial.println("Display dimensions or allocation failed"); return;
    }
    storage.sphere(24,36); // Reserve the largest mesh once.
    orbit.begin(); metal.begin(); selectScene();
    for(int x=0;x<outW;x++) sourceX[x]=x*RENDER_W/outW;
    offsetY=(M5.Display.height()-outH)/2;
    for(auto& p:strips) {
        p=static_cast<uint16_t*>(heap_caps_malloc(outW*STRIP_ROWS*sizeof(uint16_t),MALLOC_CAP_DMA|MALLOC_CAP_8BIT));
        if(!p) { Serial.println("DMA strip allocation failed"); return; }
    }
    Serial.println("A: model, B: flat / Gouraud / Phong. Hold B: shadow or texture. Hold A: benchmark");
    Serial.println("Metal: B cycles effects. Send r over serial to toggle adaptive resolution.");
    settings.softShadow=true;
    lastMs=reportMs=millis(); ready=true;
}
void pushFrame() {
    const uint16_t* src=renderer.pixels(); int buffer=0;
    M5.Display.startWrite();
    for(int y=0;y<outH;y+=STRIP_ROWS) {
        int rows=std::min(STRIP_ROWS,outH-y); uint16_t* dst=strips[buffer]; buffer^=1;
        for(int j=0;j<rows;j++) for(int x=0;x<outW;x++) {
            uint16_t c=src[((y+j)*renderer.height()/outH)*renderer.width()+sourceX[x]];
            *dst++=uint16_t((c<<8)|(c>>8));
        }
        M5.Display.pushImageDMA(0,offsetY+y,outW,rows,reinterpret_cast<const lgfx::swap565_t*>(strips[buffer^1]));
    }
    M5.Display.waitDMA(); M5.Display.endWrite();
}
void loop() {
    M5.update(); if(!ready) { delay(100); return; }
    bool changed=false;
    if(M5.BtnA.wasHold()) {
        benchmark=!benchmark;
        sample=0;
        changed=true;
    }
    if(!benchmark) {
        if(Serial.available() && Serial.read()=='r') { adaptive=!adaptive; changed=true; }
        if(M5.BtnA.wasClicked()) { model=(model+1)%(METAL+1); changed=true; }
        if(M5.BtnB.wasClicked()) {
            if(model==METAL) effect=(effect+1)%3;
            else settings.shading=static_cast<Shading>((static_cast<int>(settings.shading)+1)%3);
            changed=true;
        }
        if(model!=METAL && M5.BtnB.wasHold()) { settings.shadow=!settings.shadow; changed=true; }
    }
    if(benchmark && (changed || frames==0)) {
        model=sample>=METAL*6?METAL:sample/6;
        if(model==METAL) effect=sample-METAL*6;
        settings.shading=static_cast<Shading>((sample/2)%3);
        settings.shadow=sample%2;
        changed=true;
    }
    if(changed) {
        resolution.reset(); resizeCanvas();
        selectScene();
        reportMs=lastMs=millis(); frames=0; renderUs=displayUs=0; yaw=0;
    }
    uint32_t now=millis(),dt=now-lastMs; lastMs=now;
    yaw+=std::min(dt,100u)*0.0007f;
    if(yaw>6.2831853f) yaw-=6.2831853f;
    uint32_t t=micros();
    bool ok;
    if(model==METAL) ok=metal.draw(renderer,current,yaw,effect);
    else if(model==ORBIT) ok=orbit.draw(renderer,current,yaw,settings,settings.shadow);
    else {
        float pitch=studio::pose(settings,model,yaw);
        ok=renderer.draw(current,yaw,pitch,settings);
    }
    if(!ok) { ready=false; Serial.println("Render failed"); return; }
    renderUs+=micros()-t;
    t=micros(); pushFrame(); displayUs+=micros()-t; frames++;
    if(!benchmark && adaptive && resolution.observe((millis()-now)*1000)) {
        resizeCanvas();
        reportMs=millis(); frames=0; renderUs=displayUs=0;
        return;
    }
    now=millis();
    if(now-reportMs>=3000) {
        Mesh mesh=current; Stats stats=renderer.stats();
        Serial.printf("%dx%d %s %s %s=%d: %.1f FPS, render %.1f ms, display %.1f ms, %u vertices, %u triangles, %u visible, %u pixels, renderer %u bytes, free heap %u\n",
          renderer.width(),renderer.height(),model==METAL?"metal":model==ORBIT?"orbit":studio::name(model),
          model==METAL?"phong":modeName(),model==METAL?"effect":model==ORBIT?"texture":"shadow",model==METAL?effect:int(settings.shadow),frames*1000.f/(now-reportMs),renderUs/(frames*1000.f),displayUs/(frames*1000.f),
          unsigned(mesh.vertexCount+(model==ORBIT?432:0)),unsigned(mesh.triangleCount+(model==ORBIT?664:0)),unsigned(stats.triangles),unsigned(stats.pixels),unsigned(renderer.memoryBytes()),unsigned(ESP.getFreeHeap()));
        if(benchmark && ++sample==METAL*6+3) { benchmark=false; Serial.println("Benchmark complete"); }
        frames=0; renderUs=displayUs=0; reportMs=millis();
    }
}
