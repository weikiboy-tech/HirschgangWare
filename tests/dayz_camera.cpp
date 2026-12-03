#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../src/dayz_camera.h"
#include "../src/overlay_motion.h"
#include "../src/overlay_skeleton.h"
#include "../src/trigger.h"
#include "../src/trigger_dwell.h"
#include "../src/trigger_geometry.h"

#include <winsock2.h>
#include <windows.h>
#include "../src/clock.h"
#include "../src/crosshair.h"
#include "../src/overlay_viewport.h"

#include <array>
#include <cassert>
#include <cstdio>
#include <limits>

using namespace dayz_camera;

void testIndependentPoseSchedule() {
    using namespace overlay_skeleton;
    constexpr uint64_t previous = 1000000, interval = 33000;
    const auto beforeDue = samplesDue(false, true, previous, previous + interval - 1, interval);
    assert(!beforeDue.position && !beforeDue.pose);
    const auto poseDue = samplesDue(false, true, previous, previous + interval, interval);
    assert(poseDue.position && poseDue.pose);
    // A failed attempt leaves the last accepted timestamp untouched.
    const auto retry = samplesDue(false, true, previous, previous + interval + 1, interval);
    assert(retry.position && retry.pose);
    const auto afterSuccess = samplesDue(true, true, previous + interval, previous + interval + 1, interval);
    assert(afterSuccess.position && !afterSuccess.pose);
    assert(!samplesDue(false, false, 0, previous, interval).pose);
    assert(samplesDue(false, true, 0, previous, interval).pose);

    const PoseSource source{11, 12, 13};
    assert(source.matches({11, 12, 13}));
    assert(!source.matches({11, 12, 14}));
    assert(!source.matches({11, 14, 13}));
    assert(!source.matches({14, 12, 13}));
    assert(!PoseSource{}.matches({}));
    assert(!validPosition({NAN, 1.f, 200.f}));

    const Vec3 root{0, 0, 10};
    const Vec3 missing{NAN, NAN, NAN};
    const std::pair<int, int> links[]{{0, 1}, {1, 2}, {2, 3}};
    std::array joints{Vec3{0, 1.8f, 10}, Vec3{0, 1.6f, 10}, Vec3{0, 1.1f, 10},
                      validatedJoint({500, 0, 10}, root)};
    assert(!finite(joints[3]));
    assert(hasMeasuredLink(joints, links, 3));
    joints[0] = missing;
    assert(hasMeasuredLink(joints, links, 3));
    joints[1] = missing;
    joints[3] = root;
    assert(!hasMeasuredLink(joints, links, 3));
}

void testSkeletonPelvis() {
    Vec3 point{};
    const Vec3 root{0, 0, 10};
    assert(overlay_skeleton::pelvis({-.2f, 1.f, 10.f}, {.2f, 1.f, 10.f}, root, point));
    assert(point.x == 0 && point.y == 1.f && point.z == 10.f);
    assert(overlay_skeleton::pelvis({9.f, .25f, -31.f}, {9.f, .25f, -30.5f}, {8.f, 0, -30.5f}, point));
    assert(point.x == 9.f && point.y == .25f && point.z == -30.75f);
    assert(!overlay_skeleton::pelvis({NAN, 0, 0}, {.2f, 1.f, 10.f}, root, point));
    assert(!overlay_skeleton::pelvis(root, {.2f, 1.f, 10.f}, root, point));
    assert(!overlay_skeleton::pelvis({.2f, 1.f, 10.f}, {.2f, 1.f, 10.f}, root, point));
    assert(overlay_skeleton::freshPose(100000, 133000, 33000));
    assert(overlay_skeleton::freshPose(100000, 199000, 33000));
    assert(!overlay_skeleton::freshPose(100000, 298000, 33000));
    assert(!overlay_skeleton::freshPose(0, 100000, 33000));
    assert(!overlay_skeleton::freshPose(100001, 100000, 33000));
    assert(overlay_skeleton::sameSource(0x10000, 0x10000, true));
    assert(!overlay_skeleton::sameSource(0x10000, 0x20000, true));
    assert(!overlay_skeleton::sameSource(0x10000, 0x10000, false));
    assert(!overlay_skeleton::sameSource(0, 0, true));
    const overlay_skeleton::LegJoint left{3, 10}, right{3, 13};
    assert(left.valid() && left.base == 3 && left.thigh == 10);
    assert(right.valid() && right.base == 3 && right.thigh == 13);
    const overlay_skeleton::LegJoint noPelvis{-1, 13}, noHip{3, -1};
    assert(!noPelvis.valid() && !noHip.valid());
    const auto fromSpine = overlay_skeleton::upperLeg(-1, 2, 13);
    assert(fromSpine.valid() && fromSpine.base == 2 && fromSpine.thigh == 13);
    assert(!overlay_skeleton::upperLeg(-1, 2, -1).valid());
    const Vec3 foot{.18f, .03f, 10.f}, spine{0.f, 1.33f, 10.f};
    assert(!overlay_skeleton::visibleHip({.03f, .03f, 10.f}, root, foot, spine));
    assert(!overlay_skeleton::visibleHip(foot, root, foot, spine));
    assert(overlay_skeleton::visibleHip({.18f, .85f, 10.f}, root, foot, spine));
    assert(overlay_skeleton::visibleHip({.18f, .25f, 10.f}, root, {.18f, .03f, 10.85f}, {0.f, .3f, 9.5f}));
    assert(!overlay_skeleton::visibleKnee(foot, foot));
    assert(overlay_skeleton::visibleKnee({.18f, .43f, 10.f}, foot));
    const Vec3 leftHip{-.2f, .87f, 10.f}, rightHip{.2f, .87f, 10.f};
    const Vec3 leftKnee{-.2f, .45f, 10.f}, rightKnee{.2f, .45f, 10.f};
    const Vec3 leftShoulder{-.28f, 1.44f, 10.f}, rightShoulder{.28f, 1.44f, 10.f};
    assert(overlay_skeleton::crossedHips(rightHip, leftHip, leftKnee, rightKnee, leftShoulder, rightShoulder));
    assert(!overlay_skeleton::crossedHips(leftHip, rightHip, rightKnee, leftKnee, leftShoulder, rightShoulder));
    assert(!overlay_skeleton::crossedHips(rightHip, leftHip, {NAN,0,0}, rightKnee, leftShoulder, rightShoulder));
    assert(overlay_skeleton::hipOnOtherSide(rightHip, spine, leftKnee, rightKnee, leftShoulder, rightShoulder));
    assert(!overlay_skeleton::hipOnOtherSide(leftHip, spine, leftKnee, rightKnee, leftShoulder, rightShoulder));
    // Recorded close standing pose: slot 25 returned the model origin, while
    // slot 28 was on the right. Slots 29 and 26 align with the measured knees.
    const Vec3 measuredLeft{-.093f, 1.33f-.141f, 10.f};
    const Vec3 measuredRight{.110f, 1.33f-.142f, 10.f};
    const Vec3 misplacedLeft{.107f, 1.33f-.140f, 10.f};
    assert(!overlay_skeleton::visibleHip(root, root, foot, spine));
    assert(overlay_skeleton::hipOnOtherSide(misplacedLeft, spine, leftKnee, rightKnee, leftShoulder, rightShoulder));
    assert(overlay_skeleton::pelvis(measuredLeft, measuredRight, root, point));
    assert(std::fabs(point.x) < .02f && point.y > leftKnee.y && point.y < spine.y);
    overlay_skeleton::Bounds bounds;
    bounds.add(20, 54);
    assert(bounds.intersects(100, 100)); // A single visible point suffices for a marker.
    bounds = {};
    bounds.add(-50, 30);
    assert(!bounds.intersects(100, 100));
    bounds.add(140, 50);
    assert(bounds.intersects(100, 100)); // A partially clipped figure still intersects the image.
    for (const float distance : {20.f, 166.f}) {
        for (const float lens : {.78f, .2f}) {
            const Cam camera{{1,0,0},{0,1,0},{0,0,1},{0,0,0},lens,lens*.5625f};
            const Vec3 bodyRoot{0, 0, distance};
            assert(overlay_skeleton::pelvis({-.18f, .87f, distance}, {.18f, .87f, distance}, bodyRoot, point));
            float hipX=0, hipY=0, footX=0, footY=0;
            assert(toScreen(camera, point, 1920, 1080, hipX, hipY));
            assert(toScreen(camera, bodyRoot, 1920, 1080, footX, footY));
            assert(hipX == footX && hipY < footY);
        }
    }
}

void testVideoAlignment() {
    const RECT full{7,9,1927,1089};
    const RECT original=overlay_viewport::projectInto(full,{});
    assert(EqualRect(&full,&original));
    const RECT odd{5,6,1926,1087};
    const RECT originalOdd=overlay_viewport::projectInto(odd,{});
    assert(EqualRect(&odd,&originalOdd));
    const RECT empty=overlay_viewport::projectInto({},{});
    assert(IsRectEmpty(&empty));

    const RECT mapped=overlay_viewport::projectInto(full,{500,-1000,9000,11000});
    assert(mapped.left==199 && mapped.top==-153 && mapped.right==1927 && mapped.bottom==1035);
    const float cx=crosshair::center(mapped.left,mapped.right);
    const float cy=crosshair::center(mapped.top,mapped.bottom);
    assert(cx==1063 && cy==441);
    for (float lens : {1.f,.20f}) {
        const Cam camera{{1,0,0},{0,1,0},{0,0,1},{0,0,0},lens,lens*.5625f};
        float x=0,y=0;
        assert(toScreen(camera,{0,0,10},float(mapped.right-mapped.left),float(mapped.bottom-mapped.top),x,y));
        assert(x+mapped.left==cx && y+mapped.top==cy);
        assert(toScreen(camera,{lens*5,lens*.5625f*5,10},float(mapped.right-mapped.left),
                        float(mapped.bottom-mapped.top),x,y));
        assert(std::abs(x + mapped.left - (cx + 432)) < .001f);
        assert(std::abs(y + mapped.top - (cy - 297)) < .001f);
        const auto body=trigger_geometry::projectDisc(camera,
            {float(mapped.left),float(mapped.top),float(mapped.right),float(mapped.bottom)},{0,0,10},.1f);
        assert(body.valid && body.x==cx && body.y==cy);
    }
}

void testBodyRegions() {
    const Cam camera{{1,0,0},{0,1,0},{0,0,1},{0,0,0},1.f,.5625f};
    const std::array<Vec3,16> body{{
        {0,1.7f,10},{0,1.5f,10},{0,1.2f,10},{0,.9f,10},
        {-.22f,1.43f,10},{-.36f,1.15f,10},{-.4f,.92f,10},
        {.22f,1.43f,10},{.36f,1.15f,10},{.4f,.92f,10},
        {-.12f,.85f,10},{-.12f,.45f,10},{-.12f,0,10},
        {.12f,.85f,10},{.12f,.45f,10},{.12f,0,10}
    }};
    trigger::Cand identity;
    identity.id=7; identity.kind=1; identity.dist=10;
    trigger::Config config;
    config.hitMask=trigger::H_All;
    config.radiusPx=4;
    for (const auto lens : {1.f,.2f,.04f}) {
        for (const auto size : {std::pair<int,int>{1920,1080},{2560,1440},{1440,1080}}) {
            Cam view=camera; view.px=lens; view.py=lens*float(size.second)/float(size.first);
            // Keep the synthetic body inside a narrow scope's visible frame.
            view.pos.y=.9f;
            std::vector<trigger::Cand> regions;
            const trigger_geometry::Viewport viewport{7,9,float(size.first+7),float(size.second+9)};
            trigger_geometry::appendBody(view,viewport,body,1000000,1001000,identity,regions);
            assert(regions.size()==16);
            auto friendRegions = regions;
            for (auto& region : friendRegions) region.isFriend = true;
            trigger::removeFriends(friendRegions);
            assert(friendRegions.empty() && regions.size() == 16);
            const auto matches = [&](Vec3 world) {
                float x,y;
                assert(toScreen(view,world,float(size.first),float(size.second),x,y));
                return trigger::targetAt(config,regions,x+7,y+9).candidate;
            };
            assert(matches({0,1.35f,10})); // Gap between neck and spine is now covered.
            assert(matches({0,1.05f,10})); // Gap between spine and pelvis.
            assert(matches({0,1.7f,10}));  // Head center.
            assert(matches({-.29f,1.29f,10})); // Upper-arm interior.
            assert(matches({-.12f,.25f,10})); // Lower-leg interior.
            assert(!matches({.6f,1.2f,10}));  // Outside the torso.
            assert(!matches({0,.1f,10}));    // Gap between the legs stays empty.
            config.radiusPx=60;
            assert(!matches({.6f,1.2f,10})); // High legacy radii cannot inflate regions.
            config.radiusPx=0;
            assert(matches({0,1.35f,10}));
            config.hitMask=trigger::H_Spine | trigger::H_Pelvis;
            for (const float height : {1.35f, 1.05f}) {
                assert(matches({.145f,height,10}));
                assert(matches({-.145f,height,10}));
                assert(!matches({.17f,height,10}));
                assert(!matches({-.17f,height,10}));
            }
            config.hitMask=trigger::H_Head;
            assert(!matches({0,1.35f,10}));
            assert(matches({0,1.7f,10}));
            assert(!matches({.11f,1.7f,10})); // Head radius is unchanged.
            config.hitMask=trigger::H_All;
            config.radiusPx=4;
        }
    }
    std::vector<trigger::Cand> regions;
    const trigger_geometry::Viewport viewport{0,0,1920,1080};
    // Head-only tests at actual long distances, including subpixel footprints.
    for (const float distance : {50.f,150.f,300.f,354.f,600.f,1000.f}) for (const float lens : {1.f,.2f,.04f}) {
        auto distant=body;for (auto& joint:distant) joint.z=distance;
        Cam view=camera;view.pos.y=1.7f;view.px=lens;view.py=lens*.5625f;
        trigger::Cand who=identity;who.dist=distance;
        trigger::Config headOnly;headOnly.hitMask=trigger::H_Head;headOnly.maxDistM=1000;headOnly.radiusPx=0;
        std::vector<trigger::Cand> farRegions;
        trigger_geometry::appendBody(view,viewport,distant,1000000,1001000,who,farRegions);
        const auto shape=trigger_geometry::headShape(distant);
        const auto displayed=trigger_geometry::projectDisc(view,viewport,shape.center,shape.radius);
        assert(displayed.valid);
        const auto head=std::find_if(farRegions.begin(),farRegions.end(),[](const auto& r){return r.bone==0;});
        assert(head!=farRegions.end());
        float left=INFINITY,right=-INFINITY,top=INFINITY,bottom=-INFINITY;
        for(unsigned i=0;i<head->regionSize;++i) {
            left=std::min(left,head->region[i].x);right=std::max(right,head->region[i].x);
            top=std::min(top,head->region[i].y);bottom=std::max(bottom,head->region[i].y);
        }
        assert(std::abs(left-(displayed.x-displayed.rx))<.002f && std::abs(right-(displayed.x+displayed.rx))<.002f);
        assert(std::abs(top-(displayed.y-displayed.ry))<.002f && std::abs(bottom-(displayed.y+displayed.ry))<.002f);
        float hx=0,hy=0;assert(toScreen(view,distant[0],1920,1080,hx,hy));
        const auto match=trigger::targetAt(headOnly,farRegions,hx,hy);
        assert(match.candidate && match.candidate->bone==0);
        assert(toScreen(view,{.07f,1.7f,distance},1920,1080,hx,hy));
        assert(trigger::targetAt(headOnly,farRegions,hx,hy).candidate);
        assert(toScreen(view,{.14f,1.7f,distance},1920,1080,hx,hy));
        assert(!trigger::targetAt(headOnly,farRegions,hx,hy).candidate);
        headOnly.maxDistM=354;
        assert(toScreen(view,distant[0],1920,1080,hx,hy));
        assert(bool(trigger::targetAt(headOnly,farRegions,hx,hy).candidate)==(distance<=354));
    }
    Cam hip=camera;hip.px=1.279907f;hip.py=.719948f;
    const auto measured=trigger_geometry::headShape({0,1.67f,100},{0,1.5f,100});
    const auto smallHead=trigger_geometry::projectDisc(hip,viewport,measured.center,measured.radius);
    assert(smallHead.valid && smallHead.rx>.63f && smallHead.rx<.65f);
    assert(smallHead.rx<2.f); // No minimum two-pixel head or integer center truncation.
    trigger_geometry::appendBody(camera,viewport,body,1000000,1075000,identity,regions);
    assert(regions.empty()); // Exact freshness boundary.
    trigger_geometry::appendBody(camera,viewport,body,1000000,999999,identity,regions);
    assert(regions.empty());
    auto missing=body;
    for (auto& joint:missing) joint={NAN,NAN,NAN};
    trigger_geometry::appendBody(camera,viewport,missing,1000000,1001000,identity,regions);
    assert(regions.empty());
    auto behind=body;
    for(auto& joint:behind) joint.z=-10;
    trigger_geometry::appendBody(camera,viewport,behind,1000000,1001000,identity,regions);
    assert(regions.empty());
    auto moved=body;
    for(auto& joint:moved) joint.x+=.7f;
    trigger_geometry::appendBody(camera,viewport,moved,1000000,1001000,identity,regions);
    float x,y;
    assert(toScreen(camera,{.7f,1.35f,10},1920,1080,x,y));
    assert(trigger::targetAt(config,regions,x,y).candidate);
    assert(toScreen(camera,{0,1.35f,10},1920,1080,x,y));
    assert(!trigger::targetAt(config,regions,x,y).candidate);
    auto invalid=regions.front();
    invalid.region[0].x=NAN;
    assert(!trigger::targetAt(config,{invalid},invalid.x,invalid.y).candidate);
    invalid.regionSize=3;
    invalid.region[0]=invalid.region[1]=invalid.region[2]={0,0};
    assert(!trigger::targetAt(config,{invalid},0,0).candidate);
    config.maxDistM=5;
    assert(!trigger::targetAt(config,regions,regions[0].x,regions[0].y).candidate);
    config.maxDistM=120;
    auto lying=body;
    for(auto& joint:lying) {
        const float oldX=joint.x;
        joint.x=joint.y;
        joint.y=-oldX;
    }
    regions.clear();
    trigger_geometry::appendBody(camera,viewport,lying,1000000,1001000,identity,regions);
    assert(toScreen(camera,{1.35f,0,10},1920,1080,x,y));
    assert(trigger::targetAt(config,regions,x,y).candidate);
    assert(toScreen(camera,{1.35f,.6f,10},1920,1080,x,y));
    assert(!trigger::targetAt(config,regions,x,y).candidate);
}

namespace {
dma_keyboard::Sample inputSample;
std::array<bool, 256> localInput{};
dma_keyboard::Sample remoteInput() { return inputSample; }
bool localInputDown(int key) { return key > 0 && key < 256 && localInput[size_t(key)]; }
void remoteKey(int vk, bool down) {
    const uint8_t bit = uint8_t(1u << (2 * (unsigned(vk) % 4)));
    auto& byte = inputSample.bits[size_t(vk) / 4];
    if (down) byte |= bit; else byte &= uint8_t(~bit);
}
// GetTickCount64 can have a ~16 ms tick in the isolated test process.
// Give the production 8 ms sample gate a complete tick between snapshots.
void inputStep() { Sleep(25); trigger::pollInputs(); }
int inputVk(int key) {
    constexpr int buttons[]{0, VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    return key > 0 && key <= 5 ? buttons[key] : key;
}
}

void testIndependentBindings() {
    trigger::cfg() = {};
    auto& cfg = trigger::cfg();
    cfg.autoConnect = false;
    cfg.key = 'E'; cfg.keySource = trigger::InputSource::MainPc;
    cfg.secondary = {5, 0, trigger::InputSource::SecondPc};
    trigger::setRemoteKeys(remoteInput);
    trigger::setLocalKeyReader(localInputDown);
    inputSample = {}; inputSample.pid = 42;
    inputStep();
    localInput['E'] = true; inputStep();
    assert(!trigger::live().keyHeld); // Same key on the wrong PC is isolated.
    localInput['E'] = false;
    remoteKey('E', true); inputStep();
    assert(trigger::live().keyHeld && trigger::live().boundHeld[0]);
    localInput[5] = true; inputStep();
    assert(trigger::live().boundHeld[0] && trigger::live().boundHeld[1]);
    remoteKey('E', false); inputStep();
    assert(trigger::live().keyHeld && !trigger::live().boundHeld[0]);
    localInput[5] = false; inputStep();
    assert(!trigger::live().keyHeld);
    localInput[5] = true; inputStep();
    assert(trigger::live().keyHeld && trigger::live().boundHeld[1]);
    localInput.fill(false); inputStep();
    // Identical keys on separate PCs remain independent, with OR semantics.
    cfg.key = 'E'; cfg.keySource = trigger::InputSource::MainPc;
    cfg.secondary = {'E', 0, trigger::InputSource::SecondPc};
    remoteKey('E', true); localInput['E'] = true; inputStep();
    assert(trigger::live().boundHeld[0] && trigger::live().boundHeld[1]);
    localInput['E'] = false; inputStep();
    assert(trigger::live().keyHeld && trigger::live().boundHeld[0] && !trigger::live().boundHeld[1]);
    localInput['E'] = true; inputSample.pid = 0; inputStep();
    assert(trigger::live().keyHeld && !trigger::live().boundHeld[0] && trigger::live().boundHeld[1]);
    localInput.fill(false); inputSample.pid = 42; inputSample.bits = {}; inputStep();
    // Either slot can use either PC, including every supported mouse button.
    for (int slot = 0; slot < 2; ++slot) {
        for (const auto source : {trigger::InputSource::MainPc, trigger::InputSource::SecondPc}) {
            for (const int key : std::array<int, 6>{'W', 1, 2, 3, 4, 5}) {
                cfg.key = 0; cfg.secondary = {};
                if (slot) cfg.secondary = {key, 0, source};
                else { cfg.key = key; cfg.keySource = source; }
                inputStep();
                if (source == trigger::InputSource::MainPc) remoteKey(inputVk(key), true);
                else localInput[size_t(key)] = true;
                inputStep();
                if (!trigger::live().keyHeld || !trigger::live().boundHeld[size_t(slot)])
                    std::fprintf(stderr,"binding input failed: slot=%d source=%d key=%d remote=%d\n",slot,int(source),key,int(trigger::remoteKeysReady()));
                assert(trigger::live().keyHeld && trigger::live().boundHeld[size_t(slot)]);
                inputSample.bits = {}; localInput.fill(false); inputStep();
                assert(!trigger::live().keyHeld);
            }
        }
    }
    // A held key on a newly attached session is not a new press.
    cfg.key = 'E'; cfg.keySource = trigger::InputSource::MainPc; cfg.secondary = {};
    const auto pressesBeforeReconnect = trigger::live().keyPresses;
    inputSample.pid = 43; remoteKey('E', true); inputStep();
    assert(!trigger::live().keyHeld && trigger::live().keyPresses == pressesBeforeReconnect);
    remoteKey('E', false); inputStep(); remoteKey('E', true); inputStep();
    assert(trigger::live().keyHeld && trigger::live().keyPresses == pressesBeforeReconnect + 1);
    inputSample.pid = 0; inputStep();
    assert(!trigger::remoteKeysReady() && !trigger::live().keyHeld);
    inputSample.pid = 44; inputStep(); // E is still held when the new session arrives.
    assert(trigger::remoteKeysReady() && !trigger::live().keyHeld);
    remoteKey('E', false); inputStep();
    remoteKey('E', true); inputStep();
    assert(trigger::live().keyHeld && trigger::live().keyPresses == pressesBeforeReconnect + 2);
    inputStep(); // Holding E must not create another press.
    assert(trigger::live().keyHeld && trigger::live().keyPresses == pressesBeforeReconnect + 2);
    remoteKey('E', false); inputStep();
    assert(!trigger::live().keyHeld);
    cfg.secondary = {'Q', 0, trigger::InputSource::SecondPc};
    trigger::startCapture(1); inputStep(); remoteKey('W', true); inputStep();
    assert(!trigger::capturing() && cfg.secondary.key == 'W' && cfg.key == 'E');
    assert(cfg.secondary.source == trigger::InputSource::MainPc && !trigger::live().keyHeld);
    inputStep(); assert(!trigger::live().keyHeld); // Must release a newly bound key first.
    remoteKey('W', false); inputStep(); remoteKey('W', true); inputStep();
    assert(trigger::live().keyHeld); remoteKey('W', false); inputStep();
    // Esc cancels even before the capture is armed, and keeps both old bindings.
    for (int slot = 0; slot < 2; ++slot) {
        trigger::startCapture(slot); localInput[VK_ESCAPE] = true; inputStep();
        assert(!trigger::capturing() && cfg.key == 'E' && cfg.secondary.key == 'W');
        assert(trigger::cancelCaptureEscape()); // Window keydown/repeat is consumed after polling cancellation.
        localInput.fill(false); inputStep();
        trigger::startCapture(slot); inputStep(); remoteKey(VK_ESCAPE, true); inputStep();
        assert(!trigger::capturing() && cfg.key == 'E' && cfg.secondary.key == 'W');
        remoteKey(VK_ESCAPE, false); inputStep();
    }
    trigger::clearBinding(1); trigger::startCapture(1);
    localInput[VK_ESCAPE] = true; inputStep();
    assert(!trigger::capturing() && cfg.secondary.key == 0 && cfg.key == 'E');
    localInput.fill(false); inputStep();
    // Local keyboard and both mice are recognized by capture, too.
    for (const int key : std::array<int, 5>{'F', 2, 3, 4, 5}) {
        trigger::startCapture(1); inputStep(); localInput[size_t(key)] = true; inputStep();
        assert(cfg.secondary.key == key && cfg.secondary.source == trigger::InputSource::SecondPc);
        localInput.fill(false); inputStep();
        trigger::startCapture(1); inputStep(); remoteKey(inputVk(key), true); inputStep();
        assert(cfg.secondary.key == key && cfg.secondary.source == trigger::InputSource::MainPc);
        inputSample.bits = {}; inputStep();
    }
    cfg.key = 'E'; cfg.keySource = trigger::InputSource::MainPc;
    cfg.secondary = {'W', 0, trigger::InputSource::SecondPc};
    trigger::save(); cfg = {}; trigger::load();
    assert(cfg.key == 'E' && cfg.keySource == trigger::InputSource::MainPc);
    assert(cfg.secondary.key == 'W' && cfg.secondary.source == trigger::InputSource::SecondPc);
    cfg.key = VK_ESCAPE; cfg.secondary.key = VK_ESCAPE; trigger::save(); cfg = {}; trigger::load();
    assert(cfg.key == 0 && cfg.secondary.key == 0 && !trigger::bindableKey(VK_ESCAPE));
    inputStep(); trigger::setRemoteKeys(nullptr); trigger::setLocalKeyReader(nullptr);
    cfg = {}; trigger::live() = {};
}

void testLeadPreview() {
    const trigger_lead::Profile profile{{100, 120, 0}, {300, 480, 100}};
    const Vec3 position{0, 1, 200};
    const uint64_t now = 500000;
    const auto right = trigger_lead::estimate(profile, 200, position, {4, 0, 0}, now, now);
    const auto left = trigger_lead::estimate(profile, 200, position, {-4, 0, 0}, now, now);
    const auto stopped = trigger_lead::estimate(profile, 200, position, {4, 0, 0}, now - 150000, now);
    assert(right && left && stopped);
    assert(right->flightMs == 300 && std::abs(right->point.x - 1.2f) < 0.0001f);
    assert(std::abs(left->point.x + 1.2f) < 0.0001f);
    assert(stopped->point.x == position.x && stopped->point.y == 1.5f);
    Cam camera{{1,0,0}, {0,1,0}, {0,0,1}, {0,0,0}, 1.f, 0.5625f};
    float hipX = 0, scopeX = 0, y = 0;
    assert(toScreen(camera, right->point, 1280, 720, hipX, y) && hipX > 640);
    camera.px *= 0.5f;
    camera.py *= 0.5f;
    assert(toScreen(camera, right->point, 1280, 720, scopeX, y) && scopeX > hipX);
    assert(!trigger_lead::estimate({}, 200, position, {}, now, now));
    assert(!trigger_lead::estimate(profile, 350, position, {}, now, now));
    assert(!trigger_lead::estimate(profile, 200, position, {50, 0, 0}, now, now));
    assert(!trigger_lead::estimate(profile, 200, position, {}, now + 1, now));
}

void testTriggerDwell() {
    trigger::Dwell dwell;
    assert(dwell.observe(true, 1, 100000) == 0);
    assert(dwell.observe(true, 1, 112000) == 12000);
    assert(dwell.observe(false, 0, 114000) == 0);
    assert(dwell.observe(true, 1, 120000) == 0);
    assert(dwell.observe(true, 1, 138000) == 18000);

    assert(dwell.observe(false, 0, 158000) == 0);
    assert(dwell.observe(true, 1, 170001) == 0);
    assert(dwell.observe(true, 1, 182001) == 12000);
    assert(dwell.observe(true, 2, 185000) == 0);
    assert(dwell.observe(true, 2, 240001) == 0);
    assert(dwell.observe(true, 2, 252001) == 12000);
    dwell.reset();
    assert(dwell.observe(true, 2, 254000) == 0);
}

void testTriggerDuringPeeks() {
    trigger::Cand body;
    body.id = 1;
    body.kind = 1;
    body.bone = 2;
    body.dist = 70;
    body.regionSize = 4;
    body.region = {{{-2, -5}, {2, -5}, {2, 5}, {-2, 5}}};
    body.maxTolerancePx = .2f;
    const std::vector<trigger::Cand> regions{body};
    trigger::Config config;
    config.radiusPx = 1;
    trigger::Dwell dwell;
    const auto evaluate = [&](float x, uint64_t sample) {
        const auto m = trigger::targetAt(config, regions, x, 0);
        return dwell.observe(m.candidate != nullptr, m.candidate ? m.candidate->id : 0, sample);
    };
    assert(!trigger::targetAt(config, regions, -2.05f, 0).candidate); // Outside the entering edge.
    assert(!trigger::targetAt(config, regions, -1.95f, 0).candidate); // Inside the configured inset.
    assert(trigger::targetAt(config, regions, -1.6f, 0).candidate);
    assert(evaluate(-1.6f, 100000) == 0);
    for (int redraw = 0; redraw < 100; ++redraw) assert(evaluate(-1.6f, 100000) == 0);
    assert(evaluate(.2f, 112000) == 12000); // Second measured interior sample meets the 12 ms dwell.
    assert(evaluate(2.05f, 118000) == 0);
    assert(evaluate(1.6f, 125000) == 0); // Turns back; no credit from the first peek.
    assert(evaluate(-1.4f, 137000) == 12000);
    assert(evaluate(-1.4f, 192000) == 0); // Gap between samples cannot confirm a hit.
    config.radiusPx = 0;
    assert(!trigger::targetAt(config, regions, 2, 0).candidate);
    assert(trigger::targetAt(config, regions, 1.95f, 0).candidate);
    body.isFriend = true;
    assert(!trigger::targetAt(config, {body}, 0, 0).candidate);

    trigger::AimClickGate motion;
    assert(motion.ready(100000, 0));
    motion.sent(112000);
    assert(!motion.ready(113000, 111000)); // Prior idle reply is insufficient.
    assert(!motion.ready(116000, 118000)); // Camera predates the settled movement.
    assert(!motion.ready(118000, 118000));
    assert(motion.ready(119000, 0));
    motion.sent(120000, true);
    assert(!motion.ready(120000, 0));
    assert(motion.ready(121000, 0));
    motion.reset();
    assert(motion.ready(122000, 0));
}

int main() {
    testLeadPreview();
    testTriggerDwell();
    testTriggerDuringPeeks();
    testIndependentPoseSchedule();
    testSkeletonPelvis();
    testVideoAlignment();
    const VisualProjection lastDraw{1,2,1000000,1.28f,.72f,0,0,1920,1080};
    auto current=lastDraw;
    assert(!fresh(current.at,1035000,kProjectionMaxAgeUs));
    assert(lastDraw.canHold(current,1035000));
    assert(lastDraw.canHold(current,1105000)); // Observed DMA stalls lasted about 105 ms.
    assert(lastDraw.canHold(current,1120000));
    assert(!lastDraw.canHold(current,1200000));
    current.at+=1000;
    assert(lastDraw.canHold(current,1105000));
    assert(!lastDraw.canHold(current,1200000)); // Late samples do not renew the cached drawing.
    current=lastDraw; current.at=0;
    assert(lastDraw.canHold(current,1100000)); // Same source, one invalid pose read.
    assert(!lastDraw.canHold(current,1200000));
    current.source=3;assert(!lastDraw.canHold(current,1050000));current=lastDraw;
    current.world=3;assert(!lastDraw.canHold(current,1050000));current=lastDraw;
    current.lensX=.2f;assert(!lastDraw.canHold(current,1050000));current=lastDraw;
    current.right=2560;assert(!lastDraw.canHold(current,1050000));
    assert(!lastDraw.canHold({},1050000));
    testIndependentBindings();
    testBodyRegions();
    const uint64_t sample = 1000000;
    assert(overlay_motion::leadSeconds(0, sample) == 0.f);
    assert(overlay_motion::leadSeconds(sample, sample - 1) == 0.f);
    assert(std::fabs(overlay_motion::leadSeconds(sample, sample + 10000) - .01f) < 1e-6f);
    for (uint64_t age = 1; age < 100000; ++age) {
        const float before = overlay_motion::leadSeconds(sample, sample + age - 1);
        const float after = overlay_motion::leadSeconds(sample, sample + age);
        assert(after >= 0 && after <= .05f);
        assert(std::fabs(after - before) < .000005f);
    }
    assert(overlay_motion::leadSeconds(sample, sample + 80000) == 0.f);
    assert(overlay_motion::leadSeconds(sample, sample + 300000) == 0.f);
    // Capture the actual overlay fill calls and check their pixel symmetry
    // around the same center used by target detection.
    for (int width : {64, 65}) for (int height : {64, 65}) {
        const RECT viewport{7, 9, 7 + width, 9 + height};
        assert(crosshair::center(viewport.left, viewport.right) == 7 + width / 2.f);
        assert(crosshair::center(viewport.top, viewport.bottom) == 9 + height / 2.f);
        for (auto shape : {crosshair::Style::Plus, crosshair::Style::Ring, crosshair::Style::Dot}) {
            std::array<COLORREF, 65 * 65> pixels{};
            for (int size : {crosshair::kMinSize, 5, crosshair::kMaxSize}) {
                pixels.fill(0);
                crosshair::draw(viewport, shape, size, crosshair::kDefaultColor,
                                [&](const RECT& r, COLORREF color) {
                    assert(r.left >= viewport.left && r.top >= viewport.top);
                    assert(r.right <= viewport.right && r.bottom <= viewport.bottom);
                    for (LONG y = r.top; y < r.bottom; ++y)
                        for (LONG x = r.left; x < r.right; ++x)
                            pixels[(y - viewport.top) * width + x - viewport.left] = color;
                });
                bool hasForeground = false;
                int ringPixels = 0;
                for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
                    const auto pixel = pixels[y * width + x];
                    if (shape == crosshair::Style::Ring && pixel) {
                        assert(pixel == crosshair::kDefaultColor);
                        ++ringPixels;
                    }
                    assert(pixel == pixels[y * width + width - 1 - x]);
                    assert(pixel == pixels[(height - 1 - y) * width + x]);
                    hasForeground |= pixel == crosshair::kDefaultColor;
                }
                const auto centerPixel = pixels[(height / 2) * width + width / 2];
                assert(hasForeground);
                if (shape == crosshair::Style::Ring) assert(ringPixels <= 8 * size + 8);
                assert(centerPixel == (shape == crosshair::Style::Ring ? 0 : crosshair::kDefaultColor));
            }
        }
    }

    std::array<uint8_t, kBytes> bytes{};
    const Vec3 pose[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {10, 20, 30}};
    std::memcpy(bytes.data() + kBasis, pose, sizeof pose);
    const auto decode = [&](float px, float py) {
        std::memcpy(bytes.data() + kTanX, &px, sizeof px);
        std::memcpy(bytes.data() + kTanY, &py, sizeof py);
        Cam c{};
        assert(decodePoseAndLens(bytes.data(), bytes.size(), c));
        return c;
    };
    const auto point = [](const Cam& c, Vec3 p, float w, float h, float x, float y) {
        float sx = 0, sy = 0;
        assert(toScreen(c, p, w, h, sx, sy));
        assert(std::fabs(x - sx) < 0.001f && std::fabs(y - sy) < 0.001f);
    };
    const Cam normal = decode(1, 0.5625f);
    const Cam ads = decode(0.5f, 0.28125f);
    const Cam low = decode(0.1f, 0.05625f);
    const Cam high = decode(0.04f, 0.0225f); // Both under the previous 0.05 cutoff.
    const Vec3 fixed{12, 21.125f, 130};
    point(normal, fixed, 1920, 1080, 979.2f, 529.2f);
    point(ads, fixed, 1920, 1080, 998.4f, 518.4f);
    point(low, fixed, 1920, 1080, 1152.f, 432.f);
    point(high, fixed, 1920, 1080, 1440.f, 270.f);
    point(high, fixed, 2560, 1440, 1920.f, 360.f);
    point(high, fixed, 1440, 1080, 1080.f, 270.f);
    point(low, fixed, 1920, 1080, 1152.f, 432.f);
    point(normal, fixed, 1920, 1080, 979.2f, 529.2f);
    point(normal, {110, -36.25f, 130}, 1920, 1080, 1920.f, 1080.f);
    point(high, {10, 20, 130}, 1279, 719, 639.5f, 359.5f);
    Cam yaw = high;
    yaw.right = {0, 0, -1};
    yaw.fwd = {1, 0, 0};
    point(yaw, {110, 20, 28}, 1920, 1080, 1440.f, 540.f);

    float x, y;
    assert(!toScreen(high, {10, 20, 29}, 1920, 1080, x, y));
    assert(!toScreen(high, fixed, 0, 1080, x, y));
    for (float bad : {0.f, -1.f, std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN()}) {
        const Cam invalid = decode(1.f, bad);
        assert(!validLens(invalid));
        assert(!toScreen(invalid, fixed, 1920, 1080, x, y));
        assert(!canPredict(normal, invalid, true, 0.01));
    }
    Cam bad{};
    assert(!decodePoseAndLens(bytes.data(), 1, bad));
    bytes.fill(0);
    std::memcpy(bytes.data() + kBasis + 4, pose, sizeof pose); // Shifted layout must fail.
    assert(!decodePoseAndLens(bytes.data(), bytes.size(), bad));
    assert(matchesSource(1, 1, 2, 2));
    assert(!matchesSource(1, 2, 2, 2));
    assert(!matchesSource(1, 1, 2, 3));
    assert(!matchesSource(1, 1, 2, 0));
    assert(fresh(1000, 35999, kProjectionMaxAgeUs));
    assert(!fresh(1000, 36000, kProjectionMaxAgeUs));
    assert(!fresh(1000, 999, kProjectionMaxAgeUs));
    assert(canPredict(high, yaw, true, 0.01));
    assert(!canPredict(low, high, true, 0.01));
    assert(!canPredict(high, yaw, false, 0.01));

    trigger::Config cfg;
    cfg.radiusPx = 15;
    cfg.maxDistM = 120;
    const std::vector<trigger::Cand> targets{
        {639.5f, 359.5f, 121, 0, 1, false, 1}, // Farther than configured range.
        {639.5f, 359.5f, 50, 0, 2, false, 2},  // Infected, players-only on.
        {639.5f, 359.5f, 50, 4, 1, false, 3},  // Masked joint.
        {639.5f, 359.5f, 50, -1, 1, false, 6}, // Invalid joint.
        {654.5f, 359.5f, 50, 1, 1, false, 4},  // Exactly on the radius.
        {655.5f, 359.5f, 50, 0, 1, false, 5},
    };
    assert(trigger::targetAt(cfg, targets, 639.5f, 359.5f).candidate->id == 4);
    assert(!trigger::targetAt(cfg, targets, 600.f, 359.5f).candidate);
    cfg.playersOnly = false;
    assert(trigger::targetAt(cfg, targets, 639.5f, 359.5f).candidate->id == 2);
    trigger::cfg() = cfg;
    trigger::cfg().autoConnect = false;
    assert(!trigger::connected() && !trigger::cfg().enabled);
    trigger::update(targets, 639.5f, 359.5f, qpcUs());
    assert(trigger::live().projectionReady && trigger::live().target && trigger::live().bone == 0);
    trigger::update(targets, 600.f, 359.5f, qpcUs());
    assert(trigger::live().projectionReady && !trigger::live().target && trigger::live().bone == -1);
    trigger::update(targets, 639.5f, 359.5f, 0);
    assert(!trigger::live().projectionReady && !trigger::live().target && !trigger::live().clicks);

    // Exercise production click dispatch against a local UDP receiver.
    WSADATA wsa{};
    assert(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    const SOCKET receiver = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    assert(receiver != INVALID_SOCKET);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(bind(receiver, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0);
    int addressSize = sizeof address;
    assert(getsockname(receiver, reinterpret_cast<sockaddr*>(&address), &addressSize) == 0);
    DWORD timeout = 1000;
    assert(setsockopt(receiver, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout) == 0);
    auto& output = trigger::cfg();
    output.modeNet = true;
    output.host = "127.0.0.1";
    output.netPort = ntohs(address.sin_port);
    output.sendMonitor = false;
    output.cmdConnect.clear();
    output.delayMs = 0;
    output.clickMs = 2;
    trigger::connectDevice();
    assert(trigger::connected());

    auto& live = trigger::live();
    const auto updateClick = [](std::vector<trigger::Cand> candidates, float x = 639.5f) {
        const uint64_t stamp = qpcUs();
        for (auto& candidate : candidates) candidate.poseAt = stamp;
        trigger::update(candidates, x, 359.5f, stamp);
    };
    live.keyHeld = true;
    updateClick(targets); // Output disabled.
    output.enabled = true;
    live.keyHeld = false;
    updateClick(targets); // Target alone.
    live.keyHeld = true;
    updateClick(targets, 600.f); // Key alone.
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(receiver, &readSet);
    timeval immediate{};
    assert(select(0, &readSet, nullptr, nullptr, &immediate) == 0 && live.clicks == 0);

    output.leadPreview = true;
    updateClick(targets); // Both key and target, preview cannot click.
    FD_ZERO(&readSet);
    FD_SET(receiver, &readSet);
    assert(live.target && select(0, &readSet, nullptr, nullptr, &immediate) == 0 && live.clicks == 0);
    output.leadPreview = false;

    unsigned receivedPackets=0;
    const auto receive = [&](const std::string& expected) {
        ++receivedPackets;
        char packet[64];
        const int size = recv(receiver, packet, sizeof packet, 0);
        if (size <= 0) std::fprintf(stderr, "Packet %u expected %s, recv error %d, target=%d held=%d dwell=%d, output status: %s\n",
            receivedPackets,expected.c_str(), WSAGetLastError(),int(live.target),int(live.keyHeld),live.heldMs,live.clickStatus.c_str());
        assert(size > 0);
        assert(std::string(packet, static_cast<size_t>(size)) == expected);
    };
    updateClick(targets);
    receive(output.cmdDown);
    assert(live.clicks == 0);
    const ULONGLONG pressedAt = GetTickCount64();
    while (GetTickCount64() - pressedAt < ULONGLONG(output.clickMs)) Sleep(1);
    live.keyHeld = false;
    trigger::update({}, 0, 0, 0);
    receive(output.cmdUp);
    assert(live.clicks == 1);
    output.refireMs = 25;
    output.clickMs = 8;
    const auto repeatStart = GetTickCount64();
    live.keyHeld = true;
    int completed = live.clicks;
    // Exercise repeated downs/ups through the real output state machine.
    while (live.clicks < 4 && GetTickCount64() - repeatStart < 1000) {
        updateClick(targets);
        if (live.clicks > completed) {
            receive(output.cmdDown);
            receive(output.cmdUp);
            completed = live.clicks;
        }
        Sleep(1);
    }
    assert(live.clicks == 4);
    assert(GetTickCount64() - repeatStart >= 50);
    live.keyHeld = false;
    for (int i = 0; i < 40; ++i) {
        updateClick(targets);
        Sleep(1);
    }
    assert(live.clicks == 4);
    live.keyHeld = true;
    for (int i = 0; i < 40; ++i) {
        updateClick({});
        Sleep(1);
    }
    assert(live.clicks == 4);
    trigger::Cand area;
    area.id=99; area.kind=1; area.dist=20; area.bone=2;
    area.x=639.5f; area.y=340;
    area.regionSize=4;
    area.region[0]={637.5f,335}; area.region[1]={641.5f,335};
    area.region[2]={641.5f,385}; area.region[3]={637.5f,385};
    area.maxTolerancePx=.2f;
    updateClick({area}, 641.55f); // A geometric outside edge must never emit a click.
    FD_ZERO(&readSet); FD_SET(receiver, &readSet);
    assert(!live.target && select(0, &readSet, nullptr, nullptr, &immediate) == 0);
    output.delayMs = 12;
    area.poseAt = qpcUs();
    const auto duplicateStart = GetTickCount64();
    do {
        trigger::update({area}, 639.5f, 359.5f, qpcUs());
        Sleep(1);
    } while (GetTickCount64() - duplicateStart < 17);
    FD_ZERO(&readSet); FD_SET(receiver, &readSet);
    assert(live.heldMs == 0 && select(0, &readSet, nullptr, nullptr, &immediate) == 0);
    const auto areaStart=GetTickCount64();
    while(live.clicks<5 && GetTickCount64()-areaStart<1000) {
        updateClick({area});
        Sleep(1);
    }
    assert(live.regionCount==1 && live.clicks==5);
    receive(output.cmdDown); receive(output.cmdUp);
    output.delayMs = 0;
    for(int i=0;i<40;++i) {
        updateClick({area}, 645.f);
        Sleep(1);
    }
    assert(!live.target && live.clicks==5);
    area.isFriend = true;
    std::vector<trigger::Cand> friendOnly{area};
    trigger::removeFriends(friendOnly);
    assert(friendOnly.empty());
    for (int i = 0; i < 40; ++i) {
        updateClick(friendOnly);
        Sleep(1);
    }
    assert(live.keyHeld && !live.target && live.clicks == 5);
    FD_ZERO(&readSet); FD_SET(receiver, &readSet);
    assert(select(0,&readSet,nullptr,nullptr,&immediate) == 0);
    area.isFriend = false;
    std::vector<trigger::Cand> enemies{area};
    trigger::removeFriends(enemies);
    assert(enemies.size() == 1);
    updateClick(enemies);
    receive(output.cmdDown);
    // Marking the target as a friend removes it from the following frame.
    enemies[0].isFriend = true;
    trigger::removeFriends(enemies);
    const auto releaseStart = GetTickCount64();
    while (live.clicks < 6 && GetTickCount64() - releaseStart < 1000) {
        updateClick(enemies);
        Sleep(1);
    }
    receive(output.cmdUp);
    assert(!live.target && live.clicks == 6);
    const auto oldDown=output.cmdDown;
    assert(trigger::moveRelative(3,-2,qpcUs()+100000,true));receive("km.move_now(3,-2)");
    assert(live.clicks==6 && !live.target);
    assert(!trigger::moveRelative(3,2,qpcUs()-1,true));
    assert(!trigger::moveRelative(3,2,qpcUs()+100000,false));
    assert(!trigger::moveRelative(128,0,qpcUs()+100000,true));
    trigger::clickOnce();receive(oldDown);
    assert(!trigger::moveRelative(1,0,qpcUs()+100000,true)); // Pending click/up has priority.
    live.keyHeld = false;
    updateClick({});receive(output.cmdUp);
    assert(live.clicks==7);
    assert(trigger::moveRelative(-1,0,qpcUs()+100000,true));receive("km.move_now(-1,0)");
    output.cmdDown.clear();
    trigger::clickOnce();
    assert(live.clicks == 7 && !live.clickStatus.empty());
    trigger::disconnectDevice();
    closesocket(receiver);
    WSACleanup();
    std::puts("DayZ camera, reticle geometry and mouse-box click dispatch passed");
}
