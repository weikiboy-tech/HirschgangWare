#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

namespace aim_assist {

struct Move {
    int x = 0, y = 0;
};

struct ControllerTuning {
    double smoothMs;
    double strength;
    double maxSpeed;
    double maxAccel;
};

struct ControllerLimits {
    double maxStepSeconds = .05;
    int countsPerStep = 127;
    double countsPerSecond = std::numeric_limits<double>::infinity();
};

// Takes a correction in calibrated counts and returns a proposal. The caller
// owns the clock, device pacing, and the decision to emit a command.
class Controller {
    double vx_ = 0, vy_ = 0, rx_ = 0, ry_ = 0;

public:
    void reset() { vx_ = vy_ = rx_ = ry_ = 0; }

    void discardReversedVelocity(bool horizontal, bool vertical) {
        if (horizontal) vx_ = rx_ = 0;
        if (vertical) vy_ = ry_ = 0;
    }

    double speed() const { return std::hypot(vx_, vy_); }

    Move step(double ex, double ey, double dt, const ControllerTuning& tuning,
              const ControllerLimits& limits = {}, double acquisition = 0.) {
        if (!std::isfinite(ex) || !std::isfinite(ey) || !std::isfinite(dt) ||
            dt <= 0 || dt > limits.maxStepSeconds || tuning.strength <= 0) {
            reset();
            return {};
        }
        const double distance = std::hypot(ex, ey);
        if (distance == 0) {
            reset();
            return {};
        }

        // Build velocity faster while far off target and recover the full
        // configured smoothing as the error shrinks.
        const double transition = .018 + .0002 * tuning.smoothMs * (1. - .60 * std::clamp(acquisition, 0., 1.));
        const double targetSpeed = std::min({distance * tuning.strength / .10, tuning.maxSpeed,
            limits.countsPerSecond, std::sqrt(2 * tuning.maxAccel * distance)});
        const double tx = ex / distance * targetSpeed, ty = ey / distance * targetSpeed;

        // Integrate over the interval, including the velocity at its start.
        const double alpha = -std::expm1(-dt / transition);
        double dx = (tx - vx_) * alpha, dy = (ty - vy_) * alpha;
        const double change = std::hypot(dx, dy), limit = tuning.maxAccel * dt;
        const bool accelLimited = change > limit;
        if (accelLimited) {
            dx *= limit / change;
            dy *= limit / change;
        }
        const double average = accelLimited ? .5 : std::clamp(1. / alpha - transition / dt, 0., 1.);
        double mx = (vx_ + dx * average) * dt, my = (vy_ + dy * average) * dt;
        vx_ += dx;
        vy_ += dy;

        // Drop residual or attempted motion that points away from the error.
        if (rx_ * ex < 0) rx_ = 0;
        if (ry_ * ey < 0) ry_ = 0;
        if (mx * ex <= 0) { mx = 0; rx_ = 0; }
        if (my * ey <= 0) { my = 0; ry_ = 0; }
        if (std::abs(mx) > std::abs(ex) && mx * ex > 0) mx = ex;
        if (std::abs(my) > std::abs(ey) && my * ey > 0) my = ey;
        rx_ += mx;
        ry_ += my;

        const double ix = std::trunc(rx_), iy = std::trunc(ry_);
        const double cap = limits.countsPerStep;
        Move out{int(std::clamp(ix, -cap, cap)), int(std::clamp(iy, -cap, cap))};
        // Keep sub-count fractions instead of carrying over whole commands.
        if (std::abs(ix) > cap) rx_ = out.x + (rx_ - ix);
        if (std::abs(iy) > cap) ry_ = out.y + (ry_ - iy);
        if (out.x * ex > 0 && std::abs(out.x) > std::abs(ex)) { out.x = 0; rx_ = 0; }
        if (out.y * ey > 0 && std::abs(out.y) > std::abs(ey)) { out.y = 0; ry_ = 0; }
        rx_ -= out.x;
        ry_ -= out.y;
        return out;
    }
};

}
