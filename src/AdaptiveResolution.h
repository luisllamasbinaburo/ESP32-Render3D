// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
namespace render3d {
// Feed complete frame costs in microseconds. Call reset after a scene change.
class AdaptiveResolution {
    uint32_t budget_,sum_=0;
    int frames_=0,level_=0,fast_=0;
public:
    explicit AdaptiveResolution(uint32_t budgetUs=33333):budget_(budgetUs) {}
    int width() const { return 160-32*level_; }
    int height() const { return 90-18*level_; }
    void reset() { sum_=frames_=level_=fast_=0; }
    bool observe(uint32_t us) {
        sum_+=us>1000000?1000000:us;
        if(++frames_<24) return false;
        uint32_t average=sum_/24;
        sum_=frames_=0;
        if(average>budget_+budget_/10 && level_<2) {
            ++level_; fast_=0; return true;
        }
        fast_=(average<budget_*3/5 && level_>0)?fast_+1:0;
        if(fast_>=2) { --level_; fast_=0; return true; }
        return false;
    }
};
}
