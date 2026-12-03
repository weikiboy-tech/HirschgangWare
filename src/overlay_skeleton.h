#pragma once
#include "dayz_camera.h"
#include <algorithm>
#include <array>
#include <utility>

namespace overlay_skeleton {

inline bool sameSource(uint64_t sampled, uint64_t observed, bool observedRead) {
    return observedRead && sampled && sampled == observed;
}

struct SampleDue {
    bool position, pose;
};

inline SampleDue samplesDue(bool positionDue, bool poseEligible, uint64_t lastAcceptedPose,
                            uint64_t now, uint64_t poseInterval) {
    const bool poseDue = poseEligible && !dayz_camera::fresh(lastAcceptedPose, now, poseInterval);
    return {positionDue || poseDue, poseDue};
}

struct PoseSource {
    uint64_t skel = 0, anim = 0, arr = 0;
    bool matches(const PoseSource& observed) const {
        return skel && anim && arr && skel == observed.skel && anim == observed.anim && arr == observed.arr;
    }
};

inline bool freshPose(uint64_t sampledAt, uint64_t now, uint64_t boneInterval) {
    // The visual cadence is independent of input. Bound temporary read gaps.
    return dayz_camera::fresh(sampledAt, now, 6 * boneInterval);
}

struct LegJoint {
    int base, thigh;
    bool valid() const { return base >= 0 && thigh >= 0; }
};

inline LegJoint upperLeg(int pelvis, int spine, int hip) {
    return {pelvis >= 0 ? pelvis : spine, hip};
}

inline float distanceSquared(dayz_camera::Vec3 a, dayz_camera::Vec3 b) {
    const dayz_camera::Vec3 delta{a.x - b.x, a.y - b.y, a.z - b.z};
    return dayz_camera::dot(delta, delta);
}

inline bool validPosition(dayz_camera::Vec3 point) {
    return dayz_camera::finite(point) && std::abs(point.x) <= 50000.f && std::abs(point.z) <= 50000.f;
}

inline dayz_camera::Vec3 validatedJoint(dayz_camera::Vec3 joint, dayz_camera::Vec3 root) {
    return distanceSquared(joint, root) < 25.f ? joint : dayz_camera::Vec3{NAN, NAN, NAN};
}

template<size_t JointCount, size_t LinkCount>
bool hasMeasuredLink(const std::array<dayz_camera::Vec3, JointCount>& joints,
                     const std::pair<int, int> (&links)[LinkCount], int inferredJoint) {
    return std::any_of(std::begin(links), std::end(links), [&](const auto& link) {
        return link.first != inferredJoint && link.second != inferredJoint &&
            dayz_camera::finite(joints[link.first]) && dayz_camera::finite(joints[link.second]);
    });
}

inline bool visibleHip(dayz_camera::Vec3 hip, dayz_camera::Vec3 root, dayz_camera::Vec3 foot,
                       dayz_camera::Vec3 spine) {
    return dayz_camera::finite(hip) &&
        (!dayz_camera::finite(root) || distanceSquared(hip, root) > .10f * .10f) &&
        (!dayz_camera::finite(foot) || distanceSquared(hip, foot) > .16f * .16f) &&
        (!dayz_camera::finite(spine) || distanceSquared(hip, spine) < .9f * .9f);
}

inline bool visibleKnee(dayz_camera::Vec3 knee, dayz_camera::Vec3 foot) {
    if (!dayz_camera::finite(knee)) return false;
    if (!dayz_camera::finite(foot)) return true;
    const float lowerLeg = distanceSquared(knee, foot);
    return lowerLeg > .06f * .06f && lowerLeg < .9f * .9f;
}

inline bool crossedHips(dayz_camera::Vec3 leftHip, dayz_camera::Vec3 rightHip,
                        dayz_camera::Vec3 leftKnee, dayz_camera::Vec3 rightKnee,
                        dayz_camera::Vec3 leftShoulder, dayz_camera::Vec3 rightShoulder) {
    for (const auto& point : {leftHip, rightHip, leftKnee, rightKnee, leftShoulder, rightShoulder})
        if (!dayz_camera::finite(point)) return false;
    const dayz_camera::Vec3 hips{rightHip.x-leftHip.x, rightHip.y-leftHip.y, rightHip.z-leftHip.z};
    const dayz_camera::Vec3 shoulders{rightShoulder.x-leftShoulder.x, rightShoulder.y-leftShoulder.y, rightShoulder.z-leftShoulder.z};
    const float dot = dayz_camera::dot(hips, shoulders);
    if (dot >= 0 || dot * dot <= .25f * dayz_camera::dot(hips, hips) * dayz_camera::dot(shoulders, shoulders))
        return false;
    const float left = distanceSquared(rightHip, leftKnee);
    const float right = distanceSquared(leftHip, rightKnee);
    return left + .02f < distanceSquared(leftHip, leftKnee) &&
        right + .02f < distanceSquared(rightHip, rightKnee);
}

inline bool hipOnOtherSide(dayz_camera::Vec3 hip, dayz_camera::Vec3 spine,
                           dayz_camera::Vec3 ownKnee, dayz_camera::Vec3 otherKnee,
                           dayz_camera::Vec3 ownShoulder, dayz_camera::Vec3 otherShoulder) {
    for (const auto& point : {hip, spine, ownKnee, otherKnee, ownShoulder, otherShoulder})
        if (!dayz_camera::finite(point)) return false;
    const dayz_camera::Vec3 side{otherShoulder.x-ownShoulder.x, otherShoulder.y-ownShoulder.y,
                               otherShoulder.z-ownShoulder.z};
    const dayz_camera::Vec3 fromSpine{hip.x-spine.x, hip.y-spine.y, hip.z-spine.z};
    const float lateral = dayz_camera::dot(fromSpine, side);
    return lateral > 0 && lateral * lateral > .04f * .04f * dayz_camera::dot(side, side) &&
        distanceSquared(hip, otherKnee) + .025f < distanceSquared(hip, ownKnee);
}

struct Bounds {
    float left = 0, top = 0, right = 0, bottom = 0;
    unsigned points = 0;

    void add(float x, float y) {
        if (!points++) {
            left = right = x;
            top = bottom = y;
        } else {
            left = (std::min)(left, x);
            right = (std::max)(right, x);
            top = (std::min)(top, y);
            bottom = (std::max)(bottom, y);
        }
    }

    bool intersects(float width, float height) const {
        return points && right >= 0 && bottom >= 0 && left < width && top < height;
    }
};

// Bone zero is the model root. Drawing it as the pelvis can connect the torso
// and thighs to the ground. The midpoint of the two hips follows the pose.
inline bool pelvis(dayz_camera::Vec3 left, dayz_camera::Vec3 right, dayz_camera::Vec3 root,
                   dayz_camera::Vec3& point) {
    const auto same = [](dayz_camera::Vec3 a, dayz_camera::Vec3 b) {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    };
    if (!dayz_camera::finite(left) || !dayz_camera::finite(right) ||
        same(left, right) || same(left, root) || same(right, root)) return false;
    point = {left.x * .5f + right.x * .5f, left.y * .5f + right.y * .5f, left.z * .5f + right.z * .5f};
    return true;
}

}
