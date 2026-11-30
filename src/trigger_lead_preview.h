#pragma once

#include "dayz_camera.h"
#include <algorithm>
#include <optional>

namespace trigger_lead {
struct Measurement {
    int rangeM = 0;
    int flightMs = 0;
    int liftCm = 0;
};

struct Profile {
    Measurement nearSample, farSample;
    bool valid() const {
        return nearSample.rangeM > 0 && farSample.rangeM > nearSample.rangeM &&
            farSample.rangeM <= 1500 && nearSample.flightMs > 0 &&
            farSample.flightMs >= nearSample.flightMs && farSample.flightMs <= 5000 &&
            nearSample.liftCm >= -10000 && nearSample.liftCm <= 10000 &&
            farSample.liftCm >= -10000 && farSample.liftCm <= 10000;
    }
};

struct Estimate {
    dayz_camera::Vec3 point{};
    float flightMs = 0;
};

inline std::optional<Estimate> estimate(const Profile& profile, float range, dayz_camera::Vec3 position,
                                        dayz_camera::Vec3 velocity, uint64_t movedAt, uint64_t now) {
    if (!profile.valid() || !std::isfinite(range) || range < profile.nearSample.rangeM ||
        range > profile.farSample.rangeM || !dayz_camera::finite(position) || !dayz_camera::finite(velocity) ||
        velocity.x * velocity.x + velocity.z * velocity.z > 225.f || !movedAt || movedAt > now) return {};
    const auto& nearSample = profile.nearSample;
    const auto& farSample = profile.farSample;
    const float mix = (range - nearSample.rangeM) / (farSample.rangeM - nearSample.rangeM);
    const float flightMs = nearSample.flightMs + mix * (farSample.flightMs - nearSample.flightMs);
    const float liftM = (nearSample.liftCm + mix * (farSample.liftCm - nearSample.liftCm)) * 0.01f;
    // The shared reader timestamps the last changed position. Identical fresh
    // root reads indicate a stop, so retire the old velocity instead of drifting.
    const float weight = std::clamp((150000.f - float(now - movedAt)) / 115000.f, 0.f, 1.f);
    const float forwardSeconds = flightMs * 0.001f * weight;
    position.x += velocity.x * forwardSeconds;
    position.z += velocity.z * forwardSeconds;
    position.y += liftM;
    return Estimate{position, flightMs};
}
}
