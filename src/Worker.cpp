// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#include "Render3D.h"
#include <new>
#if defined(ESP_PLATFORM)
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#elif defined(RENDER3D_THREADS)
#include <thread>
#endif

namespace render3d {
#if defined(ESP_PLATFORM) && !CONFIG_FREERTOS_UNICORE
struct Renderer::Worker {
    SemaphoreHandle_t start=xSemaphoreCreateBinary(), done=xSemaphoreCreateBinary();
    void (*job)(void*,int)=nullptr;
    void* data=nullptr;
    ~Worker() {
        if(start) vSemaphoreDelete(start);
        if(done) vSemaphoreDelete(done);
    }
    static void run(void* context) {
        Worker* self=static_cast<Worker*>(context);
        for(;;) {
            xSemaphoreTake(self->start,portMAX_DELAY);
            if(!self->job) break;
            self->job(self->data,1);
            xSemaphoreGive(self->done);
        }
        delete self;
        vTaskDelete(nullptr);
    }
};
#else
struct Renderer::Worker {};
#endif

Renderer::~Renderer() {
#if defined(ESP_PLATFORM) && !CONFIG_FREERTOS_UNICORE
    if(worker_) {
        worker_->job=nullptr;
        xSemaphoreGive(worker_->start);
    }
#endif
}

bool Renderer::setTiles(unsigned size,bool dual) {
    if(size && size!=8 && size!=16 && size!=32 && size!=64) return false;
    if(dual && !size) return false;
#if defined(ESP_PLATFORM) && !CONFIG_FREERTOS_UNICORE
    if(dual && !worker_) {
        Worker* w=new(std::nothrow) Worker;
        if(!w || !w->start || !w->done ||
           xTaskCreatePinnedToCore(Worker::run,"r3d",4096,w,2,nullptr,1-xPortGetCoreID())!=pdPASS) {
            delete w;
            return false;
        }
        worker_=w;
    }
#elif defined(ESP_PLATFORM) || !defined(RENDER3D_THREADS)
    if(dual) return false;
#endif
    tile_=size;
    dual_=dual;
    return true;
}

void Renderer::parallel(void (*job)(void*,int),void* data) {
    if(!dual_) { job(data,0); return; }
#if defined(ESP_PLATFORM) && !CONFIG_FREERTOS_UNICORE
    worker_->job=job;
    worker_->data=data;
    xSemaphoreGive(worker_->start);
    job(data,0);
    xSemaphoreTake(worker_->done,portMAX_DELAY);
#elif defined(RENDER3D_THREADS)
    std::thread second(job,data,1);
    job(data,0);
    second.join();
#endif
}
}
