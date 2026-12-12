// Copyright 2026 Luis Llamas. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "Render3D.h"
#include <cmath>

namespace render3d {
// Relative, gravity-corrected orientation. The reference is the device pose
// on entry, so the screen can be flat, inclined or upright.
class ImuOrbit {
    Vec3 gravity_{},bias_{},q_{};
    float w_=1,yaw_=0,previous_=0,pitch_=0;
    bool valid_=false;
    static Vec3 plus(Vec3 a,Vec3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
    static Vec3 scale(Vec3 a,float k) { return {k*a.x,k*a.y,k*a.z}; }
    static float dot3(Vec3 a,Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
    static Vec3 cross3(Vec3 a,Vec3 b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
    Vec3 rotateBy(Vec3 v,Vec3 axis) const {
        Vec3 t=scale(cross3(axis,v),2);
        return plus(v,plus(scale(t,w_),cross3(axis,t)));
    }
public:
    bool recenter(Vec3 accel) {
        float g=dot3(accel,accel);
        if(!(g>.49f && g<1.69f)) return false;
        gravity_=scale(accel,1/sqrtf(g));
        q_={}; w_=1;
        yaw_=previous_=pitch_=0;
        valid_=true;
        return true;
    }

    // Acceleration in g, gyroscope in degrees/second, elapsed time in seconds.
    bool update(Vec3 accel,Vec3 gyro,float dt) {
        if(!(dt>0 && dt<=.25f && dot3(gyro,gyro)<16000000.f)) return false;
        if(!valid_) return recenter(accel);
        float g=dot3(accel,accel);
        Vec3 omega=plus(gyro,scale(bias_,-1));
        if(g>.96f && g<1.04f && dot3(omega,omega)<1.44f) {
            bias_=plus(bias_,scale(omega,dt*.65f));
            omega={};
        }
        omega=scale(omega,.017453293f);
        // Reject strong linear accelerations. Gravity cannot correct heading.
        if(g>.81f && g<1.21f) {
            Vec3 expected=rotateBy(gravity_,scale(q_,-1));
            Vec3 error=cross3(scale(accel,1/sqrtf(g)),expected);
            omega=plus(omega,scale(error,1.8f));
        }
        Vec3 dq=scale(omega,.5f*dt);
        float next=w_-dot3(q_,dq);
        q_=plus(q_,plus(scale(dq,w_),cross3(q_,dq)));
        float norm=1/sqrtf(next*next+dot3(q_,q_));
        w_=next*norm;
        q_=scale(q_,norm);
        Vec3 forward=rotateBy({0,0,1},q_);
        float a=atan2f(forward.x,forward.z);
        float delta=a-previous_;
        if(delta>3.14159265f) delta-=6.2831853f;
        if(delta< -3.14159265f) delta+=6.2831853f;
        previous_=a;
        yaw_+=delta;
        pitch_=atan2f(forward.y,sqrtf(forward.x*forward.x+forward.z*forward.z));
        return true;
    }

    Vec3 eye(float radius,float horizontal=2.4f,float vertical=1.65f) const {
        float a=yaw_*horizontal;
        float b=fmaxf(-1.30f,fminf(1.30f,pitch_*vertical));
        return {radius*cosf(b)*sinf(a),radius*sinf(b),radius*cosf(b)*cosf(a)};
    }
};
}
