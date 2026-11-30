#pragma once

#include <cstdint>

namespace trigger {

class Dwell {
public:
    void reset() { *this = {}; }

    uint64_t observe(bool hit, uint64_t target, uint64_t stampUs) {
        if (!hit || !stampUs) {
            reset();
            return 0;
        }

        if (!firstHit_ || target_ != target || stampUs < lastHit_ || stampUs - lastHit_ > kMaxSampleGapUs) {
            target_ = target;
            firstHit_ = stampUs;
        }
        lastHit_ = stampUs;
        return stampUs - firstHit_;
    }

private:
    static constexpr uint64_t kMaxSampleGapUs = 50000;
    uint64_t target_ = 0, firstHit_ = 0, lastHit_ = 0;
};

// A click must see a camera sample acquired after pending aim output settled.
class AimClickGate {
public:
    void sent(uint64_t at, bool immediate = false) { sentAt_ = at; settledAt_ = immediate ? at : 0; }
    void reset() { *this = {}; }
    bool ready(uint64_t cameraAt, uint64_t idleAt) {
        if (!sentAt_) return true;
        if (idleAt >= sentAt_ && !settledAt_) settledAt_ = idleAt;
        return settledAt_ && cameraAt > settledAt_;
    }

private:
    uint64_t sentAt_ = 0, settledAt_ = 0;
};

}
