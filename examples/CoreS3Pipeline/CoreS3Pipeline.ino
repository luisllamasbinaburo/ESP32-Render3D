// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <Render3D.h>
#include "Models.h"
#include <ImuOrbit.h>

using namespace render3d;
Renderer engine;
ImuOrbit orbit;
bool tracking=false,imuReady=false;
uint32_t imuTime=0,samples=0;
Vec3 gravity{},rates{};
void sampleMotion() {
    if(!M5.Imu.isEnabled() || !(M5.Imu.update() & 3)) return;
    auto data=M5.Imu.getImuData();
    gravity={data.accel.x,data.accel.y,data.accel.z};
    rates={data.gyro.x,data.gyro.y,data.gyro.z};
    float dt=uint32_t(data.usec-imuTime)*1.e-6f;
    imuTime=data.usec;
    if(!imuReady) imuReady=orbit.recenter(gravity);
    else if(orbit.update(gravity,rates,dt)) ++samples;
}
M5Canvas overlay(&M5.Display);
uint16_t* frame=nullptr;
bool pending=false,ready=false,hud=true,dual=false;
int detail=0,style=5,width=160;
float angle=0,fps=0;
uint32_t shown=0,last=0,frames=0;
const char* styles[]={"Flat","Gouraud","Phong","Floor","Self PCF","Edges"};

SemaphoreHandle_t sendFrame,frameFree;
void displayTask(void*) {
    for(;;) {
        xSemaphoreTake(sendFrame,portMAX_DELAY);
        M5.Display.startWrite();
        M5.Display.pushImageDMA(0,0,320,240,reinterpret_cast<const lgfx::swap565_t*>(frame));
        M5.Display.waitDMA();
        M5.Display.endWrite();
        xSemaphoreGive(frameFree);
    }
}
void finishTransfer() {
    if(!pending) return;
    xSemaphoreTake(frameFree,portMAX_DELAY);
    pending=false;
}

// The panel reads internal DMA memory while the renderer rewrites its own
// RGB565 buffer in PSRAM. Only the copy into frame must wait for the LCD.
void presentFrame() {
    finishTransfer();
    const uint16_t* src=engine.pixels();
    for(int y=0;y<240;y++) {
        const uint16_t* row=src+(width==160?y/2:y)*width;
        uint16_t* out=frame+y*320;
        for(int x=0;x<width;x++) {
            uint16_t c=row[x];
            c=(c<<8)|(c>>8);
            *out++=c;
            if(width==160) *out++=c;
        }
    }
    if(hud) {
        overlay.fillScreen(TFT_BLACK);
        overlay.setCursor(5,3);
        overlay.printf("%s %s%u  %dx%d  %s  %.1f FPS",
            !imuReady?"NO IMU":tracking?"IMU | RESET":"AUTO > IMU",detail==3?"L":"",
            unsigned(engine.stats().inputTriangles),width,width*3/4,styles[style],fps);
        memcpy(frame,overlay.getBuffer(),320*14*2);
        overlay.fillScreen(TFT_BLACK);
        overlay.setCursor(20,3);
        overlay.print("DETAIL          RESOLUTION        LIGHTING");
        memcpy(frame+320*226,overlay.getBuffer(),320*14*2);
    }
    xSemaphoreGive(sendFrame);
    pending=true;
}

void setup() {
    auto cfg=M5.config();
    cfg.internal_imu=true;
    M5.begin(cfg);
    Serial.begin(115200);
    M5.Display.setRotation(0);
    if(M5.Display.width()!=320) M5.Display.setRotation(1);
    M5.Display.fillScreen(TFT_BLACK);
    frame=static_cast<uint16_t*>(heap_caps_malloc(320*240*2,MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
    overlay.setColorDepth(16);
    if(!frame || !ESP.getPsramSize() || M5.Display.width()!=320 || M5.Display.height()!=240 ||
       !overlay.createSprite(320,14) || !initModels() || !engine.begin(160,120)) {
        M5.Display.print("Check PSRAM and DMA memory");
        return;
    }
    overlay.setTextColor(TFT_WHITE,TFT_BLACK);
    dual=engine.setTiles(32,true);
    sendFrame=xSemaphoreCreateBinary();
    frameFree=xSemaphoreCreateBinary();
    if(!sendFrame || !frameFree ||
       xTaskCreatePinnedToCore(displayTask,"display",4096,nullptr,1,nullptr,0)!=pdPASS) return;
    shown=last=millis();
    ready=true;
}

void loop() {
    if(!ready) {
        finishTransfer();
        Serial.printf("FAIL dma=%p heap=%u\n",frame,ESP.getFreeHeap());
        delay(1000);
        return;
    }
    M5.update();
    sampleMotion();
    auto touch=M5.Touch.getDetail();
    if(touch.wasHold()) hud=!hud;
    if(touch.wasClicked()) {
        if(touch.y<50) {
            if(tracking && touch.x>=160) orbit.recenter(gravity);
            else if(tracking) tracking=false;
            else if(imuReady) tracking=orbit.recenter(gravity);
        } else if(touch.x<107) detail=(detail+1)%4;
        else if(touch.x<214) {
            width=width==160?320:160;
            engine.begin(width,width*3/4);
        } else style=(style+1)%6;
    }
    uint32_t now=millis();
    if(!tracking) angle+=min(uint32_t(120),uint32_t(now-last))*.00072f;
    if(angle>6.2831853f) angle-=6.2831853f;
    last=now;

    Instance obj;
    obj.mesh=models[detail%3];
    obj.yaw=angle;
    obj.pitch=.58f+.23f*sinf(2*angle);
    auto& mat=obj.material;
    mat.shading=Shading(min(style,2));
    mat.shadow=style==3;
    mat.softShadow=style>=3;
    mat.shadowMapSize=style==4?96:0;
    mat.fillRGB={44,74,128};
    mat.rim=.24f;
    mat.zoom=1.12f;
    Camera camera;
    LodLevel lod[]={{models[0],width*.37f,nullptr},{models[1],width*.26f,nullptr},{models[2],0,nullptr}};
    if(detail==3) {
        obj.levels=lod;
        obj.levelCount=3;
        camera.eye={sinf(angle),.3f,4.8f+1.6f*sinf(angle)};
    }
    if(tracking) camera.eye=orbit.eye(detail==3?4.8f:3.5f);
    engine.setEdges(style==5?.72f:0.f,width==160?1:2,.005f);
    if(!engine.setCamera(camera) || !engine.drawScene(&obj,1)) {ready=false;return;}
    presentFrame();
    ++frames;
    uint32_t elapsed=millis()-shown;
    if(elapsed>=2000) {
        fps=frames*1000.f/elapsed;
        auto st=engine.stats();
        Serial.printf("ASYNC fps=%.2f w=%d mode=%d dual=%d worker=%u tiles=%u tris=%u map=%u heap=%u\n",
            fps,width,style,int(dual),st.workerTiles,st.tiles,st.inputTriangles,st.shadowPixels,ESP.getFreeHeap());
        Serial.printf("IMU ready=%d active=%d samples=%u g=%.2f %.2f %.2f eye=%.2f %.2f %.2f\n",
            int(imuReady),int(tracking),unsigned(samples),gravity.x,gravity.y,gravity.z,
            camera.eye.x,camera.eye.y,camera.eye.z);
        shown=millis();
        frames=0;
    }
    delay(1);
}
