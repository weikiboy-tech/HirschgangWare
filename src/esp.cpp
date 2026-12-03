#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <timeapi.h>

#include <algorithm>
#include <atomic>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <csignal>
#include <cstring>
#include <exception>
#include <fstream>
#include <map>
#include <share.h>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "clock.h"
#include "dayz_camera.h"
#ifndef HIRSCHGANGWARE_NO_DIAG
#include "discover.h"
#endif
#include "gpu_canvas.h"
#include "esp_launcher.h"
#include "image.h"
#include "friends.h"
#include "lan_keyboard.h"
#include "loot.h"
#include "overlay_motion.h"
#include "overlay_skeleton.h"
#include "player_identity.h"
#include "player_roster.h"
#include "mapdl.h"
#include "trigger.h"
#include "trigger_geometry.h"
#include "process.h"
#include "radar.h"
#include "webmap.h"
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include "rtti.h"
#include "speedtest.h"
#include "telemetry.h"
#include "ui.h"
#include "version.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "winmm.lib")

namespace {

constexpr COLORREF kKey = RGB(0, 0, 0);

using dayz_camera::Vec3;

enum DzJoint { DJ_Head, DJ_Neck, DJ_Spine, DJ_Pelvis, DJ_RSh, DJ_REl, DJ_RHand, DJ_LSh, DJ_LEl, DJ_LHand,
               DJ_RHip, DJ_RKnee, DJ_RFoot, DJ_LHip, DJ_LKnee, DJ_LFoot, DJ_Count };
constexpr size_t kPoseSampleCount = DJ_Count + 2;

struct Ent {
    Vec3 pos, feet;
    std::string name;
};

struct Skeleton {
    POINT pt[DJ_Count];
    bool ok[DJ_Count];
    trigger_geometry::Disc head;
};

struct Box {
    float x, y, w, h;
    Ent e;
    float dist;
    std::string weapon;
    bool enemy;
    Skeleton skel;
    int kind = 0;
    uint64_t id = 0;
    uint32_t trackId = 0;
    int health = player_health::unknown;
    bool positionOnly = false;
};

std::unique_ptr<Process> gProc;
EspSettings gSettings;
std::atomic<bool> gClutchBones{false};
std::atomic<int> gAssistBoneRange{0};
bool gDma = false;
bool gFull = false;
bool gForceGdi = false;
bool gWantSweep = false;
bool gWantPoseTrace = false;
std::unique_ptr<GpuRenderer> gGpu;
int gGpuFails = 0;
HWND gOverlay = nullptr, gGame = nullptr;
RECT gView{};
RECT gOutputView{};
std::vector<Box> gBoxes;
std::vector<trigger::Cand> gDzTriggerRegions;
struct LeadMarker { float x, y; uint64_t target; };
std::optional<LeadMarker> gDzLeadMarker;
uint64_t gDzLeadWorld = 0, gDzLeadTarget = 0;
int gFps = 0;
#ifndef HIRSCHGANGWARE_NO_DIAG
std::atomic<double> gReadAvgMs{0}, gReadMaxMs{0};
double gPaintMs = 0;
std::atomic<double> gDzCamMs{0};
FILE* gLog = nullptr;
#endif
std::map<uint64_t, int> gDzKinds;
constexpr int LC_Other = loot::Other, LC_Weapon = loot::Gun, LC_Ammo = loot::Ammo, LC_Clothing = loot::Clothing, LC_Rare = loot::Rare;
std::map<uint64_t, int> gDzLootVts;
std::vector<std::string> gDzRare;
std::unordered_map<uint64_t, int> gDzEntKind;
std::unordered_map<uint64_t, Vec3> gDzEntPos;
std::unordered_map<uint64_t, uint64_t> gDzEntVs;
std::unordered_map<uint64_t, Vec3> gDzEntVel;
std::unordered_map<uint64_t, uint64_t> gDzEntPosUs;
std::unordered_map<uint64_t, std::pair<float, float>> gDzEntFwd;
std::unordered_map<uint64_t, uint32_t> gDzWebTrackIds;
std::unordered_map<uint64_t, uint32_t> gDzWebTrackNetIds;
uint32_t gDzNextWebTrackId = 0;
std::unordered_map<uint64_t, std::string> gDzEntName;
std::unordered_map<uint64_t, uint64_t> gDzLootVs;
std::unordered_map<uint64_t, Vec3> gDzLootPos;
std::unordered_map<uint64_t, std::string> gDzLootName;
std::unordered_map<uint64_t, int> gDzLootCat;
std::unordered_map<uint64_t, std::string> gDzEntHeld, gDzItemName;
ULONGLONG gDzHeldTick = 0;
std::unordered_map<uint32_t, std::string> gDzRoster;
bool gDzUseIdentityRoster = false;
std::shared_ptr<const std::vector<std::string>> gDzOnline;
player_roster::ClientLocation gDzRosterClient;
std::unordered_map<uint64_t, uint32_t> gDzEntNetId;
ULONGLONG gDzRosterTick = 0;
std::string gDzServer;
std::mutex gDzServerMx;
ULONGLONG gDzServerTick = 0;
ULONGLONG gDzFlushTick = 0, gDzPosSweepTick = 0, gDzLootSweepTick = 0;
uint64_t gDzWorld = 0;
ULONGLONG gDzWorldTick = 0;
extern uint32_t gDzWorldRva;  // defined + resolved by dzResolveRvas() (self-healing after game patches)
extern uint32_t gDzNcRva;
extern uint32_t gDzNcPtrOff;  // 0x8 when the global holds a NetworkManager that owns the client at +0x8
std::string gDzMeName;
ULONGLONG gDzMeNameTick = 0;
std::string gDzMeNameDraw;
std::string gDzMeHeldDraw;
std::shared_ptr<const std::vector<std::string>> gDzOnlineDraw;
using DzBoneChain = overlay_skeleton::PoseSource;
enum class PoseRead { NotDue, Accepted, RootUnavailable, ChainUnavailable, SourceChanged, JointsRejected };
std::unordered_map<uint64_t, DzBoneChain> gDzEntChain;
std::unordered_map<uint64_t, std::array<Vec3, kPoseSampleCount>> gDzEntJointOfs;
std::unordered_map<uint64_t, uint64_t> gDzEntReadUs;
std::unordered_map<uint64_t, uint64_t> gDzEntJointUs;
std::unordered_map<uint64_t, bool> gDzEntDead;
Vec3 gDzOmega{}, gDzVel{};

struct DzLootItem {
    Vec3 pos;
    std::string name;
    int cat = LC_Other;
    bool mapOnly = false;
};
struct DzSnap {
    std::string mapId;
    uint64_t world = 0;
    uint64_t cam = 0;
    uint64_t tUs = 0;
    uint64_t publishedUs = 0;
    bool haveMe = false;
    Vec3 me{};
    std::string meName;
    std::string meHeld;
    int meHealth = player_health::unknown;
    player_health::Status healthStatus = player_health::Status::Off;
    struct E {
        int kind;
        uint64_t ptr = 0;
        Vec3 feet;
        float fwdX = 0, fwdZ = 0;
        uint32_t webTrackId = 0;
        Vec3 vel{};
        uint64_t posUs = 0;
        uint64_t rootUs = 0;
        std::string name;
        std::string held;
        int health = player_health::unknown;
        bool hasBones = false;
        uint64_t jointsUs = 0;
        PoseRead poseRead = PoseRead::NotDue;
        uint64_t poseRequestedAt = 0;
        uint32_t validJoints = 0, rejectedJoints = 0;
        Vec3 joints[DJ_Count];
        std::array<Vec3, 2> overlayHips{};
    };
    std::vector<E> ents;
    std::shared_ptr<const std::vector<DzLootItem>> loot;
    std::shared_ptr<const std::vector<radar_event::Marker>> events;
    uint64_t eventRevision = 0;
    std::shared_ptr<const radar_corpse::Markers> corpses;
    uint64_t corpseMapRevision = 0;
    std::shared_ptr<const std::vector<std::string>> online;
    size_t slots = 0, targets = 0, lootSlots = 0;
    bool missingEntityTable = false;
    int dead = 0;
#ifndef HIRSCHGANGWARE_NO_DIAG
    std::vector<Vec3> dbgBones;
    int dbgKind = 0;
    uint64_t dbgEntity = 0;
    std::optional<std::array<float, 12>> dbgTransform;
#endif
};
std::mutex gDzSnapMx;
DzSnap gDzSnap;
std::thread gDzReadThread;
constexpr ULONGLONG kLootPassMs = 100;
constexpr size_t kLootNamesPerPass = 256;
std::mutex gDzLootMx;
std::shared_ptr<const std::vector<DzLootItem>> gDzLootList;
std::shared_ptr<const std::vector<radar_event::Marker>> gDzLootEvents, gDzVisibleEvents;
uint64_t gDzLootWorld = 0, gDzLootEventRevision = 0, gDzLootEventAt = 0;
std::vector<uint64_t> gDzEventSlots;
uint64_t gDzEventSlotsWorld = 0, gDzEventSlotsAt = 0;
std::atomic<uint64_t> gDzEventRevision{1}, gDzCorpseMapRevision{1};
radar_corpse::Tracker gDzCorpseTracker;
std::shared_ptr<const radar_corpse::Markers> gDzVisibleCorpses;
std::atomic<bool> gDzReadEvents{false}, gDzReadWebHeld{false}, gDzReadHealth{false};
std::atomic<bool> gDzReadStashLoot{false};
std::atomic<bool> gDzReadCoveredVehicles{false};
std::atomic<bool> gDzReadHighValues{false};
std::atomic<unsigned> gDzLootInterval{0};
// 0 = off; positive values cap independent trigger bone reads in meters.
std::atomic<int> gDzTriggerBoneRange{0};
size_t gDzLootSlotsPub = 0;
std::atomic<uint64_t> gDzWorldPub{0};
std::thread gDzLootThread;
void dzLootPass(uint64_t world);
std::atomic<bool> gDzReadRun{false};
std::atomic<bool> gDzGone{false};
#ifndef HIRSCHGANGWARE_NO_DIAG
struct DbgBone {
    POINT pt;
    int idx;
};
std::vector<DbgBone> gDzDbgBones;
#endif
struct LootPt {
    POINT pt;
    float dist;
    std::string name;
    int cat;
};
struct RadarPt {
    float x, z;
    int kind;
    const std::string* name;
    float fwdX = 0, fwdZ = 0;
    const std::string* held = nullptr;
    int health = player_health::unknown;
};
DzSnap gDzRadarSnap;
struct DzRadar {
    bool ok = false;
    Vec3 me{}, fwd{};
    std::vector<RadarPt> pts;
} gDzRadar;
std::vector<LootPt> gDzLootPts;

#ifndef HIRSCHGANGWARE_NO_DIAG
void logLine(const char* fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    std::puts(line);
    if (!gLog) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(gLog, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, line);
    std::fflush(gLog);
}

void openLog() {
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string p = path;
    p = p.substr(0, p.find_last_of("\\/") + 1) + "HirschgangWare.log";
    gLog = _fsopen(p.c_str(), "w", _SH_DENYNO);
    if (!gLog) std::printf("[!] could not write %s\n", p.c_str());
}

void runDiscoverSweep(const std::string& nameArg);
const char* const kQuickSweep = "\x01quick";

std::string moduleOffset(const void* a) {
    char buf[400];
    HMODULE m = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(a), &m) && m) {
        char name[MAX_PATH] = "?";
        GetModuleFileNameA(m, name, MAX_PATH);
        const char* slash = std::strrchr(name, '\\');
        std::snprintf(buf, sizeof buf, "%s+0x%llX", slash ? slash + 1 : name,
                      static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(a) - reinterpret_cast<uintptr_t>(m)));
    } else {
        std::snprintf(buf, sizeof buf, "%p", a);
    }
    return buf;
}

void logCrash(const char* what, const EXCEPTION_POINTERS* ep) {
    static std::atomic<bool> once{false};
    if (once.exchange(true) || !gLog) return;
    std::fprintf(gLog, "CRASH: %s on thread %lu\n", what, GetCurrentThreadId());
    if (ep && ep->ExceptionRecord) {
        const EXCEPTION_RECORD* er = ep->ExceptionRecord;
        std::fprintf(gLog, "CRASH: code 0x%08lX at %s", er->ExceptionCode, moduleOffset(er->ExceptionAddress).c_str());
        if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
            std::fprintf(gLog, ", %s address 0x%llX", er->ExceptionInformation[0] == 1 ? "writing" : er->ExceptionInformation[0] == 8 ? "executing" : "reading",
                         static_cast<unsigned long long>(er->ExceptionInformation[1]));
        std::fputc('\n', gLog);
    }
    void* frames[48];
    const USHORT n = CaptureStackBackTrace(0, 48, frames, nullptr);
    for (USHORT i = 0; i < n; ++i) std::fprintf(gLog, "CRASH:   #%u %s\n", unsigned(i), moduleOffset(frames[i]).c_str());
    std::fflush(gLog);
}

LONG WINAPI crashFilter(EXCEPTION_POINTERS* ep) {
    logCrash("unhandled exception", ep);
    return EXCEPTION_CONTINUE_SEARCH;
}

void terminateHandler() {
    const char* what = "std::terminate (uncaught C++ exception or noexcept violation)";
    char buf[300];
    if (const std::exception_ptr ep = std::current_exception()) {
        try {
            std::rethrow_exception(ep);
        } catch (const std::exception& e) {
            std::snprintf(buf, sizeof buf, "uncaught C++ exception: %s", e.what());
            what = buf;
        } catch (...) {
        }
    }
    logCrash(what, nullptr);
    std::abort();
}

void installCrashHandlers() {
    SetUnhandledExceptionFilter(crashFilter);
    std::set_terminate(terminateHandler);
    std::signal(SIGABRT, [](int) { logCrash("abort() called", nullptr); });
    _set_purecall_handler([] { logCrash("pure virtual call", nullptr); });
    _set_invalid_parameter_handler([](const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) { logCrash("invalid CRT parameter", nullptr); });
}

void logWindow(const char* what, HWND hwnd) {
    RECT r{};
    GetWindowRect(hwnd, &r);
    MONITORINFOEXA mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    logLine("[log] %s: %ld,%ld %ldx%ld on %s, visible=%d topmost=%d dpi=%u foreground=%d", what, r.left, r.top, r.right - r.left,
         r.bottom - r.top, mi.szDevice, IsWindowVisible(hwnd) ? 1 : 0, (GetWindowLongA(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) ? 1 : 0,
         GetDpiForWindow(hwnd), GetForegroundWindow() == hwnd ? 1 : 0);
}
#endif

HWND findGameWindow(DWORD pid) {
    struct Ctx {
        DWORD pid;
        HWND hwnd;
    } ctx{pid, nullptr};
    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<Ctx*>(lp);
            DWORD p = 0;
            GetWindowThreadProcessId(hwnd, &p);
            if (p != c->pid || !IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
            c->hwnd = hwnd;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    return ctx.hwnd;
}

bool placeOverlay() {
    if (!gGame || !IsWindow(gGame)) gGame = findGameWindow(gProc->pid());
    if (!gGame || IsIconic(gGame) || GetForegroundWindow() != gGame) {
        ShowWindow(gOverlay, SW_HIDE);
        return false;
    }
    RECT rc;
    GetClientRect(gGame, &rc);
    POINT tl{0, 0};
    ClientToScreen(gGame, &tl);
    SetWindowPos(gOverlay, HWND_TOPMOST, tl.x, tl.y, rc.right, rc.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    gView = {0, 0, rc.right, rc.bottom};
    gOutputView = gView;
    return true;
}

bool placeDmaView() {
    RECT rc{};
    if (!GetClientRect(gOverlay, &rc) || rc.right <= 0 || rc.bottom <= 0) {
        gView = {};
        gOutputView = {};
        return false;
    }
    gOutputView = rc;
    // All projected geometry uses this same video viewport. The lens and the
    // physical overlay window keep their original sizes.
    gView = gSettings.fullscreen ? overlay_viewport::projectInto(rc, gSettings.videoAlignment) : rc;
    return true;
}

bool updateFrame(const char*& stage, int& count);

bool update() {
    static ULONGLONG lastAliveCheck = 0;
#ifndef HIRSCHGANGWARE_NO_DIAG
    static ULONGLONG lastStatus = 0;
    static const char* lastStage = "";
    static int frames = 0;
#endif
    const ULONGLONG now = GetTickCount64();
    if (now - lastAliveCheck >= 500) {
        lastAliveCheck = now;
        static int aliveMiss = 0;
        if (gProc->alive()) {
            aliveMiss = 0;
        } else if (++aliveMiss >= 4) {
            logLine("[log] game process gone on the target (%d checks)", aliveMiss);
            aliveMiss = 0;
            return false;
        }
    }
    {
        static bool upWas = false, dnWas = false;
        const bool up = (GetAsyncKeyState(VK_PRIOR) & 0x8000) != 0, dn = (GetAsyncKeyState(VK_NEXT) & 0x8000) != 0;
        if ((up && !upWas) || (dn && !dnWas)) {
            gSettings.predictMs = std::max(0, std::min(60, gSettings.predictMs + (up && !upWas ? 1 : -1)));
            logLine("[log] predict_ms = %d", gSettings.predictMs);
            saveSettings(gSettings);
        }
        upWas = up;
        dnWas = dn;
    }
    const char* stage = "";
    int count = 0;
#ifndef HIRSCHGANGWARE_NO_DIAG
    static LARGE_INTEGER freq{};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER t0, t1;
#endif
#ifndef HIRSCHGANGWARE_NO_DIAG
    QueryPerformanceCounter(&t0);
#endif
    updateFrame(stage, count);
#ifndef HIRSCHGANGWARE_NO_DIAG
    QueryPerformanceCounter(&t1);
    ++frames;
    {
        const double ms = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(freq.QuadPart);
        tel::time(tel::T_SCAN, uint64_t(ms * 1000.0));
        tel::count(tel::C_SCANS);
        if (std::strcmp(stage, "ok") != 0 && std::strcmp(stage, "") != 0) tel::count(tel::C_SCANS_BAD);
    }
#endif
    gProc->maintain();

    static ULONGLONG lastFps = now;
    static int fpsFrames = 0;
    ++fpsFrames;
#ifndef HIRSCHGANGWARE_NO_DIAG
    static double readSum = 0, readMax = 0;
    const double readMs = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(freq.QuadPart);
    readSum += readMs;
    readMax = std::max(readMax, readMs);
#endif
    if (now - lastFps >= 1000) {
        gFps = int(fpsFrames * 1000 / (now - lastFps));
#ifndef HIRSCHGANGWARE_NO_DIAG
        gReadAvgMs = readSum / fpsFrames;
        gReadMaxMs = readMax;
        readSum = readMax = 0;
#endif
        lastFps = now;
        fpsFrames = 0;
    }

#ifndef HIRSCHGANGWARE_NO_DIAG
    if (std::strcmp(stage, lastStage) != 0) {
        logLine("[log] frame: %s", stage);
        lastStage = stage;
    }
    if (now - lastStatus >= 2000) {
        logLine("[log] status: %d frames/2s (%d fps, reads %.1f ms avg / %.1f max, paint %.1f ms), players=%d boxes=%zu view=%ld,%ld %ldx%ld",
                frames, gFps, gReadAvgMs.load(), gReadMaxMs.load(), gPaintMs, count, gBoxes.size(), gView.left, gView.top, gView.right - gView.left,
                gView.bottom - gView.top);
        if (gDma) logWindow("window", gOverlay);
        lastStatus = now;
        frames = 0;
    }
#endif
    return true;
}

namespace dz {
constexpr uint32_t kWorld = 0x1835D88;
constexpr uint32_t kCamera = 0x1B0;
constexpr uint32_t kNear = 0xF70, kFar = 0x10B8;
constexpr uint32_t kLoot = 0x2218;
constexpr size_t kMaxLoot = 8192;
constexpr uint32_t kItemCfg = 0x130;
constexpr uint32_t kCfgName = 0x98;
constexpr uint32_t kNameText = 0x10;
constexpr uint32_t kMeHub = 0x30, kMeA = 0x8, kMeB = 0x3E8, kMeSlot = 0xC0;
constexpr uint32_t kNcWorldName = 0x38;
constexpr uint32_t kNcServerName = 0x308;
constexpr uint32_t kHeldA = 0x5D8;
constexpr uint32_t kHeldB = 0x190;
constexpr ULONGLONG kHeldMs = 500;
constexpr uint32_t kNetClient = 0x4A8F700;
// The measured November build exposes the roster through a separate client.
constexpr uint32_t kRosterClientNov30 = 0x4A8F750;
constexpr uint32_t kRosterEntityIdNov30 = 0x664;
constexpr uint32_t kNcRoster = 0x18;
constexpr uint32_t kIdName = 0xF8;
constexpr uint32_t kIdNetId = 0x30, kEntNetId = 0x684;
constexpr ULONGLONG kRosterMs = 500;
constexpr uint32_t kLocalLink = 0x29B0, kLocalDeref = 0x8, kLocalAdj = 0xA8;
constexpr uint32_t kFlags = 0x150;
constexpr uint32_t kIsDead = 0x156;
constexpr uint32_t kVisualState = 0x158;
constexpr uint32_t kVsPos = 0x2C;
constexpr size_t kMaxEnts = 512;
constexpr float kHeight = 1.8f;

constexpr uint32_t kSkelPlayer = 0xB98;
constexpr uint32_t kSkelInfected = 0x620;
constexpr uint32_t kAnimClass = 0x188;
constexpr uint32_t kMatrixArray = 0x38;
constexpr uint32_t kBoneTrans = 0x54;
constexpr uint32_t kBoneStride = 0x30;
constexpr uint32_t kVsTransform = 0x8;
constexpr int kMaxBones = 150;

constexpr int kBoneInfected[DJ_Count] = {64, 29, 26, 0, 31, 35, 39, 65, 69, 73, 13, 16, 18, 19, 22, 24};
constexpr int kBonePlayer[DJ_Count] = {90, 52, 48, 0, 57, 61, 63, 127, 131, 133, 25, 35, 38, 28, 42, 45};
// Measured standing pose, left then right in the overlay coordinate frame.
constexpr std::array<int, 2> kPlayerOverlayHipsNov30{29, 26};
constexpr std::pair<int, int> kDzSkelBones[] = {
    {DJ_Head, DJ_Neck},   {DJ_Neck, DJ_Spine},  {DJ_Spine, DJ_Pelvis},
    {DJ_Neck, DJ_RSh},    {DJ_RSh, DJ_REl},     {DJ_REl, DJ_RHand},
    {DJ_Neck, DJ_LSh},    {DJ_LSh, DJ_LEl},     {DJ_LEl, DJ_LHand},
    {DJ_RHip, DJ_RKnee},  {DJ_RKnee, DJ_RFoot},
    {DJ_LHip, DJ_LKnee},  {DJ_LKnee, DJ_LFoot},
};
constexpr float kNearM = 50.f;
constexpr float kMidM = 150.f;
constexpr uint64_t kMidUs = 8000;
constexpr uint64_t kFarVisUs = 25000;
constexpr uint64_t kOffUs = 50000;
constexpr uint64_t kOutUs = 100000;
constexpr uint64_t kBoneMidUs = 33000;
constexpr ULONGLONG kKindFlushMs = 2000;

using dayz_camera::Cam;
using dayz_camera::toScreen;

bool heapPtr(uint64_t v) { return v >= 0x10000 && v < 0x7FFFFFFF0000ull && v % 8 == 0; }

inline Vec3 vadd(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 vsub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 vscale(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float vdot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 vcross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float vlen(const Vec3& a) { return std::sqrt(vdot(a, a)); }
inline Vec3 vlerp(const Vec3& a, const Vec3& b, float t) { return vadd(vscale(a, 1 - t), vscale(b, t)); }
inline Vec3 rodrigues(const Vec3& v, const Vec3& k, float rad) {
    const float c = std::cos(rad), s = std::sin(rad);
    return vadd(vadd(vscale(v, c), vscale(vcross(k, v), s)), vscale(k, vdot(k, v) * (1 - c)));
}

}

static_assert(dz::kVsTransform + 36 == dz::kVsPos, "VisualState position is the transform's translation");

std::string exeDir() {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    std::string p = path;
    return p.substr(0, p.find_last_of("\\/") + 1);
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void dzLoadRare() {
    gDzRare.clear();
    FILE* f = nullptr;
    if (fopen_s(&f, (exeDir() + "dayz_rare.txt").c_str(), "r") || !f) return;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        std::string s = line;
        s = s.substr(0, s.find('#'));
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
        size_t a = 0;
        while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        if (a < s.size()) gDzRare.push_back(lower(s.substr(a)));
    }
    std::fclose(f);
    logLine("[*] dayz_rare.txt: %zu rare item pattern(s)", gDzRare.size());
}

bool dzIsRare(const std::string& name) {
    if (name.empty()) return false;
    const std::string n = lower(name);
    for (const std::string& r : gDzRare) {
        if (!r.empty() && r.back() == '*') {
            if (n.compare(0, r.size() - 1, r, 0, r.size() - 1) == 0) return true;
        } else if (n == r) {
            return true;
        }
    }
    return false;
}

int dzLootCategory(int vtCat, const std::string& name) {
    const auto category = loot::classify(vtCat, name);
    return category != loot::CoveredVehicle && category != loot::HighValue &&
        !loot::shown(loot::kStashLoot, category) && dzIsRare(name) ? LC_Rare : category;
}

std::string dzPretty(int kind, const std::string& raw) {
    static const std::pair<const char*, const char*> kAnimals[] = {
        {"CervusElaphus", "Deer"},       {"CapreolusCapreolus", "Roe deer"}, {"SusScrofa", "Boar"},
        {"SusDomesticus", "Pig"},        {"BosTaurus", "Cow"},               {"OvisAries", "Sheep"},
        {"CapraHircus", "Goat"},         {"GallusGallus", "Chicken"},        {"CanisLupus", "Wolf"},
        {"UrsusArctos", "Bear"},         {"UrsusMaritimus", "Polar bear"},   {"LepusEuropaeus", "Hare"},
        {"VulpesVulpes", "Fox"},         {"RangiferTarandus", "Reindeer"},
    };
    static const std::pair<const char*, const char*> kVehicles[] = {
        {"OffroadHatchback", "Ada 4x4"}, {"CivilianSedan", "Olga 24"}, {"Hatchback_02", "Gunter 2"}, {"Sedan_02", "Sarka 120"},
        {"Truck_01", "M3S truck"},       {"Offroad_02", "Humvee"},     {"Boat_", "Boat"},
    };
    if (kind == 3) {
        for (const auto& [k, v] : kAnimals)
            if (raw.find(k) != std::string::npos) return v;
        return raw.rfind("Animal_", 0) == 0 ? raw.substr(7) : raw;
    }
    if (kind == 4)
        for (const auto& [k, v] : kVehicles)
            if (raw.find(k) != std::string::npos) return v;
    return raw;
}

std::vector<std::string> dzTypeNames(const std::vector<uint64_t>& objs) {
    std::vector<uint64_t> cfg(objs.size(), 0), str(objs.size(), 0);
    std::vector<Process::ReadReq> rq;
    for (size_t i = 0; i < objs.size(); ++i) rq.push_back({uintptr_t(objs[i] + dz::kItemCfg), &cfg[i], 8});
    gProc->readMany(rq);
    rq.clear();
    for (size_t i = 0; i < objs.size(); ++i) rq.push_back({uintptr_t(dz::heapPtr(cfg[i]) ? cfg[i] + dz::kCfgName : 0), &str[i], 8});
    gProc->readMany(rq);
    constexpr size_t kN = 48;
    std::vector<char> txt(objs.size() * kN, 0);
    rq.clear();
    for (size_t i = 0; i < objs.size(); ++i) rq.push_back({uintptr_t(dz::heapPtr(str[i]) ? str[i] + dz::kNameText : 0), &txt[i * kN], kN});
    gProc->readMany(rq);
    std::vector<std::string> out(objs.size());
    for (size_t i = 0; i < objs.size(); ++i) {
        if (!rq[i].ok) continue;
        const char* t = &txt[i * kN];
        size_t n = 0;
        bool ident = std::isalpha(static_cast<unsigned char>(t[0])) != 0;
        while (ident && n < kN && t[n]) {
            const unsigned char c = static_cast<unsigned char>(t[n]);
            ident = std::isalnum(c) || c == '_';
            ++n;
        }
        if (ident && n >= 3 && n < kN) out[i] = std::string(t, n);
    }
    return out;
}

float dzMapSize(const std::string& map) {
    static const std::pair<const char*, float> kMaps[] = {
        {"chernarusplus", 15360.f}, {"livonia", 12800.f}, {"enoch", 12800.f},   {"namalsk", 12800.f}, {"sakhal", 15360.f}, {"deerisle", 16384.f},
        {"esseker", 12800.f},       {"takistan", 12800.f}, {"banov", 15360.f},  {"alteria", 8192.f},  {"deadfall", 10000.f}, {"lux", 15360.f},
    };
    const std::string m = lower(map);
    if (const float s = mapdl::savedSize(m); s > 0) return s;
    for (const auto& [k, v] : kMaps)
        if (m == k) return v;
    if (const mapdl::Entry* e = mapdl::find(m)) return float(e->size);
    return 15360;
}

bool dzMapImageExists(const std::string& base) {
    for (const char* ext : {".png", ".jpg"}) {
        const DWORD a = GetFileAttributesA((base + ext).c_str());
        if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) return true;
    }
    return false;
}
std::string dzMapStyleBase(const std::string& id, bool topo) { return exeDir() + "maps\\" + id + (topo ? "_topo" : ""); }
std::string dzMapBase(const std::string& id) {
    const std::string want = dzMapStyleBase(id, gSettings.dzMapTopo);
    if (dzMapImageExists(want)) return want;
    const std::string other = dzMapStyleBase(id, !gSettings.dzMapTopo);
    return dzMapImageExists(other) ? other : want;
}

int gMapsGen = 0;
std::string gMapTried;

const std::vector<radar::Config::MapItem>& radarMapList() {
    static std::vector<radar::Config::MapItem> list;
    static int gen = -1;
    static int topo = -1;
    static std::string cur;
    if (gen == gMapsGen && topo == int(gSettings.dzMapTopo) && cur == gSettings.dzMap) return list;
    gen = gMapsGen;
    topo = int(gSettings.dzMapTopo);
    cur = gSettings.dzMap;
    list.clear();
    std::vector<std::string> ids;
    auto add = [&](const std::string& id) {
        if (!id.empty() && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
    };
    auto endsWith = [](const std::string& s, const char* suf) {
        const size_t n = std::strlen(suf);
        return s.size() > n && s.compare(s.size() - n, n, suf) == 0;
    };
    for (const char* ext : {"\\*.png", "\\*.jpg"}) {
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA((exeDir() + "maps" + ext).c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            std::string n = fd.cFileName;
            const size_t dot = n.find_last_of('.');
            if (dot != std::string::npos) n.resize(dot);
            if (endsWith(n, "_names")) continue;
            if (endsWith(n, "_topo")) n.resize(n.size() - 5);
            add(lower(n));
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    for (const mapdl::Entry& e : mapdl::catalog()) add(e.id);
    add(gSettings.dzMap);
    for (const std::string& id : ids)
        list.push_back({id, mapdl::label(id), dzMapImageExists(dzMapStyleBase(id, gSettings.dzMapTopo)), mapdl::official(id)});
    auto rank = [](const radar::Config::MapItem& m) {
        const auto& c = mapdl::catalog();
        for (size_t i = 0; i < c.size(); ++i)
            if (m.official && m.id == c[i].id) return int(i);
        return 1000;
    };
    std::sort(list.begin(), list.end(), [&](const auto& a, const auto& b) {
        const int ra = rank(a), rb = rank(b);
        return ra != rb ? ra < rb : lower(a.label) < lower(b.label);
    });
    return list;
}

std::string dzMapIdForWorld(const std::string& worldName) {
    std::string w = lower(worldName);
    const size_t slash = w.find_last_of("/\\");
    if (slash != std::string::npos) w = w.substr(slash + 1);
    if (w.empty()) return "";
    auto resolve = [](const std::string& n) -> std::string {
        if (n.empty()) return "";
        if (n == "chernarus") return "chernarusplus";
        if (n == "enoch") return "livonia";
        if (n == "takistanplus") return "takistan";
        if (mapdl::find(n) || dzMapImageExists(dzMapStyleBase(n, false)) || dzMapImageExists(dzMapStyleBase(n, true))) return n;
        return "";
    };
    if (std::string id = resolve(w); !id.empty()) return id;
    const size_t dot = w.find_last_of('.');
    if (dot != std::string::npos) return resolve(w.substr(dot + 1));
    return "";
}

void dzMapDownloads() {
    static int gen = 0;
    static ULONGLONG checked = 0;
    static const bool dirSet = [] {
        mapdl::setDir(exeDir() + "maps\\");
        return true;
    }();
    (void)dirSet;
    const mapdl::Status st = mapdl::status();
    if (st.generation != gen) {
        gen = st.generation;
        ++gMapsGen;
        radar::reloadMaps();
        if (gGpu) gGpu->releaseImages();
    }
    const std::string key = gSettings.dzMap + (gSettings.dzMapTopo ? "|topo" : "|sat");
    const ULONGLONG now = GetTickCount64();
    if (st.busy || key == gMapTried || (now - checked < 1000)) return;
    checked = now;
    if (gSettings.dzMap.empty() || dzMapImageExists(dzMapStyleBase(gSettings.dzMap, gSettings.dzMapTopo))) return;
    gMapTried = key;
    mapdl::start(gSettings.dzMap, gSettings.dzMapTopo, gSettings.dzMapHigh);
}
void dzMapDownloadNow(const std::string& id) {
    gMapTried = id + (gSettings.dzMapTopo ? "|topo" : "|sat");
    mapdl::start(id, gSettings.dzMapTopo, gSettings.dzMapHigh);
}

std::mutex gDzMapMx;
std::string gDzMapDetected;
std::string gDzMapSeen;
uint64_t gDzMapSeenWorld = 0;
std::atomic<bool> gDzMapRedetect{false};

void dzDetectMap(uint64_t world) {
    if (!gProc || !world) return;
    static ULONGLONG tick = 0;
    static std::string last;
    static uint64_t previousWorld = 0;
    const ULONGLONG now = GetTickCount64();
    const bool redetect = gDzMapRedetect.exchange(false);
    if (redetect || world != previousWorld) {
        previousWorld = world;
        last.clear();
        tick = 0;
    }
    if (tick && now - tick < 5000) return;
    tick = now;

    uint64_t nc = 0, str = 0;
    uint8_t raw[64] = {};
    if (!gProc->read(uintptr_t(gProc->module().base + gDzNcRva), nc) || !dz::heapPtr(nc))
        return;
    if (gDzNcPtrOff && (!gProc->read(uintptr_t(nc + gDzNcPtrOff), nc) || !dz::heapPtr(nc)))
        return;
    if (!gProc->read(uintptr_t(nc + dz::kNcWorldName), str) || !dz::heapPtr(str) ||
        !gProc->read(uintptr_t(str + dz::kNameText), raw, sizeof raw - 1))
        return;
    std::string text;
    for (size_t i = 0; i < sizeof raw && raw[i]; ++i) {
        if (raw[i] < 0x20 || raw[i] >= 0x7F) return;
        text += char(raw[i]);
    }

    const std::string id = text.empty() ? std::string() : dzMapIdForWorld(text);
    if (id.empty()) return;
#ifndef HIRSCHGANGWARE_NO_DIAG
    static std::string lastText;
    if (text != lastText) {
        lastText = text;
        logLine("[+] radar: game world '%s' -> map %s", text.c_str(), id.c_str());
    }
#endif
    std::lock_guard<std::mutex> lk(gDzMapMx);
    if (gDzMapSeenWorld == world && gDzMapSeen != id) {
        ++gDzEventRevision;
        ++gDzCorpseMapRevision;
    }
    gDzMapSeen = id;
    gDzMapSeenWorld = world;
    if (id != last) {
        last = id;
        gDzMapDetected = id;
    }
}

struct DzCamShare {
    dz::Cam c{};
    uint64_t world = 0;
    uint64_t tUs = 0;
    uint64_t tChangeUs = 0;
    Vec3 omega{}, vel{};
    uint64_t source = 0;
};
std::mutex gDzCamMx;
DzCamShare gDzCamShare;
dayz_camera::VisualProjection gDzVisualProjection;
double gDzAssistDrawRadiusPx=0;

bool dzMaybeVisible(const dz::Cam& c, const Vec3& feet) {
    constexpr float kR = 1.5f;
    constexpr float kMargin = 0.35f;
    const Vec3 d{feet.x - c.pos.x, feet.y + 0.9f - c.pos.y, feet.z - c.pos.z};
    const float x = dz::vdot(d, c.right), y = dz::vdot(d, c.up), z = dz::vdot(d, c.fwd);
    if (x * x + y * y + z * z < 25.f) return true;
    if (z < -kR) return false;
    const float tx = std::tan(std::min(std::atan(c.px) + kMargin, 1.45f));
    const float ty = std::tan(std::min(std::atan(c.py) + kMargin, 1.45f));
    return std::fabs(x) <= z * tx + kR * std::sqrt(1 + tx * tx) && std::fabs(y) <= z * ty + kR * std::sqrt(1 + ty * ty);
}

Vec3 boneToWorld(const float tf[12], const Vec3& l) {
    return {tf[9] + l.x * tf[0] + l.y * tf[3] + l.z * tf[6], tf[10] + l.x * tf[1] + l.y * tf[4] + l.z * tf[7],
            tf[11] + l.x * tf[2] + l.y * tf[5] + l.z * tf[8]};
}

bool placeJoints(DzSnap::E& e, const float tf[12], const Vec3* local,
                 const Process::ReadReq* rq, size_t count, uint64_t sampledAt) {
    std::array<Vec3, DJ_Count> j;
    const Vec3 root{tf[9], tf[10], tf[11]};
    for (int b = 0; b < DJ_Count; ++b) {
        if (!rq[b].ok) { j[b] = {NAN, NAN, NAN}; continue; }
        j[b] = overlay_skeleton::validatedJoint(boneToWorld(tf, local[b]), root);
        if (dayz_camera::finite(j[b])) e.validJoints |= uint32_t(1) << b;
        else e.rejectedJoints |= uint32_t(1) << b;
    }
    if (!overlay_skeleton::hasMeasuredLink(j, dz::kDzSkelBones, DJ_Pelvis)) return false;
    std::array<Vec3, kPoseSampleCount> ofs;
    for (int b = 0; b < DJ_Count; ++b) {
        e.joints[b] = j[b];
        ofs[b] = {j[b].x - tf[9], j[b].y - tf[10], j[b].z - tf[11]};
    }
    for (size_t side = 0; side < e.overlayHips.size(); ++side) {
        const size_t sample = DJ_Count + side;
        Vec3 point{NAN, NAN, NAN};
        if (sample < count && rq[sample].ok) {
            const Vec3 p = boneToWorld(tf, local[sample]);
            if (overlay_skeleton::distanceSquared(p, root) < 25.f) point = p;
        }
        e.overlayHips[side] = point;
        ofs[sample] = dz::vsub(point, root);
    }
    e.hasBones = true;
    e.jointsUs = sampledAt;
    gDzEntJointUs[e.ptr] = e.jointsUs;
    gDzEntJointOfs[e.ptr] = ofs;
    return true;
}

size_t queueJointReads(std::vector<Process::ReadReq>& reqs, uint64_t arr, int kind,
                       std::array<Vec3, kPoseSampleCount>& positions) {
    const int* model = kind == 1 ? dz::kBonePlayer : dz::kBoneInfected;
    const auto queue = [&](int bone, size_t slot) {
        reqs.push_back({uintptr_t(arr + dz::kBoneTrans + uint32_t(bone) * dz::kBoneStride), &positions[slot], 12});
    };
    for (int i = 0; i < DJ_Count; ++i) queue(model[i], size_t(i));
    if (kind != 1 || !gDzUseIdentityRoster) return DJ_Count;
    for (size_t side = 0; side < dz::kPlayerOverlayHipsNov30.size(); ++side) queue(dz::kPlayerOverlayHipsNov30[side], DJ_Count + side);
    return kPoseSampleCount;
}

void clearJointPose(uint64_t entity) {
    gDzEntJointUs.erase(entity);
    gDzEntJointOfs.erase(entity);
}

struct BoneJob {
    uint64_t ent;
    int kind;
    size_t entIdx;
    size_t first = SIZE_MAX, count = 0;
    float tf[12] = {};
    uint64_t visualState = 0, currentVisualState = 0;
    DzBoneChain source, current;
};

void queuePoseSourceChecks(std::vector<Process::ReadReq>& reqs, uint64_t entity, int kind,
                           const DzBoneChain& source, DzBoneChain& current) {
    reqs.push_back({uintptr_t(entity + (kind == 1 ? dz::kSkelPlayer : dz::kSkelInfected)), &current.skel, 8});
    reqs.push_back({uintptr_t(source.skel + dz::kAnimClass), &current.anim, 8});
    reqs.push_back({uintptr_t(source.anim + dz::kMatrixArray), &current.arr, 8});
}

void readBonesBatch(std::vector<BoneJob>& jobs, DzSnap& out) {
    if (jobs.empty()) return;
    std::vector<Process::ReadReq> reqs;

    for (auto& j : jobs)
        reqs.push_back({uintptr_t(j.ent + (j.kind == 1 ? dz::kSkelPlayer : dz::kSkelInfected)), &j.source.skel, 8});
    gProc->readMany(reqs);
    for (size_t i = 0; i < jobs.size(); ++i)
        if (!reqs[i].ok || !dz::heapPtr(jobs[i].source.skel)) jobs[i].source.skel = 0;

    reqs.clear();
    for (auto& j : jobs)
        if (j.source.skel) reqs.push_back({uintptr_t(j.source.skel + dz::kAnimClass), &j.source.anim, 8});
    gProc->readMany(reqs);
    for (const auto& req : reqs) {
        auto& value = *static_cast<uint64_t*>(req.out);
        if (!req.ok || !dz::heapPtr(value)) value = 0;
    }

    reqs.clear();
    for (auto& j : jobs)
        if (j.source.anim) reqs.push_back({uintptr_t(j.source.anim + dz::kMatrixArray), &j.source.arr, 8});
    gProc->readMany(reqs);
    for (const auto& req : reqs) {
        auto& value = *static_cast<uint64_t*>(req.out);
        if (!req.ok || !dz::heapPtr(value)) value = 0;
    }

    reqs.clear();
    std::vector<std::array<Vec3, kPoseSampleCount>> locals(jobs.size());
    for (size_t k = 0; k < jobs.size(); ++k) {
        auto& j = jobs[k];
        if (!j.source.arr) continue;
        j.first = reqs.size();
        j.count = queueJointReads(reqs, j.source.arr, j.kind, locals[k]);
        queuePoseSourceChecks(reqs, j.ent, j.kind, j.source, j.current);
        reqs.push_back({uintptr_t(j.ent + dz::kVisualState), &j.currentVisualState, 8});
    }
    gProc->readMany(reqs);
    const uint64_t sampledAt = qpcUs();

    for (size_t k = 0; k < jobs.size(); ++k) {
        const auto& j = jobs[k];
        auto& entity = out.ents[j.entIdx];
        entity.poseRead = PoseRead::ChainUnavailable;
        if (j.first == SIZE_MAX) continue;
        const size_t check = j.first + j.count;
        if (!reqs[check].ok || !reqs[check + 1].ok || !reqs[check + 2].ok || !reqs[check + 3].ok) continue;
        if (!j.source.matches(j.current) || j.visualState != j.currentVisualState) {
            entity.poseRead = PoseRead::SourceChanged;
            clearJointPose(j.ent);
            continue;
        }
        entity.poseRead = PoseRead::JointsRejected;
        if (placeJoints(entity, j.tf, locals[k].data(), &reqs[j.first], j.count, sampledAt)) {
            entity.poseRead = PoseRead::Accepted;
            gDzEntChain[j.ent] = j.source;
        }
    }
}

#ifndef HIRSCHGANGWARE_NO_DIAG
void readBonesWorld(uint64_t entity, int kind, uint64_t vs, std::vector<Vec3>& out) {
    out.clear();
    const uint32_t skelOff = (kind == 1) ? dz::kSkelPlayer : dz::kSkelInfected;
    uint64_t skeleton = 0, animClass = 0, matrixArray = 0;
    const bool okSkel = gProc->read(entity + skelOff, skeleton) && dz::heapPtr(skeleton);
    const bool okAnim = okSkel && gProc->read(skeleton + dz::kAnimClass, animClass) && dz::heapPtr(animClass);
    const bool okArr = okAnim && gProc->read(animClass + dz::kMatrixArray, matrixArray) && dz::heapPtr(matrixArray);
#ifndef HIRSCHGANGWARE_NO_DIAG
    static ULONGLONG lastChainLog = 0;
    const ULONGLONG t = GetTickCount64();
    if (t - lastChainLog >= 2000) {
        lastChainLog = t;
        logLine("[log] bonechain kind %d: ent 0x%llX skel 0x%llX anim 0x%llX arr 0x%llX", kind,
                (unsigned long long)entity, (unsigned long long)skeleton, (unsigned long long)animClass, (unsigned long long)matrixArray);
    }
#endif
    if (!okArr) return;
    float tf[12] = {};
    if (!gProc->read(vs + dz::kVsTransform, tf)) return;
    const Vec3 r0{tf[0], tf[1], tf[2]}, r1{tf[3], tf[4], tf[5]}, r2{tf[6], tf[7], tf[8]}, T{tf[9], tf[10], tf[11]};
    std::vector<Vec3> local(dz::kMaxBones);
    std::vector<Process::ReadReq> reqs;
    for (int i = 0; i < dz::kMaxBones; ++i)
        reqs.push_back({uintptr_t(matrixArray + dz::kBoneTrans + uint32_t(i) * dz::kBoneStride), &local[i], 12});
    gProc->readMany(reqs);
    out.assign(dz::kMaxBones, Vec3{NAN, NAN, NAN});
    for (int i = 0; i < dz::kMaxBones; ++i) {
        if (!reqs[i].ok) continue;
        const Vec3& l = local[i];
        out[i] = {T.x + l.x * r0.x + l.y * r1.x + l.z * r2.x, T.y + l.x * r0.y + l.y * r1.y + l.z * r2.y,
                  T.z + l.x * r0.z + l.y * r1.z + l.z * r2.z};
    }
}
#endif

// ---------------------------------------------------------------------------
// RVA self-healing. A game patch moves the globals; instead of waiting for a
// new number the tool validates the current value, then the expected patch
// delta, then a small sweep. What it picked is written to the log.
// weak = plausible, strong = entity list / name string populated (only in game).
// ---------------------------------------------------------------------------
uint32_t gDzWorldRva = dz::kWorld;
uint32_t gDzNcRva = dz::kNetClient;
uint32_t gDzNcPtrOff = 0;
bool gDzRvaResolved = false;
ULONGLONG gDzRvaNextTry = 0;

bool dzWorldOk(uintptr_t base, uint32_t rva, bool* strong) {
    uint64_t w = 0, cam = 0, nr[2] = {};
    if (!gProc->read(base + rva, &w, 8) || !dz::heapPtr(w)) return false;
    if (!gProc->read(w + dz::kCamera, &cam, 8) || !dz::heapPtr(cam)) return false;
    if (strong) *strong = false;
    if (!gProc->read(w + dz::kNear, nr, 16)) return true;
    const uint64_t n = nr[1] & 0xFFFFFFFF;
    if (strong && dz::heapPtr(nr[0]) && n > 0 && n <= dz::kMaxEnts) *strong = true;
    return true;
}

bool dzNcOk(uintptr_t base, uint32_t rva, uint32_t* offOut, bool* strong) {
    for (const uint32_t off : {0u, 0x8u}) {
        uint64_t nc = 0, str = 0;
        uint8_t raw[24] = {};
        if (!gProc->read(base + rva, &nc, 8) || !dz::heapPtr(nc)) continue;
        if (off) {
            uint64_t cl = 0;
            if (!gProc->read(nc + off, &cl, 8) || !dz::heapPtr(cl)) continue;
            nc = cl;
        }
        if (!gProc->read(nc + dz::kNcWorldName, &str, 8) || !dz::heapPtr(str)) continue;
        if (offOut) *offOut = off;
        if (strong) *strong = false;
        if (!gProc->read(str + dz::kNameText, raw, sizeof raw - 1)) return true;
        if (strong && raw[0] >= 0x20 && raw[0] < 0x7F) *strong = true;
        return true;
    }
    return false;
}

void dzResolveRvas(bool force) {
    if (!gProc) return;
    if (gDzRvaResolved && !force) return;
    if (!force && gDzRvaNextTry && GetTickCount64() < gDzRvaNextTry) return;
    const uintptr_t base = gProc->module().base;
    const ULONGLONG t0 = GetTickCount64();
    bool wStrong = false, nStrong = false;

    // World: keep what we have; try the expected patch deltas for a strong hit; sweep only if dead
    bool wOk = dzWorldOk(base, gDzWorldRva, &wStrong);
    if (!wStrong) {
        static const uint32_t deltas[] = {0x1208, 0x1230, 0x1000, 0x134B8, 0x13550, -0x1000, -0x2000, 0x2000};
        for (uint32_t d : deltas) {
            const uint32_t rva = uint32_t(int32_t(gDzWorldRva) + int32_t(d));
            bool s = false;
            if (dzWorldOk(base, rva, &s) && s) {
                gDzWorldRva = rva;
                wStrong = true;
                wOk = true;
                break;
            }
        }
    }
    if (!wOk) {
        for (int off = -0x4000; off <= 0x4000 && !wOk; off += 8) {
            const uint32_t rva = uint32_t(int32_t(dz::kWorld) + off);
            bool s = false;
            if (dzWorldOk(base, rva, &s)) {
                gDzWorldRva = rva;
                wStrong = s;
                wOk = true;
            }
        }
    }

    const auto client = player_roster::locateClient(dz::kNetClient, gDzNcRva,
        [&](uint32_t rva, uint32_t* member, bool* strong) { return dzNcOk(base, rva, member, strong); });
    if (client.rva) {
        gDzNcRva = client.rva;
        gDzNcPtrOff = client.member;
        nStrong = client.strong;
    }

    logLine("[*] rva-resolve: World=0x%X (%s) NetClient=0x%X ptrOff=0x%X (%s) in %llu ms", gDzWorldRva, wStrong ? "in-game" : "weak",
            gDzNcRva, gDzNcPtrOff, nStrong ? "in-game" : "weak", (unsigned long long)(GetTickCount64() - t0));
    gDzRvaResolved = wStrong && nStrong;
    gDzRvaNextTry = GetTickCount64() + (gDzRvaResolved ? 60000 : 20000);
}

void scanDayz(DzSnap& out, const char*& stage) {
    const uintptr_t base = gProc->module().base;
    const ULONGLONG now = GetTickCount64();
    dzResolveRvas(false);
    uint64_t world = gDzWorld;
    if (!world || now - gDzWorldTick >= 1000) {
        std::vector<Process::ReadReq> wreq = {{base + gDzWorldRva, &world, 8}};
        gProc->readMany(wreq);
        stage = "World pointer unreadable or null (in game?)";
        if (!wreq[0].ok || !dz::heapPtr(world)) {
            if (wreq[0].ok) gDzCorpseTracker.clear();
            gDzWorld = 0;
            return;
        }
        static uint64_t namesWorld = 0;
        if (world != namesWorld) {
            namesWorld = world;
            gDzMeName.clear();
            gDzRoster.clear();
            gDzRosterClient = {};
            gDzRosterTick = 0;
            gDzEntName.clear();
            gDzWebTrackIds.clear();
            gDzWebTrackNetIds.clear();
            gDzOnline.reset();
            gDzEntNetId.clear();
            gDzEntKind.clear();
            gDzEntChain.clear();
            gDzEntJointOfs.clear();
            gDzEntJointUs.clear();
            gDzServerTick = 0;
        }
        gDzWorld = world;
        gDzWorldTick = now;
    }
    out.world = world;
    dzDetectMap(world);
    {
        std::lock_guard<std::mutex> lock(gDzMapMx);
        if (gDzMapSeenWorld == world) out.mapId = gDzMapSeen;
    }
    std::vector<Process::ReadReq> reqs;

    uint64_t cam = 0, link = 0;
    uint64_t tables[2][2] = {};
    reqs = {{uintptr_t(world + dz::kCamera), &cam, 8},
            {uintptr_t(world + dz::kNear), tables[0], 16},
            {uintptr_t(world + dz::kFar), tables[1], 16},
            {uintptr_t(world + dz::kLocalLink), &link, 8}};
    gProc->readMany(reqs);
    // Camera availability is independent of the world-space scan and radar.
    if (reqs[0].ok && dz::heapPtr(cam)) out.cam = cam;
    out.missingEntityTable = !reqs[1].ok || !reqs[2].ok;

    std::vector<uint64_t> slots;
    std::vector<std::pair<size_t, size_t>> spans;
    for (auto& t : tables) {
        const uint64_t n = t[1] & 0xFFFFFFFF;
        if (!dz::heapPtr(t[0]) || n == 0 || n > dz::kMaxEnts) continue;
        spans.push_back({slots.size(), size_t(n)});
        slots.resize(slots.size() + n, 0);
    }
    uint64_t localInner = 0;
    reqs.clear();
    size_t ti = 0;
    for (auto& t : tables) {
        const uint64_t n = t[1] & 0xFFFFFFFF;
        if (!dz::heapPtr(t[0]) || n == 0 || n > dz::kMaxEnts) continue;
        reqs.push_back({uintptr_t(t[0]), &slots[spans[ti].first], spans[ti].second * 8});
        ++ti;
    }
    if (dz::heapPtr(link)) reqs.push_back({uintptr_t(link + dz::kLocalDeref), &localInner, 8});
    if (!reqs.empty()) gProc->readMany(reqs);
    for (size_t i = 0; i < ti; ++i) out.missingEntityTable |= !reqs[i].ok;
    const uint64_t local = dz::heapPtr(localInner) ? localInner - dz::kLocalAdj : 0;

    std::vector<uint64_t> ents;
    std::unordered_set<uint64_t> uniqueEntities;
    for (uint64_t s : slots)
        if (dz::heapPtr(s) && s != local && uniqueEntities.insert(s).second) ents.push_back(s);
    if (local) ents.push_back(local);
    out.slots = ents.size();
    if (gDzReadEvents.load(std::memory_order_relaxed) || gDzReadStashLoot.load(std::memory_order_relaxed) ||
        gDzReadCoveredVehicles.load(std::memory_order_relaxed) || gDzReadHighValues.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> lock(gDzLootMx);
        if (gDzEventSlotsWorld != world || now - gDzEventSlotsAt >= 300) {
            gDzEventSlots = ents;
            gDzEventSlotsWorld = world;
            gDzEventSlotsAt = now;
        }
    }

    const bool refreshKinds = now - gDzFlushTick >= dz::kKindFlushMs;
    if (refreshKinds) gDzFlushTick = now;
    const bool posSweep = now - gDzPosSweepTick >= 10000;
    if (posSweep) {
        gDzEntName.clear();
        gDzPosSweepTick = now;
    }

    std::vector<uint64_t> unknown;
    for (uint64_t e : ents)
        if (e != local && (refreshKinds || gDzEntKind.find(e) == gDzEntKind.end())) unknown.push_back(e);
    if (!unknown.empty()) {
        std::vector<uint64_t> vts(unknown.size(), 0);
        reqs.clear();
        for (size_t i = 0; i < unknown.size(); ++i) reqs.push_back({uintptr_t(unknown[i]), &vts[i], 8});
        gProc->readMany(reqs);
        for (size_t i = 0; i < unknown.size(); ++i) {
            if (!reqs[i].ok) continue;
            const auto k = gDzKinds.find(vts[i]);
            gDzEntKind[unknown[i]] = (k == gDzKinds.end()) ? 0 : k->second;
        }
    }

    struct Target {
        uint64_t ptr;
        int kind;
    };
    std::vector<Target> targets;
    for (uint64_t e : ents) {
        if (e == local) { targets.push_back({e, 0}); continue; }
        const auto it = gDzEntKind.find(e);
        if (it == gDzEntKind.end()) continue;
        const int k = it->second;
        if (k == 1 || (k == 2 && gSettings.dzInfected) || (k == 3 && gSettings.dzAnimals) || (k == 4 && gSettings.dzVehicles)) targets.push_back({e, k});
    }
    out.targets = targets.size();
    if (posSweep) {
        for (auto it = gDzEntKind.begin(); it != gDzEntKind.end();)
            it = uniqueEntities.count(it->first) ? std::next(it) : gDzEntKind.erase(it);
        std::unordered_set<uint64_t> live;
        for (const Target& t : targets) live.insert(t.ptr);
        const auto prune = [&live](auto& m) {
            for (auto it = m.begin(); it != m.end();) it = live.count(it->first) ? std::next(it) : m.erase(it);
        };
        prune(gDzEntPos);
        prune(gDzEntVs);
        prune(gDzEntVel);
        prune(gDzEntPosUs);
        prune(gDzEntFwd);
        prune(gDzWebTrackIds);
        prune(gDzWebTrackNetIds);
        prune(gDzEntJointOfs);
        prune(gDzEntChain);
        prune(gDzEntJointUs);
        prune(gDzEntReadUs);
        prune(gDzEntDead);
    }

#ifndef HIRSCHGANGWARE_NO_DIAG
    {
        constexpr ULONGLONG kArmDelayMs = 8000;
        size_t remotePlayers = 0;
        for (const auto& t : targets) if (t.kind == 1) ++remotePlayers;
        static uint64_t armedWorld = 0, seenWorld = 0;
        static ULONGLONG seenAt = 0;
        const ULONGLONG nowArm = GetTickCount64();
        if (seenWorld != gDzWorld) { seenWorld = gDzWorld; seenAt = nowArm; }
        if (gWantSweep && armedWorld != gDzWorld && gDzWorld && nowArm - seenAt >= 3000) {
            armedWorld = gDzWorld;
            logLine("[*] forced discover sweep queued (--sweep)");
            tel::requestDiscover(std::string());
        }
        if (!gDzUseIdentityRoster && armedWorld != gDzWorld && remotePlayers > 0 &&
            nowArm - seenAt >= kArmDelayMs && gDzRoster.empty()) {
            tel::requestDiscover(kQuickSweep);
            armedWorld = gDzWorld;
            logLine("[*] name discovery: %zu remote survivor(s) in range, own name %s - auto sweep queued", remotePlayers,
                    gDzMeName.empty() ? "UNRESOLVED" : ("\"" + gDzMeName + "\"").c_str());
        }
    }
#endif

    DzCamShare cs;
    {
        std::lock_guard<std::mutex> lk(gDzCamMx);
        cs = gDzCamShare;
    }
    const bool camFresh = cs.world == world && dayz_camera::validLens(cs.c) &&
        dayz_camera::fresh(cs.tUs, qpcUs(), 250000);
    const Vec3 camPos = cs.c.pos;
    const uint64_t schedUs = qpcUs();
    const float readRange = float(gSettings.dzRange) + 40.f;
    const auto camDist = [&camPos](const Vec3& p) {
        const float dx = p.x - camPos.x, dy = p.y - camPos.y, dz2 = p.z - camPos.z;
        return std::sqrt(dx * dx + dy * dy + dz2 * dz2);
    };
    std::vector<std::array<uint8_t, 16>> flags(targets.size());
    std::vector<std::array<float, 12>> tfs(targets.size());
    std::vector<char> tfOk(targets.size(), 0);
    std::vector<size_t> flagReq(targets.size(), SIZE_MAX);
    struct PositionRead { size_t req; uint64_t visualState; };
    std::vector<size_t> posTarget;
    std::vector<PositionRead> posRead;
    const int triggerBoneRange = gDzTriggerBoneRange.load(std::memory_order_relaxed);
    const int assistBoneRange = gAssistBoneRange.load(std::memory_order_relaxed);
    const bool overlayBones = gSettings.skeleton || gClutchBones.load(std::memory_order_relaxed);
    const bool wantBones = overlayBones || triggerBoneRange > 0 || assistBoneRange > 0;
    const float boneRange = float(overlayBones ? gSettings.dzRange : std::min(gSettings.dzRange, std::max(triggerBoneRange,assistBoneRange)));
    struct BoneRead {
        size_t ti, req, count;
        DzBoneChain source, current;
        std::array<Vec3, kPoseSampleCount> local;
    };
    std::vector<BoneRead> boneReads;
    boneReads.reserve(targets.size());
    std::vector<char> wantSkel(targets.size(), 0);
    reqs.clear();
    size_t notDue = 0;
    for (size_t i = 0; i < targets.size(); ++i) {
        const auto [ptr, kind] = targets[i];
        const auto vit = gDzEntVs.find(ptr);
        const bool haveVs = vit != gDzEntVs.end() && dz::heapPtr(vit->second);
        const auto pit = gDzEntPos.find(ptr);
        const auto death = gDzEntDead.find(ptr);
        const bool havePosition = pit != gDzEntPos.end();
        const float distance = havePosition ? camDist(pit->second) : 0.f;
        const bool visible = !camFresh || !havePosition ||
            (distance <= readRange && dzMaybeVisible(cs.c, pit->second));
        bool positionDue = ptr == local || !camFresh || !havePosition || death == gDzEntDead.end();
        if (!positionDue) {
            uint64_t budget = 0;
            if (distance > readRange) budget = dz::kOutUs;
            else if (distance > dz::kNearM) budget = !visible ? dz::kOffUs :
                distance <= dz::kMidM ? dz::kMidUs : dz::kFarVisUs;
            const auto rit = gDzEntReadUs.find(ptr);
            positionDue = rit == gDzEntReadUs.end() || schedUs - rit->second >= budget;
        }
        const bool poseEligible = wantBones && haveVs && havePosition && visible &&
            (death == gDzEntDead.end() || !death->second) && distance <= boneRange + 10.f &&
            (kind == 1 || (kind == 2 && (gSettings.skeleton ||
             (triggerBoneRange > 0 && distance <= float(triggerBoneRange) + 10.f))));
        const auto previousPose = poseEligible ? gDzEntJointUs.find(ptr) : gDzEntJointUs.end();
        const uint64_t acceptedAt = previousPose == gDzEntJointUs.end() ? 0 : previousPose->second;
        const uint64_t poseInterval = camFresh && distance > dz::kNearM ? dz::kBoneMidUs : 0;
        const auto due = overlay_skeleton::samplesDue(positionDue, poseEligible, acceptedAt, schedUs, poseInterval);
        if (!due.position && haveVs) { ++notDue; continue; }

        flagReq[i] = reqs.size();
        reqs.push_back({uintptr_t(ptr + dz::kFlags), flags[i].data(), 16});
        if (!haveVs) continue;
        posTarget.push_back(i);
        posRead.push_back({reqs.size(), vit->second});
        reqs.push_back({uintptr_t(vit->second + dz::kVsTransform), tfs[i].data(), 48});
        if (!due.pose) continue;
        wantSkel[i] = 1;
        const auto cit = gDzEntChain.find(ptr);
        if (cit == gDzEntChain.end()) continue;
        auto& br = boneReads.emplace_back();
        br.ti = i;
        br.req = reqs.size();
        br.source = cit->second;
        br.count = queueJointReads(reqs, br.source.arr, kind, br.local);
        queuePoseSourceChecks(reqs, ptr, kind, br.source, br.current);
    }
    if (!reqs.empty()) gProc->readMany(reqs);
    const uint64_t posNowUs = qpcUs();
    for (size_t k = 0; k < posTarget.size(); ++k) {
        const size_t i = posTarget[k];
        const uint64_t ptr = targets[i].ptr;
        if (!reqs[flagReq[i]].ok) continue;
        uint64_t currentVs = 0;
        std::memcpy(&currentVs, &flags[i][dz::kVisualState - dz::kFlags], sizeof currentVs);
        if (!overlay_skeleton::sameSource(posRead[k].visualState, currentVs, true)) {
            clearJointPose(ptr);
            gDzEntChain.erase(ptr);
            if (!dz::heapPtr(currentVs)) gDzEntVs.erase(ptr);
            continue;
        }
        if (!reqs[posRead[k].req].ok) continue;
        const std::array<float, 12>& tf = tfs[posTarget[k]];
        const Vec3 np{tf[9], tf[10], tf[11]};
        if (!overlay_skeleton::validPosition(np)) continue;
        tfOk[i] = 1;
        gDzEntReadUs[ptr] = posNowUs;
        gDzEntFwd[ptr] = {tf[6], tf[8]};
        const auto oldP = gDzEntPos.find(ptr);
        const auto oldT = gDzEntPosUs.find(ptr);
        if (oldP != gDzEntPos.end() && oldT != gDzEntPosUs.end()) {
            if (np.x == oldP->second.x && np.y == oldP->second.y && np.z == oldP->second.z) {
                if (posNowUs - oldT->second > 150000) gDzEntVel.erase(ptr);
                continue;
            }
            const double dt = double(posNowUs - oldT->second) / 1e6;
            if (dt > 0.002 && dt < 1.0) {
                Vec3 v{float((np.x - oldP->second.x) / dt), float((np.y - oldP->second.y) / dt),
                       float((np.z - oldP->second.z) / dt)};
                if (v.x * v.x + v.y * v.y + v.z * v.z < 15.0f * 15.0f) {
                    const auto vit = gDzEntVel.find(ptr);
                    if (vit == gDzEntVel.end()) gDzEntVel[ptr] = v;
                    else {
                        vit->second.x = vit->second.x * 0.6f + v.x * 0.4f;
                        vit->second.y = vit->second.y * 0.6f + v.y * 0.4f;
                        vit->second.z = vit->second.z * 0.6f + v.z * 0.4f;
                    }
                } else {
                    gDzEntVel.erase(ptr);
                }
            }
        }
        gDzEntPos[ptr] = np;
        gDzEntPosUs[ptr] = posNowUs;
    }
    out.tUs = posNowUs;

    std::vector<size_t> entOf(targets.size(), SIZE_MAX);
    std::vector<size_t> needNameIdx;
    std::vector<uint64_t> needNamePtr;

    const uint64_t deathTick = GetTickCount64();
    out.corpseMapRevision = gDzCorpseMapRevision.load(std::memory_order_relaxed);
    gDzCorpseTracker.begin(world, out.corpseMapRevision, deathTick);
    int dead = 0;
    for (size_t i = 0; i < targets.size(); ++i) {
        const uint64_t ptr = targets[i].ptr;
        const bool isLocal = (ptr == local);
        bool isDead;
        if (flagReq[i] != SIZE_MAX && reqs[flagReq[i]].ok) {
            isDead = targets[i].kind != 4 && (flags[i][dz::kIsDead - dz::kFlags] & 0x04);
            gDzEntDead[ptr] = isDead;
            uint64_t vs = 0;
            std::memcpy(&vs, &flags[i][dz::kVisualState - dz::kFlags], 8);
            bool needDeathPosition = false;
            if (isLocal || targets[i].kind == 1) {
                std::optional<radar_event::Point> deathPosition;
                const auto previousVs = gDzEntVs.find(ptr);
                if (isDead && tfOk[i] && previousVs != gDzEntVs.end() && previousVs->second == vs)
                    deathPosition = radar_event::Point{tfs[i][9], tfs[i][11]};
                needDeathPosition = gDzCorpseTracker.observe(ptr, isDead, deathPosition, deathTick);
            }
            if (dz::heapPtr(vs) && (!isDead || needDeathPosition)) gDzEntVs[ptr] = vs;
        } else {
            const auto dit = gDzEntDead.find(ptr);
            if (dit == gDzEntDead.end()) continue;
            isDead = dit->second;
        }
        if (!isLocal && isDead) {
            ++dead;
            continue;
        }
        const auto pit = gDzEntPos.find(ptr);
        if (pit == gDzEntPos.end()) continue;
        if (isLocal) {
            out.me = pit->second;
            out.haveMe = true;
        } else {
            DzSnap::E ee;
            ee.kind = targets[i].kind;
            ee.ptr = ptr;
            ee.feet = pit->second;
            if (ee.kind == 1) {
                auto& id = gDzWebTrackIds[ptr];
                if (!id) id = ++gDzNextWebTrackId;
                ee.webTrackId = id;
            }
            if (const auto fIt = gDzEntFwd.find(ptr); fIt != gDzEntFwd.end()) ee.fwdX = fIt->second.first, ee.fwdZ = fIt->second.second;
            const auto vIt = gDzEntVel.find(ptr);
            if (vIt != gDzEntVel.end()) ee.vel = vIt->second;
            const auto tIt = gDzEntPosUs.find(ptr);
            ee.posUs = tIt != gDzEntPosUs.end() ? tIt->second : posNowUs;
            const auto rootRead = gDzEntReadUs.find(ptr);
            if (rootRead != gDzEntReadUs.end()) ee.rootUs = rootRead->second;
            if (wantSkel[i]) {
                ee.poseRequestedAt = schedUs;
                ee.poseRead = tfOk[i] ? PoseRead::ChainUnavailable : PoseRead::RootUnavailable;
            }
            const auto nIt = gDzEntName.find(ptr);
            if (ee.kind == 1) {
                // A character/model name is not a player's network identity.
            } else if (nIt != gDzEntName.end()) {
                ee.name = nIt->second;
            } else if (ee.kind != 2) {
                needNameIdx.push_back(out.ents.size());
                needNamePtr.push_back(ptr);
            }
            entOf[i] = out.ents.size();
            out.ents.push_back(std::move(ee));
        }
    }
    out.dead = dead;
    out.corpses = gDzCorpseTracker.snapshot();

    for (BoneRead& br : boneReads) {
        const uint64_t ptr = targets[br.ti].ptr;
        if (entOf[br.ti] == SIZE_MAX || !tfOk[br.ti]) continue;
        auto& entity = out.ents[entOf[br.ti]];
        const size_t check = br.req + br.count;
        if (!reqs[check].ok || !reqs[check+1].ok || !reqs[check+2].ok) continue;
        if (!br.source.matches(br.current)) {
            clearJointPose(ptr);
            gDzEntChain.erase(ptr);
            wantSkel[br.ti] = 0;
            entity.poseRead = PoseRead::SourceChanged;
            continue;
        }
        entity.poseRead = placeJoints(entity, tfs[br.ti].data(), br.local.data(), &reqs[br.req], br.count, posNowUs)
            ? PoseRead::Accepted : PoseRead::JointsRejected;
    }
    std::vector<BoneJob> boneJobs;
    for (size_t i = 0; i < targets.size(); ++i) {
        if (!wantSkel[i] || !tfOk[i] || entOf[i] == SIZE_MAX || gDzEntChain.count(targets[i].ptr)) continue;
        BoneJob& j = boneJobs.emplace_back();
        j.ent = targets[i].ptr;
        j.kind = targets[i].kind;
        j.entIdx = entOf[i];
        j.visualState = gDzEntVs.at(j.ent);
        std::memcpy(j.tf, tfs[i].data(), sizeof j.tf);
    }
    if (!boneJobs.empty()) {
        readBonesBatch(boneJobs, out);
    }
    if (wantBones) {
        for (DzSnap::E& e : out.ents) {
            if (e.hasBones) continue;
            const auto oit = gDzEntJointOfs.find(e.ptr);
            if (oit == gDzEntJointOfs.end()) continue;
            const float dx = e.feet.x - camPos.x, dy = e.feet.y - camPos.y, dz2 = e.feet.z - camPos.z;
            if (std::sqrt(dx * dx + dy * dy + dz2 * dz2) > boneRange) continue;
            for (int b = 0; b < DJ_Count; ++b)
                e.joints[b] = {e.feet.x + oit->second[b].x, e.feet.y + oit->second[b].y, e.feet.z + oit->second[b].z};
            for (size_t side = 0; side < e.overlayHips.size(); ++side)
                e.overlayHips[side] = dz::vadd(e.feet, oit->second[DJ_Count + side]);
            e.hasBones = true;
            const auto stamp = gDzEntJointUs.find(e.ptr);
            if (stamp != gDzEntJointUs.end()) e.jointsUs = stamp->second;
        }
    }

#ifndef HIRSCHGANGWARE_NO_DIAG
    if (gSettings.dzBoneIds) {
        double best = 1e30;
        size_t bi = SIZE_MAX;
        for (size_t i = 0; i < targets.size(); ++i) {
            if (targets[i].kind == 0 || targets[i].kind > 2) continue;
            const auto pit = gDzEntPos.find(targets[i].ptr);
            if (pit == gDzEntPos.end()) continue;
            const Vec3& p = pit->second;
            const double dx = p.x - camPos.x, dy = p.y - camPos.y, dz2 = p.z - camPos.z;
            const double d = dx * dx + dy * dy + dz2 * dz2;
            if (d < best) { best = d; bi = i; }
        }
        if (bi != SIZE_MAX) {
            const auto vit = gDzEntVs.find(targets[bi].ptr);
            if (vit != gDzEntVs.end() && dz::heapPtr(vit->second)) {
                readBonesWorld(targets[bi].ptr, targets[bi].kind, vit->second, out.dbgBones);
                out.dbgKind = targets[bi].kind;
                out.dbgEntity = targets[bi].ptr;
                if (tfOk[bi]) out.dbgTransform = tfs[bi];
            }
        }
    }
#endif

    constexpr size_t kPName = 80;
    auto cleanName = [](const uint8_t* raw, size_t cap) -> std::string {
        const char* t = reinterpret_cast<const char*>(raw);
        size_t n = 0;
        int letters = 0;
        while (n < cap && t[n]) {
            const unsigned char c = static_cast<unsigned char>(t[n]);
            if (c < 0x20 || c >= 0x7F) break;
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) ++letters;
            ++n;
        }
        return (n >= 2 && letters >= 2) ? std::string(t, n) : std::string();
    };
    if (!needNamePtr.empty()) {
        std::vector<uint64_t> cfg(needNamePtr.size(), 0), str(needNamePtr.size(), 0);
        reqs.clear();
        for (size_t k = 0; k < needNamePtr.size(); ++k)
            reqs.push_back({uintptr_t(needNamePtr[k] + dz::kItemCfg), &cfg[k], 8});
        gProc->readMany(reqs);
        reqs.clear();
        for (size_t k = 0; k < needNamePtr.size(); ++k)
            reqs.push_back({uintptr_t(dz::heapPtr(cfg[k]) ? cfg[k] + dz::kCfgName : 0), &str[k], 8});
        gProc->readMany(reqs);
        std::vector<uint8_t> nb(needNamePtr.size() * kPName, 0);
        reqs.clear();
        for (size_t k = 0; k < needNamePtr.size(); ++k)
            reqs.push_back({uintptr_t(dz::heapPtr(str[k]) ? str[k] + dz::kNameText : 0), &nb[k * kPName], kPName});
        gProc->readMany(reqs);
        for (size_t k = 0; k < needNamePtr.size(); ++k) {
            std::string nm = reqs[k].ok ? cleanName(&nb[k * kPName], kPName) : std::string();
            if (nm.rfind("SurvivorM_", 0) == 0 || nm.rfind("SurvivorF_", 0) == 0)
                nm = nm.substr(10);
            nm = dzPretty(out.ents[needNameIdx[k]].kind, nm);
            gDzEntName[needNamePtr[k]] = nm;
            out.ents[needNameIdx[k]].name = nm;
        }
    }

    std::unordered_map<uint64_t, std::string> resolvedNames;
    {
        std::vector<size_t> needId;
        for (size_t k = 0; k < out.ents.size(); ++k)
            if (out.ents[k].kind == 1) needId.push_back(k);
        std::unordered_map<uint64_t, uint32_t> currentIds;
        if (!needId.empty()) {
            std::vector<uint32_t> nid(needId.size(), 0);
            reqs.clear();
            for (size_t k = 0; k < needId.size(); ++k) reqs.push_back({uintptr_t(out.ents[needId[k]].ptr + dz::kEntNetId), &nid[k], 4});
            gProc->readMany(reqs);
            for (size_t k = 0; k < needId.size(); ++k)
                if (reqs[k].ok && nid[k]) currentIds[out.ents[needId[k]].ptr] = nid[k];
        }
        uint32_t myId = 0;
        if (local && gProc->read(uintptr_t(local + dz::kEntNetId), myId) && myId) currentIds[local] = myId;
        player_roster::EntityIds profileIds;
        if (gDzUseIdentityRoster) {
            // The patched entity field belongs to a different identifier.
            // Match the scoreboard with the five live-verified roster IDs.
            std::vector<uint64_t> players;
            players.reserve(needId.size() + (local != 0));
            for (const size_t i : needId) players.push_back(out.ents[i].ptr);
            if (local) players.push_back(local);
            std::vector<uint32_t> ids(players.size(), 0);
            reqs.clear();
            for (size_t i = 0; i < players.size(); ++i)
                reqs.push_back({uintptr_t(players[i] + dz::kRosterEntityIdNov30), &ids[i], sizeof ids[i]});
            gProc->readMany(reqs);
            for (size_t i = 0; i < players.size(); ++i)
                if (reqs[i].ok && ids[i]) profileIds.emplace(players[i], ids[i]);
        }
        const auto& rosterIds = gDzUseIdentityRoster ? profileIds : currentIds;
        if (now - gDzRosterTick >= dz::kRosterMs) {
            gDzRosterTick = now;
            const player_roster::ClientLocation profileSource{gDzUseIdentityRoster ? dz::kRosterClientNov30 : 0, 0};
            const std::array<player_roster::ClientLocation, 5> candidates{{profileSource,
                {dz::kNetClient, 0}, {dz::kNetClient, 8}, {gDzNcRva, 0}, {gDzNcRva, 8}
            }};
            const auto preferred = gDzRosterClient.rva ? gDzRosterClient : profileSource;
            auto selected = player_roster::findMatched(candidates, preferred, rosterIds,
                [&](player_roster::ClientLocation source) {
                    return player_roster::readWithClient(*gProc, [&](uint64_t& nc) {
                        return gProc->read(uintptr_t(base + source.rva), nc) && dz::heapPtr(nc) &&
                            (!source.member || (gProc->read(uintptr_t(nc + source.member), nc) && dz::heapPtr(nc)));
                    }, {dz::kNcRoster, dz::kIdNetId, dz::kIdName, dz::kNameText, player_roster::kMaxEntries}, dz::heapPtr);
                });
            gDzRosterClient = selected.matches ? selected.source : player_roster::ClientLocation{};
            gDzRoster = selected.matches ? std::move(selected.roster.names) : player_identity::Names{};
            auto names = std::make_shared<std::vector<std::string>>();
            for (const auto& entry : gDzRoster) names->push_back(entry.second);
            std::sort(names->begin(), names->end(), [](const std::string& a, const std::string& b) {
                return _stricmp(a.c_str(), b.c_str()) < 0;
            });
            if (!gDzOnline || *gDzOnline != *names) gDzOnline = std::move(names);
#ifndef HIRSCHGANGWARE_NO_DIAG
            static ULONGLONG lastStatusAt = 0;
            static const char* lastStatus = nullptr;
            const auto& result = selected.roster;
            if (result.status != lastStatus || now - lastStatusAt >= 10000) {
                const char* source = !gDzRosterClient.rva ? "none" :
                    gDzRosterClient.rva == profileSource.rva && gDzRosterClient.member == profileSource.member
                        ? "profile" : "network client";
                logLine("[names] %s; source=%s entries=%d stable=%u refs=%zu matches=%zu conflicts=%u",
                        result.status, source, result.count, result.stable, rosterIds.size(),
                        selected.matches, result.conflicts);
                lastStatus = result.status;
                lastStatusAt = now;
            }
#endif
        }
        resolvedNames = player_identity::resolve(gDzRoster, rosterIds);
        for (DzSnap::E& e : out.ents) {
            if (e.kind != 1) continue;
            const auto current = currentIds.find(e.ptr);
            if (current != currentIds.end()) {
                auto& previous = gDzWebTrackNetIds[e.ptr];
                if (previous && previous != current->second)
                    e.webTrackId = gDzWebTrackIds[e.ptr] = ++gDzNextWebTrackId;
                previous = current->second;
            }
            const auto named = resolvedNames.find(e.ptr);
            e.name = named == resolvedNames.end() ? std::string() : named->second;
        }
        gDzEntNetId = std::move(currentIds);
#ifndef HIRSCHGANGWARE_NO_DIAG
        static ULONGLONG lastRosterLog = 0;
        if (now - lastRosterLog >= 10000) {
            lastRosterLog = now;
            int survivors = 0, named = 0;
            std::string sample;
            for (const DzSnap::E& e : out.ents) {
                if (e.kind != 1) continue;
                ++survivors;
                if (e.name.empty()) continue;
                ++named;
                if (sample.size() < 160) sample += (sample.empty() ? "" : ", ") + e.name;
            }
            logLine("[log] roster: %zu players on the server; %d of %d survivors named: %s",
                    gDzRoster.size(), named, survivors,
                    sample.c_str());
        }
#endif
        const auto own = resolvedNames.find(local);
        if (own != resolvedNames.end()) gDzMeName = own->second;
    }

    if (now - gDzServerTick >= 5000) {
        gDzServerTick = now;
        constexpr size_t kSName = 96;
        uint64_t nc = 0, str = 0;
        uint8_t tb[kSName] = {};
        std::string best;
        if (gProc->read(uintptr_t(base + gDzNcRva), nc) && dz::heapPtr(nc) &&
            (!gDzNcPtrOff || (gProc->read(uintptr_t(nc + gDzNcPtrOff), nc) && dz::heapPtr(nc))) &&
            gProc->read(uintptr_t(nc + dz::kNcServerName), str) && dz::heapPtr(str) &&
            gProc->read(uintptr_t(str + dz::kNameText), tb, kSName - 1))
            best = cleanName(tb, kSName);
        std::lock_guard<std::mutex> lk(gDzServerMx);
        gDzServer = best;
    }

    if (gDzReadHealth.load(std::memory_order_relaxed)) {
        static uint64_t readAt = 0;
        static player_health::Snapshot feed;
        const bool poll = !readAt || now - readAt >= 500;
        if (poll) {
            readAt = now;
            std::ifstream file(exeDir() + "\\player-health.tsv", std::ios::binary);
            if (file) {
                std::string bytes(player_health::maxFeedBytes, '\0');
                file.read(bytes.data(), std::streamsize(bytes.size()));
                bytes.resize(size_t(file.gcount()));
                feed = player_health::parse(bytes);
            } else {
                feed = {};
            }
        }
        out.healthStatus = feed.at ? player_health::Status::StaleOrWrongSession : player_health::Status::Missing;
        const auto wallTime = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        std::string server;
        if (feed.at) {
            std::lock_guard<std::mutex> lk(gDzServerMx);
            server = gDzServer;
        }
        if (feed.current(uint64_t(wallTime), out.mapId, server)) {
            out.healthStatus = player_health::Status::NoMatch;
            for (auto& e : out.ents) {
                const auto peer = gDzEntNetId.find(e.ptr);
                if (e.kind == 1 && peer != gDzEntNetId.end())
                    e.health = feed.find(peer->second, e.feet.x, e.feet.z);
            }
            static uint32_t ownPeer = 0;
            static uint64_t peerWorld = 0, peerEntity = 0, peerReadAt = 0;
            if (local && out.haveMe) {
                if (world != peerWorld || local != peerEntity || now - peerReadAt >= 500) {
                    peerWorld = world;
                    peerEntity = local;
                    peerReadAt = now;
                    if (!gProc->read(uintptr_t(local + dz::kEntNetId), ownPeer)) ownPeer = 0;
                }
                out.meHealth = feed.find(ownPeer, out.me.x, out.me.z);
            }
            if (player_health::valid(out.meHealth) || std::any_of(out.ents.begin(), out.ents.end(),
                [](const DzSnap::E& player) { return player_health::valid(player.health); }))
                out.healthStatus = player_health::Status::Ready;
        }
    }

    if (gSettings.dzHeld || gDzReadWebHeld.load(std::memory_order_relaxed)) {
        if (now - gDzHeldTick >= dz::kHeldMs) {
            gDzHeldTick = now;
            std::vector<uint64_t> whoPtr;
            for (const DzSnap::E& e : out.ents)
                if (e.kind == 1) whoPtr.push_back(e.ptr);
            if (local) whoPtr.push_back(local);
            std::vector<uint64_t> item(whoPtr.size(), 0);
            reqs.clear();
            for (size_t k = 0; k < whoPtr.size(); ++k) reqs.push_back({uintptr_t(whoPtr[k] + dz::kHeldA), &item[k], 8});
            if (!reqs.empty()) gProc->readMany(reqs);
            reqs.clear();
            for (size_t k = 0; k < whoPtr.size(); ++k)
                reqs.push_back({uintptr_t(dz::heapPtr(item[k]) ? item[k] + dz::kHeldB : 0), &item[k], 8});
            if (!reqs.empty()) gProc->readMany(reqs);
            std::vector<uint64_t> unnamed;
            for (uint64_t it : item)
                if (dz::heapPtr(it) && !gDzItemName.count(it)) unnamed.push_back(it);
            if (!unnamed.empty()) {
                const auto names = dzTypeNames(unnamed);
                for (size_t k = 0; k < unnamed.size(); ++k) gDzItemName[unnamed[k]] = names[k];
            }
            if (gDzItemName.size() > 4096) gDzItemName.clear();
            gDzEntHeld.clear();
            for (size_t k = 0; k < whoPtr.size(); ++k) {
                std::string nm;
                if (dz::heapPtr(item[k])) {
                    const auto it = gDzItemName.find(item[k]);
                    nm = (it != gDzItemName.end() && !it->second.empty()) ? it->second : "?";
                }
                gDzEntHeld[whoPtr[k]] = nm;
            }
#ifndef HIRSCHGANGWARE_NO_DIAG
            static ULONGLONG lastHeldLog = 0;
            if (now - lastHeldLog >= 5000) {
                lastHeldLog = now;
                int holding = 0, noName = 0;
                std::string sample;
                for (size_t k = 0; k < whoPtr.size(); ++k) {
                    const std::string& nm = gDzEntHeld[whoPtr[k]];
                    if (nm.empty()) continue;
                    ++holding;
                    if (nm == "?") ++noName;
                    if (whoPtr[k] != local && sample.size() < 160) sample += (sample.empty() ? "" : ", ") + nm;
                }
                const std::string mine = local ? gDzEntHeld[local] : std::string();
                logLine("[log] held: you \"%s\"; %d of %zu holding something (%d unnamed): %s", mine.c_str(), holding, whoPtr.size(),
                        noName, sample.c_str());
            }
#endif
        }
        for (DzSnap::E& e : out.ents) {
            const auto h = gDzEntHeld.find(e.ptr);
            if (h != gDzEntHeld.end()) e.held = h->second;
        }
        if (local) {
            const auto h = gDzEntHeld.find(local);
            if (h != gDzEntHeld.end()) out.meHeld = h->second;
        }
    }

    if (now - gDzMeNameTick >= 1000) {
        gDzMeNameTick = now;
        uint64_t a = 0, b = 0, c = 0, slot = 0;
        if (gProc->read(uintptr_t(world + dz::kMeHub), a) && dz::heapPtr(a) &&
            gProc->read(uintptr_t(a + dz::kMeA), b) && dz::heapPtr(b) &&
            gProc->read(uintptr_t(b + dz::kMeB), c) && dz::heapPtr(c) &&
            gProc->read(uintptr_t(c + dz::kMeSlot), slot) && dz::heapPtr(slot)) {
            uint8_t mb[kPName] = {};
            if (gProc->read(uintptr_t(slot + dz::kNameText), mb, kPName)) {
                std::string nm = cleanName(mb, kPName);
                if (!nm.empty()) gDzMeName = nm;
            }
        }
#ifndef HIRSCHGANGWARE_NO_DIAG
        const int hop = !dz::heapPtr(a) ? 0 : !dz::heapPtr(b) ? 1 : !dz::heapPtr(c) ? 2 : !dz::heapPtr(slot) ? 3 : gDzMeName.empty() ? 4 : 5;
        static int lastHop = -1;
        static std::string lastName;
        if (hop != lastHop || (hop == 5 && gDzMeName != lastName)) {
            lastHop = hop;
            lastName = gDzMeName;
            if (hop == 5)
                logLine("[*] own name: \"%s\"", gDzMeName.c_str());
            else
                logLine("[!] own name chain stops at hop %d (World+0x%X=%llX ->+0x%X=%llX ->+0x%X=%llX ->+0x%X=%llX)", hop,
                        dz::kMeHub, (unsigned long long)a, dz::kMeA, (unsigned long long)b, dz::kMeB, (unsigned long long)c,
                        dz::kMeSlot, (unsigned long long)slot);
        }
#endif
    }
    const auto ownName = resolvedNames.find(local);
    out.meName = ownName != resolvedNames.end() ? ownName->second : std::string();
    out.online = gDzOnline;

    gDzWorldPub.store(world, std::memory_order_relaxed);
    if (gDzLootInterval.load(std::memory_order_relaxed)) {
        if (!gDzLootThread.joinable()) dzLootPass(world);
        std::lock_guard<std::mutex> lk(gDzLootMx);
        if (gDzLootWorld == world && now - std::min<uint64_t>(now, gDzLootEventAt) <= 3000) {
            out.loot = gDzLootList;
            out.lootSlots = gDzLootSlotsPub;
            out.events = gDzLootEvents;
            out.eventRevision = gDzLootEventRevision;
        }
    }
    stage = "ok";
}

constexpr uint32_t kLootStride = 0x18, kLootEntPtr = 0x8;

uint32_t dzLootLayout(const uint8_t* raw, size_t bytes) {
    size_t n = bytes / kLootStride, sane = 0, live = 0;
    for (size_t i = 0; i < n; ++i) {
        uint16_t f;
        uint64_t p;
        std::memcpy(&f, raw + i * kLootStride, 2);
        std::memcpy(&p, raw + i * kLootStride + kLootEntPtr, 8);
        if ((f == 0 || f == 1) && (p == 0 || dz::heapPtr(p))) ++sane;
        if (f == 1 && dz::heapPtr(p)) ++live;
    }
    if (n >= 4 && live > 0 && sane * 10 >= n * 9) return kLootStride;
    size_t pointers = 0;
    const size_t flat = bytes / 8;
    for (size_t i = 0; i < flat; ++i) {
        uint64_t p = 0;
        std::memcpy(&p, raw + i * 8, 8);
        pointers += dz::heapPtr(p);
    }
    return pointers * 2 > flat ? 8 : 0;
}

void dzLootPass(uint64_t world) {
    const ULONGLONG now = GetTickCount64();
    const auto eventRevision = gDzEventRevision.load(std::memory_order_relaxed);
    const bool readEvents = gDzReadEvents.load(std::memory_order_relaxed);
    const bool readStashLoot = gDzReadStashLoot.load(std::memory_order_relaxed);
    const bool readCoveredVehicles = gDzReadCoveredVehicles.load(std::memory_order_relaxed);
    const bool readHighValues = gDzReadHighValues.load(std::memory_order_relaxed);
    std::unordered_set<uint64_t> freshEventPositions;
    std::shared_ptr<const std::vector<radar_event::Marker>> events;
    thread_local radar_event::Tracker eventTracker;
    thread_local uint64_t lootWorld = 0;
    struct NearbyType {
        std::string name;
        std::optional<radar_event::Kind> event;
        int category;
        uint64_t retryAt;
    };
    thread_local std::unordered_map<uint64_t, NearbyType> nearbyTypes;
    const bool worldChanged = world != lootWorld;
    if (worldChanged) {
        lootWorld = world;
        nearbyTypes.clear();
        gDzLootVs.clear();
        gDzLootPos.clear();
        gDzLootName.clear();
        gDzLootCat.clear();
    }
    std::vector<DzLootItem> list;
    size_t lootSlots = 0;
    {
        const bool lootSweep = now - gDzLootSweepTick >= 10000;
        if (lootSweep) gDzLootSweepTick = now;
        static uint32_t stride = 0;
        if (lootSweep || worldChanged) stride = 0;
        uint64_t hdr[3] = {};
        std::vector<Process::ReadReq> lreq = {{uintptr_t(world + dz::kLoot), hdr, 24}};
        gProc->readMany(lreq);
        const uint64_t lbuf = hdr[0], alloc = hdr[1] & 0xFFFFFFFF, lvalid = hdr[2] & 0xFFFFFFFF;
#ifndef HIRSCHGANGWARE_NO_DIAG
        {
            static uint64_t lastHdr[3] = {};
            if (lreq[0].ok && std::memcmp(lastHdr, hdr, sizeof hdr) != 0) {
                std::memcpy(lastHdr, hdr, sizeof hdr);
                logLine("[loot] table header: buf %llX  +8 %08X %08X  +0x10 %08X %08X", (unsigned long long)hdr[0], unsigned(hdr[1]),
                        unsigned(hdr[1] >> 32), unsigned(hdr[2]), unsigned(hdr[2] >> 32));
            }
        }
#endif
        bool slotsOk = lreq[0].ok && !alloc && !lvalid;
        std::vector<uint64_t> lslots;
        if (lreq[0].ok && dz::heapPtr(lbuf) && alloc && alloc <= dz::kMaxLoot) {
            if (stride == 0) {
                constexpr size_t probeSize = 32 * kLootStride;
                const size_t bytes = size_t(alloc) * 8;
                const size_t span = std::min(probeSize, bytes);
                const size_t tail = (bytes - span) / kLootStride * kLootStride;
                const size_t offsets[] = {0, tail / 2 / kLootStride * kLootStride, tail};
                std::array<std::array<uint8_t, probeSize>, 3> probe{};
                lreq.clear();
                for (size_t i = 0; i < probe.size(); ++i)
                    lreq.push_back({uintptr_t(lbuf + offsets[i]), probe[i].data(), span});
                gProc->readMany(lreq);
                for (size_t i = 0; i < probe.size(); ++i) {
                    if (!lreq[i].ok) continue;
                    const auto layout = dzLootLayout(probe[i].data(), span);
                    if (layout == kLootStride) { stride = layout; break; }
                    if (layout == 8) stride = layout;
                }
#ifndef HIRSCHGANGWARE_NO_DIAG
                if (stride) {
                    static uint32_t logged = 0;
                    if (stride != logged)
                        logLine("[loot] item table: %s entries, alloc %llu, valid %llu",
                                stride == kLootStride ? "flagged 0x18" : "flat 8-byte", (unsigned long long)alloc,
                                (unsigned long long)lvalid);
                    logged = stride;
                }
#endif
            }
            if (stride) {
                constexpr size_t rowsPerRead = 64;
                const uint64_t count = hdr[1] >> 32;
                const size_t rows = stride == 8 && count && count <= alloc ? size_t(count) : size_t(alloc);
                std::vector<uint8_t> raw(rows * stride, 0);
                lreq.clear();
                for (size_t row = 0; row < rows; row += rowsPerRead)
                    lreq.push_back({uintptr_t(lbuf + row * stride), raw.data() + row * stride,
                                    std::min(rowsPerRead, rows - row) * stride});
                gProc->readMany(lreq);
                slotsOk = std::all_of(lreq.begin(), lreq.end(), [](const auto& part) { return part.ok; });
                lslots.reserve(lvalid && lvalid <= rows ? lvalid : rows);
                for (size_t i = 0; i < rows; ++i) {
                    if (!lreq[i / rowsPerRead].ok) continue;
                    const auto row = raw.data() + i * stride;
                    uint64_t ptr = 0;
                    if (stride == kLootStride) {
                        uint16_t f;
                        std::memcpy(&f, row, sizeof f);
                        if (f != 1) continue;
                        std::memcpy(&ptr, row + kLootEntPtr, sizeof ptr);
                    } else std::memcpy(&ptr, row, sizeof ptr);
                    if (dz::heapPtr(ptr)) lslots.push_back(ptr);
                }
            }
        }
#ifndef HIRSCHGANGWARE_NO_DIAG
        if (slotsOk) {
            static std::unordered_set<uint64_t> prevSlots;
            std::unordered_set<uint64_t> cur;
            for (uint64_t s : lslots) if (dz::heapPtr(s)) cur.insert(s);
            size_t added = 0, removed = 0;
            for (uint64_t s : cur) added += !prevSlots.count(s);
            for (uint64_t s : prevSlots) removed += !cur.count(s);
            if ((added || removed) && !prevSlots.empty())
                logLine("[loot] list: +%zu -%zu (now %zu of %zu slots)", added, removed, cur.size(), lslots.size());
            prevSlots.swap(cur);
        }
#endif
        if (!lslots.empty()) {
            const uint64_t ln = lslots.size();
            lootSlots = ln;
            if (lootSweep && slotsOk) {
                const std::unordered_set<uint64_t> live(lslots.begin(), lslots.end());
                const auto prune = [&live](auto& m) {
                    for (auto it = m.begin(); it != m.end();) it = live.count(it->first) ? std::next(it) : m.erase(it);
                };
                prune(gDzLootVs);
                prune(gDzLootPos);
                prune(gDzLootName);
                prune(gDzLootCat);
            }

            std::vector<uint64_t> needVs;
            for (uint64_t s : lslots)
                if (dz::heapPtr(s) && gDzLootVs.find(s) == gDzLootVs.end()) needVs.push_back(s);
            const size_t nNew = needVs.size();
            static size_t lootCheckAt = 0;
            static ULONGLONG lootCheckTick = 0;
            if (now - lootCheckTick >= 250) {
                lootCheckTick = now;
                for (size_t n = 0; n < 64 && n < ln; ++n) {
                    const uint64_t s = lslots[(lootCheckAt + n) % ln];
                    if (gDzLootVs.count(s)) needVs.push_back(s);
                }
                lootCheckAt = (lootCheckAt + 64) % ln;
            }
            if (!needVs.empty()) {
                std::vector<uint64_t> vs(needVs.size(), 0);
                lreq.clear();
                for (size_t i = 0; i < needVs.size(); ++i) lreq.push_back({uintptr_t(needVs[i] + dz::kVisualState), &vs[i], 8});
                gProc->readMany(lreq);
                for (size_t i = 0; i < needVs.size(); ++i) {
                    if (!lreq[i].ok || !dz::heapPtr(vs[i])) continue;
                    if (i >= nNew && gDzLootVs[needVs[i]] != vs[i]) {
                        gDzLootPos.erase(needVs[i]);
                        gDzLootName.erase(needVs[i]);
                        gDzLootCat.erase(needVs[i]);
                    }
                    gDzLootVs[needVs[i]] = vs[i];
                }
            }
            std::vector<uint64_t> needPos;
            size_t eventPositions = 0, stashPositions = 0;
            for (uint64_t s : lslots) {
                const auto v = gDzLootVs.find(s);
                if (v == gDzLootVs.end()) continue;
                if (gDzLootPos.find(s) == gDzLootPos.end()) {
                    needPos.push_back(s);
                    continue;
                }
                if ((readStashLoot || readCoveredVehicles || readHighValues) && stashPositions < webmap::kStashLootLimit) {
                    const auto cat = gDzLootCat.find(s);
                    if (cat != gDzLootCat.end() && ((readStashLoot && loot::shown(loot::kStashLoot, cat->second)) ||
                        (readCoveredVehicles && cat->second == loot::CoveredVehicle) ||
                        (readHighValues && cat->second == loot::HighValue))) {
                        needPos.push_back(s);
                        ++stashPositions;
                        continue;
                    }
                }
                if (readEvents && eventPositions < radar_event::kMaxMarkers) {
                    const auto name = gDzLootName.find(s);
                    if (name != gDzLootName.end() && radar_event::knownType(name->second)) {
                        needPos.push_back(s);
                        ++eventPositions;
                    }
                }
            }
            if (!needPos.empty()) {
                std::vector<Vec3> pv(needPos.size());
                lreq.clear();
                for (size_t i = 0; i < needPos.size(); ++i) lreq.push_back({uintptr_t(gDzLootVs[needPos[i]] + dz::kVsPos), &pv[i], 12});
                gProc->readMany(lreq);
                for (size_t i = 0; i < needPos.size(); ++i) {
                    if (!lreq[i].ok || !std::isfinite(pv[i].x) || !std::isfinite(pv[i].z)) continue;
                    gDzLootPos[needPos[i]] = pv[i];
                    if (readEvents) freshEventPositions.insert(needPos[i]);
                }
            }
            std::vector<uint64_t> needName;
            for (uint64_t s : lslots)
                if (dz::heapPtr(s) && gDzLootName.find(s) == gDzLootName.end()) needName.push_back(s);
            if (needName.size() > kLootNamesPerPass) needName.resize(kLootNamesPerPass);
            if (!needName.empty()) {
                std::vector<uint64_t> cfg(needName.size(), 0), str(needName.size(), 0), ivt(needName.size(), 0);
                lreq.clear();
                for (size_t i = 0; i < needName.size(); ++i)
                    lreq.push_back({uintptr_t(needName[i] + dz::kItemCfg), &cfg[i], 8});
                for (size_t i = 0; i < needName.size(); ++i)
                    lreq.push_back({uintptr_t(needName[i]), &ivt[i], 8});
                gProc->readMany(lreq);
                lreq.clear();
                for (size_t i = 0; i < needName.size(); ++i)
                    lreq.push_back({uintptr_t(dz::heapPtr(cfg[i]) ? cfg[i] + dz::kCfgName : 0), &str[i], 8});
                gProc->readMany(lreq);
                constexpr size_t kNameBytes = 96;
                std::vector<uint8_t> nb(needName.size() * kNameBytes, 0);
                lreq.clear();
                for (size_t i = 0; i < needName.size(); ++i)
                    lreq.push_back({uintptr_t(dz::heapPtr(str[i]) ? str[i] + dz::kNameText : 0), &nb[i * kNameBytes], kNameBytes});
                gProc->readMany(lreq);
                for (size_t i = 0; i < needName.size(); ++i) {
                    const char* t = reinterpret_cast<const char*>(&nb[i * kNameBytes]);
                    size_t n = 0;
                    while (n < kNameBytes && t[n]) {
                        const unsigned char c = static_cast<unsigned char>(t[n]);
                        if (c < 0x20 || c >= 0x7F) break;
                        ++n;
                    }
                    bool ident = lreq[i].ok && n >= 3;
                    for (size_t k = 0; ident && k < n; ++k) {
                        const unsigned char c = static_cast<unsigned char>(t[k]);
                        const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
                        const bool digit = c >= '0' && c <= '9';
                        if (!alpha && !digit) ident = false;
                    }
                    if (ident) {
                        const unsigned char c0 = static_cast<unsigned char>(t[0]);
                        ident = (c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z');
                    }
                    gDzLootName[needName[i]] = ident ? std::string(t, n) : std::string();
                    const auto vc = gDzLootVts.find(ivt[i]);
                    gDzLootCat[needName[i]] = dzLootCategory(vc == gDzLootVts.end() ? LC_Other : vc->second, gDzLootName[needName[i]]);
                }
            }
            for (uint64_t s : lslots) {
                const auto p = gDzLootPos.find(s);
                if (p == gDzLootPos.end()) continue;
                DzLootItem li;
                li.pos = p->second;
                const auto nm = gDzLootName.find(s);
                if (nm != gDzLootName.end()) li.name = nm->second;
                const auto ct = gDzLootCat.find(s);
                if (ct != gDzLootCat.end()) li.cat = ct->second;
                list.push_back(std::move(li));
            }
        }
        if (readEvents || readStashLoot || readCoveredVehicles || readHighValues) {
            std::optional<radar_event::Point> observer;
            if (readEvents) {
                std::lock_guard<std::mutex> lock(gDzSnapMx);
                if (gDzSnap.world == world && gDzSnap.haveMe && gDzSnap.tUs &&
                    qpcUs() - gDzSnap.tUs <= 1500000) {
                    const radar_event::Point p{gDzSnap.me.x, gDzSnap.me.z};
                    if (radar_event::valid(p)) observer = p;
                }
            }
            std::vector<radar_event::Object> observations;
            if (readEvents && slotsOk) {
                observations.reserve(lslots.size());
                for (const auto ptr : lslots) {
                    if (!dz::heapPtr(ptr)) continue;
                    radar_event::Object object{ptr, {}, {}};
                    const auto pos = gDzLootPos.find(ptr);
                    if (pos != gDzLootPos.end()) object.pos = radar_event::Point{pos->second.x, pos->second.z};
                    const auto name = gDzLootName.find(ptr);
                    if (name != gDzLootName.end()) object.event = radar_event::knownType(name->second);
                    if (object.event && !freshEventPositions.count(ptr)) object.pos.reset();
                    observations.push_back(object);
                }
            }
            // A wreck or container can be in the near/far tables instead of the loot table.
            std::vector<uint64_t> nearby;
            {
                std::lock_guard<std::mutex> lock(gDzLootMx);
                if (gDzEventSlotsWorld == world && GetTickCount64() - gDzEventSlotsAt <= 1500)
                    nearby = gDzEventSlots;
            }
            const std::unordered_set<uint64_t> live(nearby.begin(), nearby.end());
            for (auto it = nearbyTypes.begin(); it != nearbyTypes.end();)
                it = live.count(it->first) ? std::next(it) : nearbyTypes.erase(it);
            std::vector<uint64_t> unknown;
            for (uint64_t ptr : nearby) {
                const auto type = nearbyTypes.find(ptr);
                const bool due = type == nearbyTypes.end() || (type->second.retryAt && now >= type->second.retryAt);
                if (due && std::find(unknown.begin(), unknown.end(), ptr) == unknown.end())
                    unknown.push_back(ptr);
                if (unknown.size() == 24) break;
            }
            if (!unknown.empty()) {
                const auto names = dzTypeNames(unknown);
                for (size_t i = 0; i < names.size(); ++i) {
                    const auto& name = names[i];
                    nearbyTypes.insert_or_assign(unknown[i], NearbyType{
                        name, radar_event::knownType(name), loot::classify(LC_Other, name), name.empty() ? now + 3000 : 0});
                }
            }
            struct NearbyRead { uint64_t ptr; bool mapLoot; };
            std::vector<NearbyRead> confirmed;
            for (uint64_t ptr : nearby) {
                const auto type = nearbyTypes.find(ptr);
                if (type == nearbyTypes.end()) continue;
                const bool event = readEvents && type->second.event.has_value();
                const bool mapType = loot::mapSourceCategory(type->second.category,
                    readStashLoot, readCoveredVehicles, readHighValues);
                const bool mapLoot = mapType &&
                    (!gDzLootPos.count(ptr) || std::find(lslots.begin(), lslots.end(), ptr) == lslots.end());
                if ((event || mapLoot) && std::none_of(confirmed.begin(), confirmed.end(),
                        [ptr](const NearbyRead& entry) { return entry.ptr == ptr; })) confirmed.push_back({ptr, mapLoot});
                if (confirmed.size() == webmap::kStashLootLimit) break;
            }
            if (!confirmed.empty()) {
                std::vector<uint64_t> visual(confirmed.size());
                lreq.clear();
                for (size_t i = 0; i < confirmed.size(); ++i)
                    lreq.push_back({uintptr_t(confirmed[i].ptr + dz::kVisualState), &visual[i], 8});
                gProc->readMany(lreq);
                std::vector<Vec3> positions(confirmed.size());
                lreq.clear();
                for (size_t i = 0; i < confirmed.size(); ++i)
                    lreq.push_back({uintptr_t(dz::heapPtr(visual[i]) ? visual[i] + dz::kVsPos : 0), &positions[i], 12});
                gProc->readMany(lreq);
                for (size_t i = 0; i < confirmed.size(); ++i) {
                    const radar_event::Point point{positions[i].x, positions[i].z};
                    if (!lreq[i].ok || !radar_event::valid(point)) continue;
                    const auto [ptr, mapLoot] = confirmed[i];
                    const auto& type = nearbyTypes.at(ptr);
                    if (readEvents && type.event) observations.push_back({ptr, point, type.event});
                    if (mapLoot) list.push_back({positions[i], type.name, type.category, true});
                }
            }
            if (readEvents) events = std::make_shared<const std::vector<radar_event::Marker>>(
                eventTracker.update(world, eventRevision, now, observations, observer, slotsOk));
        }
    }
    auto pub = std::make_shared<const std::vector<DzLootItem>>(std::move(list));
    std::lock_guard<std::mutex> lk(gDzLootMx);
    gDzLootList = std::move(pub);
    gDzLootEvents = std::move(events);
    gDzLootWorld = world;
    gDzLootEventRevision = eventRevision;
    gDzLootEventAt = now;
    gDzLootSlotsPub = lootSlots;
}

enum class DzCameraRead { Ok, Missing, Changed, InvalidPose };
DzCameraRead readDzCamera(uint64_t world, uint64_t camera, dz::Cam& c, uint64_t& active,
                         std::vector<Process::ReadReq>& reqs) {
    active = 0;
    if (!world || !dz::heapPtr(camera)) return DzCameraRead::Missing;
    uint8_t bytes[dayz_camera::kBytes];
    reqs = {{uintptr_t(world + dz::kCamera), &active, sizeof active},
            {uintptr_t(camera), bytes, sizeof bytes}};
    gProc->readMany(reqs);
    if (!reqs[0].ok) return DzCameraRead::Missing;
    if (!dayz_camera::matchesSource(world, world, camera, active)) return DzCameraRead::Changed;
    if (!reqs[1].ok) return DzCameraRead::Missing;
    return dayz_camera::decodePoseAndLens(bytes, sizeof bytes, c) ? DzCameraRead::Ok : DzCameraRead::InvalidPose;
}

dz::Cam advanceCam(const dz::Cam& c, const Vec3& omega, const Vec3& vel, float L) {
    dz::Cam view = c;
    float ang = dz::vlen(omega) * L;
    if (ang > 0.25f) ang = 0.25f;
    if (ang > 1e-5f) {
        const Vec3 ax = dz::vscale(omega, 1.f / dz::vlen(omega));
        view.right = dz::rodrigues(c.right, ax, ang);
        view.up = dz::rodrigues(c.up, ax, ang);
        view.fwd = dz::rodrigues(c.fwd, ax, ang);
    }
    view.pos = dz::vadd(c.pos, dz::vscale(vel, L));
    return view;
}

Vec3 camOmega(const dz::Cam& a, const dz::Cam& b, float dt) {
    const Vec3 wv = dz::vadd(dz::vadd(dz::vcross(a.right, b.right), dz::vcross(a.up, b.up)), dz::vcross(a.fwd, b.fwd));
    return dz::vscale(wv, 0.5f / dt);
}

constexpr int kDzCamMinHz = 150, kDzCamMaxHz = 500;
std::thread gDzCamThread;

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

void dzCamLoop() {
    markUrgentReadThread();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(nullptr, TRUE, nullptr);
    uint64_t period = 1000000 / kDzCamMaxHz;
    double gameIntervalUs = 0;
    dz::Cam prev{};
    uint64_t prevChangeUs = 0, sourceWorld = 0, camera = 0, farSinceUs = 0;
    std::vector<Process::ReadReq> reqs;
    Vec3 omega{}, vel{};
    uint64_t next = qpcUs();
    while (gDzReadRun.load(std::memory_order_relaxed)) {
        uint64_t world = 0, hint = 0;
        Vec3 me{};
        {
            std::lock_guard<std::mutex> lk(gDzSnapMx);
            world = gDzSnap.world;
            hint = gDzSnap.cam;
            me = gDzSnap.me;
        }
        const bool newWorld = world != sourceWorld;
        if (newWorld) { sourceWorld = world; camera = hint; farSinceUs = 0; }
        if (!camera) camera = hint;
        const uint64_t t0 = qpcUs();
        dz::Cam c{};
        uint64_t active = 0;
        const auto result = readDzCamera(world, camera, c, active, reqs);
        const uint64_t t1 = qpcUs();
        bool ok = result == DzCameraRead::Ok;
        const bool reset = newWorld || result == DzCameraRead::Changed || result == DzCameraRead::InvalidPose;
        if (result == DzCameraRead::Changed) { camera = dz::heapPtr(active) ? active : 0; farSinceUs = 0; }
        if (reset) {
            prevChangeUs = 0;
            omega = vel = Vec3{};
            std::lock_guard<std::mutex> lk(gDzCamMx);
            if (!newWorld && result == DzCameraRead::InvalidPose &&
                gDzCamShare.world == world && gDzCamShare.source == camera) {
                gDzCamShare.tUs = 0;
            } else {
                gDzCamShare = DzCamShare{};
            }
        }
        if (ok && (me.x != 0 || me.z != 0)) {
            const float dx = c.pos.x - me.x, dy = c.pos.y - me.y, dz2 = c.pos.z - me.z;
            if (dx * dx + dy * dy + dz2 * dz2 > 30.f * 30.f) {
                if (!farSinceUs) farSinceUs = t1;
                if (t1 - farSinceUs < 1000000) ok = false;
            } else {
                farSinceUs = 0;
            }
        }
        tel::time(tel::T_CAM, t1 - t0);
#ifndef HIRSCHGANGWARE_NO_DIAG
        gDzCamMs = gDzCamMs.load() * 0.98 + double(t1 - t0) / 1000.0 * 0.02;
#endif
#ifndef HIRSCHGANGWARE_NO_DIAG
        if (world) {
            static uint64_t start = 0;
            static unsigned samples = 0, misses = 0, invalid = 0, swaps = 0, changes = 0;
            static float xmin = INFINITY, xmax = 0, ymin = INFINITY, ymax = 0;
            const bool lensOk = ok && dayz_camera::validLens(c);
            swaps += result == DzCameraRead::Changed;
            misses += !ok;
            invalid += result == DzCameraRead::InvalidPose || (ok && !lensOk);
            if (lensOk) {
                ++samples;
                changes += prevChangeUs && !dayz_camera::sameLens(prev, c);
                xmin = std::min(xmin, c.px); xmax = std::max(xmax, c.px);
                ymin = std::min(ymin, c.py); ymax = std::max(ymax, c.py);
            }
            if (!start) start = t1;
            if (t1 - start >= 1000000) {
                logLine("[cam] qpc=%llu samples=%u misses=%u invalid=%u swaps=%u lens changes=%u tanX=%.6f..%.6f tanY=%.6f..%.6f",
                        (unsigned long long)t1, samples, misses, invalid, swaps, changes,
                        samples ? xmin : 0.f, xmax, samples ? ymin : 0.f, ymax);
                start = t1;
                samples = misses = invalid = swaps = changes = 0;
                xmin = ymin = INFINITY;
                xmax = ymax = 0;
            }
        }
#endif
        if (ok) {
            if (!prevChangeUs || !dayz_camera::sameLens(prev, c) || !dayz_camera::samePose(prev, c)) {
                const double dt = prevChangeUs ? double(t1 - prevChangeUs) / 1e6 : 0.0;
                if (dayz_camera::canPredict(prev, c, prevChangeUs != 0, dt)) {
                    omega = dz::vlerp(omega, camOmega(prev, c, float(dt)), 0.5f);
                    vel = dz::vlerp(vel, dz::vscale(dz::vsub(c.pos, prev.pos), 1.f / float(dt)), 0.5f);
                    if (dt < 0.05) {
                        gameIntervalUs = gameIntervalUs > 0 ? gameIntervalUs * 0.95 + dt * 1e6 * 0.05 : dt * 1e6;
                        period = std::clamp(uint64_t(gameIntervalUs / 2), uint64_t(1000000 / kDzCamMaxHz), uint64_t(1000000 / kDzCamMinHz));
                    }
                } else {
                    omega = vel = Vec3{};
                }
                prev = c;
                prevChangeUs = t1;
            } else if (t1 - prevChangeUs > 50000) {
                omega = vel = Vec3{};
            }
            std::lock_guard<std::mutex> lk(gDzCamMx);
            gDzCamShare = DzCamShare{c, world, t0, prevChangeUs, omega, vel, active};
        }
        next += period;
        const uint64_t now = qpcUs();
        if (next < now) next = now;
        if (timer) {
            LARGE_INTEGER due;
            due.QuadPart = -LONGLONG(next - now) * 10;
            if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, 100);
            else Sleep(1);
        } else {
            Sleep(1);
        }
    }
    if (timer) CloseHandle(timer);
}

dz::Cam dzViewCam(const DzCamShare& s, uint64_t nowUs) {
    if (gSettings.predictMs <= 0) return s.c;
    const double age = nowUs > s.tChangeUs ? std::min(double(nowUs - s.tChangeUs) / 1e6, 0.05) : 0.0;
    return advanceCam(s.c, s.omega, s.vel, float(gSettings.predictMs / 1000.0 + age));
}

dz::Cam predictCam(const dz::Cam& c) {
    dz::Cam view = c;
    if (gSettings.predictMs <= 0) return view;
    static bool havePrev = false;
    static dz::Cam prev;
    static LARGE_INTEGER prevQpc{}, qpf{};
    if (!qpf.QuadPart) QueryPerformanceFrequency(&qpf);
    LARGE_INTEGER nowQpc;
    QueryPerformanceCounter(&nowQpc);
    if (havePrev) {
        const double dt = double(nowQpc.QuadPart - prevQpc.QuadPart) / double(qpf.QuadPart);
        if (dayz_camera::canPredict(prev, c, true, dt)) {
            gDzOmega = dz::vlerp(gDzOmega, camOmega(prev, c, float(dt)), 0.5f);
            gDzVel = dz::vlerp(gDzVel, dz::vscale(dz::vsub(c.pos, prev.pos), 1.f / float(dt)), 0.5f);
            view = advanceCam(c, gDzOmega, gDzVel, gSettings.predictMs / 1000.f);
        } else {
            gDzOmega = gDzVel = Vec3{};
        }
    }
    prev = c;
    prevQpc = nowQpc;
    havePrev = true;
    return view;
}

void projectDzTrigger(const DzSnap& snap, const dz::Cam& camera, const Vec3& me, uint64_t nowUs) {
    gDzTriggerRegions.clear();
    trigger::live().head = {};
    const auto& config = trigger::cfg();
    if (!config.enabled && !config.moduleOpen && !config.showRegions) return;
    const float range = float(config.maxDistM > 0 ? std::min(gSettings.dzRange, config.maxDistM) : gSettings.dzRange);
    const trigger_geometry::Viewport viewport{float(gView.left), float(gView.top), float(gView.right), float(gView.bottom)};
    const float width = viewport.right - viewport.left, height = viewport.bottom - viewport.top;
    const float cx = crosshair::center(gView.left, gView.right), cy = crosshair::center(gView.top, gView.bottom);
    for (const auto& entity : snap.ents) {
        const uint64_t poseAt = std::min(entity.jointsUs, entity.rootUs);
        if (!entity.hasBones || !dayz_camera::finite(entity.feet) || !dayz_camera::fresh(poseAt, nowUs, trigger_geometry::kPoseMaxAgeUs))
            continue;
        if (entity.kind == 2 && (config.playersOnly || !gSettings.dzInfected)) continue;
        if (entity.kind > 2 && (entity.kind != 3 || config.playersOnly || !config.animals)) continue;
        const float distance = trigger_geometry::length(entity.feet, me);
        if (!std::isfinite(distance) || distance > range) continue;
        trigger::Cand candidate;
        candidate.dist = distance;
        candidate.kind = entity.kind;
        candidate.isFriend = friends::contains(entity.name);
        candidate.id = entity.ptr;
        candidate.poseAt = poseAt;
        if (entity.kind == 3) {
            for (int joint = 0; joint < DJ_Count; ++joint) {
                if (!dayz_camera::finite(entity.joints[joint]) ||
                    !dayz_camera::toScreen(camera, entity.joints[joint], width, height, candidate.x, candidate.y)) continue;
                candidate.x += viewport.left;
                candidate.y += viewport.top;
                candidate.bone = joint;
                gDzTriggerRegions.push_back(candidate);
            }
            continue;
        }
        std::array<Vec3, DJ_Count> joints;
        std::copy_n(entity.joints, DJ_Count, joints.begin());
        trigger_geometry::appendBody(camera, viewport, joints, poseAt, nowUs, candidate, gDzTriggerRegions, config.hitMask);
        if (entity.kind != 1) continue;
        const auto shape = trigger_geometry::headShape(joints);
        float x = 0, y = 0;
        if (!dayz_camera::finite(entity.joints[DJ_Head]) ||
            !dayz_camera::toScreen(camera, entity.joints[DJ_Head], width, height, x, y)) continue;
        const float offset = std::hypot(x + viewport.left - cx, y + viewport.top - cy);
        auto& probe = trigger::live().head;
        if (offset >= probe.offsetPx) continue;
        const auto disc = trigger_geometry::projectDisc(camera, viewport, shape.center, shape.radius);
        probe = {candidate.isFriend ? "friend excluded" : !(config.hitMask & trigger::H_Head) ? "head disabled" : shape.reason,
                 distance, shape.gap, float(nowUs - poseAt) / 1000.f, std::min(disc.rx, disc.ry), offset, candidate.isFriend};
    }
    trigger::removeFriends(gDzTriggerRegions);
}

struct DrawCounts {
    size_t invalidPosition = 0, outOfRange = 0, offscreen = 0, projectedMarkers = 0, rejectedLegPoints = 0;
};

bool hasProjectedSkeleton(const Skeleton& s) {
    const bool upperLeg = (s.ok[DJ_Pelvis] || s.ok[DJ_Spine]) && (s.ok[DJ_LHip] || s.ok[DJ_RHip]);
    return upperLeg || std::any_of(std::begin(dz::kDzSkelBones), std::end(dz::kDzSkelBones),
        [&](const auto& bone) { return s.ok[bone.first] && s.ok[bone.second]; });
}

DrawCounts projectDz(const DzSnap& snap, const dz::Cam& view, const Vec3& me) {
    gBoxes.clear();
    DrawCounts counts;
    const float range = float(gSettings.dzRange);
    const float w = float(gView.right - gView.left), h = float(gView.bottom - gView.top);
    const uint64_t nowUs = qpcUs();
    const auto& triggerConfig = trigger::cfg();
    const auto& profile = triggerConfig.leadProfile;
    const bool preview = triggerConfig.leadPreview && trigger::live().keyHeld &&
        !clutch::runtime().active && profile.valid();
    if (!preview || gDzLeadWorld != snap.world) gDzLeadTarget = 0;
    gDzLeadWorld = snap.world;
    gDzLeadMarker.reset();
    float bestPreviewOffset = gDzLeadTarget ? std::hypot(w, h) : 0.18f * std::min(w, h);
    for (const DzSnap::E& ent : snap.ents) {
        if (ent.kind == 2 && !gSettings.dzInfected) continue;
        Vec3 feet = ent.feet;
        Vec3 lead{0, 0, 0};
        if (ent.posUs) {
            const float age = overlay_motion::leadSeconds(ent.posUs, nowUs);
            lead = {float(ent.vel.x * age), float(ent.vel.y * age), float(ent.vel.z * age)};
            feet.x += lead.x;
            feet.y += lead.y;
            feet.z += lead.z;
        }
        if (!dayz_camera::finite(feet) || std::fabs(feet.x) > 50000 || std::fabs(feet.z) > 50000) {
            ++counts.invalidPosition;
            continue;
        }
        const float dx = feet.x - me.x, dy = feet.y - me.y, dzz = feet.z - me.z;
        const float dist = std::sqrt(dx * dx + dy * dy + dzz * dzz);
        if (dist > range) { ++counts.outOfRange; continue; }
        const float height = ent.kind == 3 ? 1.0f : ent.kind == 4 ? 2.0f : dz::kHeight;
        const float aspect = ent.kind == 3 ? 1.3f : ent.kind == 4 ? 2.2f : 0.45f;
        const Vec3 top{feet.x, feet.y + height, feet.z};
        float tx = 0, ty = 0, fx = 0, fy = 0;
        const bool headProjected = dz::toScreen(view, top, w, h, tx, ty);
        const bool feetProjected = dz::toScreen(view, feet, w, h, fx, fy);
        Ent e{};
        e.pos = top;
        e.feet = feet;
        static const char* const kDefault[] = {"", "survivor", "zombie", "animal", "vehicle"};
        e.name = !ent.name.empty() ? ent.name : kDefault[std::clamp(ent.kind, 0, 4)];
        Box b{0, 0, 0, 0, e, dist, ent.held, !friends::contains(e.name), Skeleton{}};
        b.kind = ent.kind;
        b.health = ent.health;
        b.id = ent.ptr;
        b.trackId = ent.webTrackId;
        overlay_skeleton::Bounds body;
        if (ent.hasBones) {
            if (preview && ent.kind == 1 && b.enemy && (!gDzLeadTarget || gDzLeadTarget == ent.ptr) &&
                dayz_camera::fresh(std::min(ent.jointsUs, ent.rootUs), nowUs, trigger_geometry::kPoseMaxAgeUs)) {
                const auto& spine = ent.joints[DJ_Spine];
                const Vec3 chest{spine.x + lead.x, spine.y + lead.y, spine.z + lead.z};
                float x = 0, y = 0;
                if (dz::toScreen(view, chest, w, h, x, y) && x >= 0 && x < w && y >= 0 && y < h) {
                    const float offset = std::hypot(x - w * 0.5f, y - h * 0.5f);
                    const auto estimate = trigger_lead::estimate(profile, dist, chest, ent.vel, ent.posUs, nowUs);
                    if (offset < bestPreviewOffset && estimate &&
                        dz::toScreen(view, estimate->point, w, h, x, y) && x >= 0 && x < w && y >= 0 && y < h) {
                        gDzLeadMarker = LeadMarker{x + gView.left, y + gView.top, ent.ptr};
                        bestPreviewOffset = offset;
                    }
                }
            }
            const bool drawPose = overlay_skeleton::freshPose(ent.jointsUs, nowUs, dz::kBoneMidUs);
            const auto nan = Vec3{NAN, NAN, NAN};
            const bool verifiedRig = gDzUseIdentityRoster && ent.kind == 1;
            Vec3 leftHip = drawPose ? (verifiedRig ? ent.overlayHips[0] : ent.joints[DJ_LHip]) : nan;
            Vec3 rightHip = drawPose ? (verifiedRig ? ent.overlayHips[1] : ent.joints[DJ_RHip]) : nan;
            if (overlay_skeleton::crossedHips(leftHip, rightHip, ent.joints[DJ_LKnee], ent.joints[DJ_RKnee],
                    ent.joints[DJ_LSh], ent.joints[DJ_RSh])) std::swap(leftHip, rightHip);
            if (!overlay_skeleton::visibleHip(leftHip, ent.feet, ent.joints[DJ_LFoot], ent.joints[DJ_Spine])) leftHip = nan;
            if (!overlay_skeleton::visibleHip(rightHip, ent.feet, ent.joints[DJ_RFoot], ent.joints[DJ_Spine])) rightHip = nan;
            const bool leftOnRight = overlay_skeleton::hipOnOtherSide(leftHip, ent.joints[DJ_Spine],
                ent.joints[DJ_LKnee], ent.joints[DJ_RKnee], ent.joints[DJ_LSh], ent.joints[DJ_RSh]);
            const bool rightOnLeft = overlay_skeleton::hipOnOtherSide(rightHip, ent.joints[DJ_Spine],
                ent.joints[DJ_RKnee], ent.joints[DJ_LKnee], ent.joints[DJ_RSh], ent.joints[DJ_LSh]);
            if (leftOnRight && !dayz_camera::finite(rightHip)) std::swap(leftHip, rightHip);
            else if (rightOnLeft && !dayz_camera::finite(leftHip)) std::swap(leftHip, rightHip);
            else {
                if (leftOnRight) leftHip = nan;
                if (rightOnLeft) rightHip = nan;
            }
            for (int j = 0; drawPose && j < DJ_Count; ++j) {
                Vec3 joint = ent.joints[j];
                if (j == DJ_LHip) joint = leftHip;
                if (j == DJ_RHip) joint = rightHip;
                if (j == DJ_LKnee && !overlay_skeleton::visibleKnee(joint, ent.joints[DJ_LFoot])) joint = nan;
                if (j == DJ_RKnee && !overlay_skeleton::visibleKnee(joint, ent.joints[DJ_RFoot])) joint = nan;
                if ((j == DJ_LHip || j == DJ_RHip || j == DJ_LKnee || j == DJ_RKnee) &&
                    !dayz_camera::finite(joint) && dayz_camera::finite(ent.joints[j])) ++counts.rejectedLegPoints;
                if (j == DJ_Pelvis &&
                    !overlay_skeleton::pelvis(leftHip, rightHip, ent.feet, joint)) continue;
                const Vec3 jp{joint.x + lead.x, joint.y + lead.y, joint.z + lead.z};
                float jx, jy;
                if (dayz_camera::finite(joint) && dz::toScreen(view, jp, w, h, jx, jy)) {
                    b.skel.pt[j] = {LONG(gView.left + jx), LONG(gView.top + jy)};
                    b.skel.ok[j] = true;
                    body.add(jx, jy);
                }
            }
            if (b.skel.ok[DJ_Head] && b.skel.ok[DJ_Neck]) {
                const auto shape=trigger_geometry::headShape(
                    {ent.joints[DJ_Head].x+lead.x,ent.joints[DJ_Head].y+lead.y,ent.joints[DJ_Head].z+lead.z},
                    {ent.joints[DJ_Neck].x+lead.x,ent.joints[DJ_Neck].y+lead.y,ent.joints[DJ_Neck].z+lead.z});
                b.skel.head=trigger_geometry::projectDisc(view,{float(gView.left),float(gView.top),float(gView.right),float(gView.bottom)},shape.center,shape.radius);
            }
        }
        if (body.points >= 2 && body.intersects(w, h)) {
            const float bh = body.bottom - body.top;
            const float padX = std::max(4.f, bh * .12f), padY = std::max(3.f, bh * .06f);
            b.x = gView.left + body.left - padX;
            b.y = gView.top + body.top - padY;
            b.w = body.right - body.left + 2 * padX;
            b.h = bh + 2 * padY;
        } else {
            overlay_skeleton::Bounds approximate;
            if (headProjected) approximate.add(tx, ty);
            if (feetProjected) approximate.add(fx, fy);
            const float bh = fy - ty;
            if (headProjected && feetProjected && bh >= 2 && approximate.intersects(w, h)) {
                const float bw = bh * aspect;
                b.x = gView.left + tx - bw / 2;
                b.y = gView.top + ty;
                b.w = bw;
                b.h = bh;
            } else {
                if (!body.intersects(w, h) && !approximate.intersects(w, h)) { ++counts.offscreen; continue; }
                const auto& anchor = body.intersects(w, h) ? body : approximate;
                b.x = gView.left + anchor.left - 3;
                b.y = gView.top + anchor.top - 3;
                b.w = b.h = 6;
                b.positionOnly = true;
                ++counts.projectedMarkers;
            }
        }
        gBoxes.push_back(b);
    }
    gDzLeadTarget = gDzLeadMarker ? gDzLeadMarker->target : 0;

    gDzLootPts.clear();
    if (!clutch::runtime().active && gSettings.dzLoot && snap.loot) {
        float lootRange = range;
        if (gSettings.dzLootRange > 0 && float(gSettings.dzLootRange) < lootRange) lootRange = float(gSettings.dzLootRange);
        const bool whitelist = loot::filter().mode == loot::FilterWhite;
        for (const DzLootItem& it : *snap.loot) {
            if (it.mapOnly) continue;
            const Vec3& p = it.pos;
            if (!std::isfinite(p.x) || std::fabs(p.x) > 50000 || std::fabs(p.z) > 50000) continue;
            const float dx = p.x - me.x, dy = p.y - me.y, dzz = p.z - me.z;
            const float dist = std::sqrt(dx * dx + dy * dy + dzz * dzz);
            if (dist > loot::effectiveRange(it.cat, lootRange) && it.cat != LC_Rare) continue;
            if (dist > loot::effectiveRange(it.cat, range)) continue;
            if (gSettings.dzLootValuables && !whitelist && !loot::valuable(it.cat)) continue;
            if (!loot::visible(gSettings.dzLootCats, it.cat, it.name)) continue;
            float sx, sy;
            if (!dz::toScreen(view, p, w, h, sx, sy)) continue;
            gDzLootPts.push_back({{LONG(gView.left + sx), LONG(gView.top + sy)}, dist, it.name, it.cat});
        }
    }
    return counts;
}

void updateDzRadar(const DzSnap& snap, const Vec3& me, const Vec3& fwd) {
    gDzRadar.pts.clear();
    gDzRadar.ok = gSettings.dzRadar || gSettings.dzRadarScreen;
    if (gDzRadar.ok) {
        if (gDzRadarSnap.tUs != snap.tUs || gDzRadarSnap.ents.size() != snap.ents.size() || gDzRadarSnap.loot != snap.loot)
            gDzRadarSnap = snap;
        gDzRadar.me = me;
        gDzRadar.fwd = fwd;
        for (const DzSnap::E& ent : gDzRadarSnap.ents) gDzRadar.pts.push_back({ent.feet.x, ent.feet.z, ent.kind, &ent.name, ent.fwdX, ent.fwdZ, &ent.held, ent.health});
        if (gDzRadarSnap.loot)
            for (const DzLootItem& it : *gDzRadarSnap.loot)
                if (it.cat == loot::HighValue ? gSettings.dzHighValues :
                    it.cat == loot::CoveredVehicle ? loot::shown(gSettings.dzLootCats, it.cat) :
                    (gSettings.dzLoot && !it.mapOnly) || loot::shown(gSettings.radarStashLootMask(), it.cat))
                    gDzRadar.pts.push_back({it.pos.x, it.pos.z, 10 + it.cat, &it.name});
    }
}

bool updateDayz(const char*& stage, int& count) {
    DzSnap snap;
    scanDayz(snap, stage);
    dz::Cam c;
    stage = "camera unreadable";
    uint64_t active = 0;
    std::vector<Process::ReadReq> reqs;
    if (readDzCamera(snap.world, snap.cam, c, active, reqs) != DzCameraRead::Ok) return true;
    if (!dayz_camera::validLens(c)) { stage = "projection unreadable"; return true; }
    stage = "placing view";
    if (gDma && !placeDmaView()) return true;
    const dz::Cam view = predictCam(c);
    const Vec3 me = snap.haveMe ? snap.me : c.pos;
    projectDz(snap, view, me);
    updateDzRadar(snap, me, view.fwd);
    count = int(gBoxes.size());
    stage = "ok";
    return true;
}

void stopEsp();

#ifndef HIRSCHGANGWARE_NO_DIAG
void runDiscoverSweep(const std::string& nameArg) {
    if (!gProc) { logLine("[!] name discovery: no target process"); return; }
    tel::Suppress noStats;
    static Image img;
    static bool imgOk = false;
    static DWORD imgPid = 0;
    static uintptr_t imgBase = 0;
    if (!imgOk || imgPid != gProc->pid() || imgBase != gProc->module().base) {
        img = Image();
        imgOk = false;
        std::string err;
        if (!img.load(*gProc, err)) { logLine("[!] name discovery: image load failed (%s)", err.c_str()); return; }
        imgOk = true;
        imgPid = gProc->pid();
        imgBase = gProc->module().base;
    }
    DiscoverConfig cfg;
    cfg.requireGlobal = false;
    cfg.chains = true;
    cfg.worldRva = gDzWorldRva;
    cfg.tables = {{"near", dz::kNear}, {"far", dz::kFar}};
    cfg.localLink = dz::kLocalLink;
    cfg.localDeref = dz::kLocalDeref;
    cfg.localAdj = dz::kLocalAdj;
    const bool quick = nameArg == kQuickSweep;
    const std::string supplied = quick ? std::string() : nameArg;
    const std::string anchor = !supplied.empty() ? supplied : !gDzMeName.empty() ? gDzMeName : gSettings.dzNameAnchor;
    auto sink = [](const std::string& s) { logLine("[dump] %s", s.c_str()); };
    logLine("[*] name discovery: %s sweep starting (anchor=\"%s\"%s)", quick ? "quick" : "full", anchor.c_str(),
            !supplied.empty() ? " [supplied]" : !gDzMeName.empty() ? " [auto own-name]" : " [dz_name_anchor]");
    findNetRoster(*gProc, img, cfg, sink);
    findNameChain(*gProc, img, cfg, sink);
    if (quick) {
        logLine("[*] name discovery: quick sweep done");
        return;
    }
    if (anchor.size() >= 2) {
        findScoreboard(*gProc, img, cfg, anchor, sink);
        findMyName(*gProc, img, cfg, anchor, sink);
    } else {
        logLine("[!] name discovery: no anchor name (own-name chain empty, none supplied) - set dz_name_anchor=<gamertag> in HirschgangWare.ini; skipped the name-anchored finders");
    }
    logLine("[*] name discovery: sweep done - results above are tagged [dump]");
}
#endif

void dzReadLoop() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    ULONGLONG lastAlive = GetTickCount64();
    ULONGLONG lastSpeed = lastAlive;
    constexpr ULONGLONG kSpeedMs = 30000;
    int miss = 0;
    const char* lastAliveDetail = nullptr;
#ifndef HIRSCHGANGWARE_NO_DIAG
    LARGE_INTEGER qpf;
    QueryPerformanceFrequency(&qpf);
    ULONGLONG lastStat = lastAlive;
    int n = 0;
    double sum = 0, mx = 0;
#endif
    speed::quick(*gProc);
    logLine("[log] DMA speed test: %.1f MB/s", speed::gLinkMBps.load());
#ifndef HIRSCHGANGWARE_NO_DIAG
    ULONGLONG lastLog = 0;
    const char* lastStage = "";
#endif
    while (gDzReadRun.load(std::memory_order_relaxed)) {
        const ULONGLONG t = GetTickCount64();
        if (t - lastAlive >= 500) {
            lastAlive = t;
            const uint64_t began = gWantPoseTrace ? qpcUs() : 0;
            const bool alive = gProc->alive();
            if (began) {
                const uint64_t ended = qpcUs();
                if (ended - began >= 8000)
                    logLine("[pose-timing] liveness begin=%llu end=%llu", began, ended);
            }
            miss = alive ? 0 : miss + 1;
            const char* detail = gProc->aliveDetail();
            if (detail != lastAliveDetail || miss == 1 || miss == 4) {
                logLine("[dma] liveness: %s; failed checks=%d", detail, miss);
                lastAliveDetail = detail;
            }
            if (miss >= 4) {
                logLine("[log] target/DMA liveness failed (%d checks): %s", miss, detail);
                gDzGone = true;
                break;
            }
        }
        if (t - lastSpeed >= kSpeedMs) {
            lastSpeed = t;
            speed::quick(*gProc, 1);
        }
#ifndef HIRSCHGANGWARE_NO_DIAG
        { std::string dn; if (tel::discoverRequested(dn)) runDiscoverSweep(dn); }
#endif
#ifndef HIRSCHGANGWARE_NO_DIAG
        LARGE_INTEGER a, b;
        QueryPerformanceCounter(&a);
#endif
        DzSnap s;
        const char* stage = "";
        scanDayz(s, stage);
        {
            std::lock_guard<std::mutex> lk(gDzSnapMx);
            s.publishedUs = qpcUs();
            gDzSnap = std::move(s);
        }
#ifndef HIRSCHGANGWARE_NO_DIAG
        const uint64_t publishedAt = qpcUs();
#endif
        const uint64_t maintainBegan = gWantPoseTrace ? qpcUs() : 0;
        gProc->maintain();
        if (maintainBegan) {
            const uint64_t ended = qpcUs();
            if (ended - maintainBegan >= 8000)
                logLine("[pose-timing] maintenance begin=%llu end=%llu", maintainBegan, ended);
        }
#ifndef HIRSCHGANGWARE_NO_DIAG
        QueryPerformanceCounter(&b);
        const double ms = double(b.QuadPart - a.QuadPart) * 1000.0 / double(qpf.QuadPart);
        sum += ms;
        mx = std::max(mx, ms);
        ++n;
        {
            static uint64_t lastPublishedAt = 0;
            tel::time(tel::T_SCAN, uint64_t(ms * 1000.0));
            if (lastPublishedAt) tel::time(tel::T_SCANGAP, publishedAt - lastPublishedAt);
            lastPublishedAt = publishedAt;
            tel::count(tel::C_SCANS);
            if (std::strcmp(stage, "ok") != 0) tel::count(tel::C_SCANS_BAD);
        }
        if (stage != lastStage) {
            logLine("[log] scan: %s", stage);
            lastStage = stage;
        }
#endif
#ifndef HIRSCHGANGWARE_NO_DIAG
        if (t - lastStat >= 1000) {
            gReadAvgMs = sum / std::max(1, n);
            gReadMaxMs = mx;
            sum = mx = 0;
            n = 0;
            lastStat = t;
        }
        if (t - lastLog >= 2000) {
            size_t slots, targets, drawable, lootItems, lootSlots;
            int dead;
            size_t rigged = 0, fallback = 0, freshPlayers = 0, stalePlayers = 0, missingPlayers = 0;
            const uint64_t sampledNow = qpcUs();
            {
                std::lock_guard<std::mutex> lk(gDzSnapMx);
                slots = gDzSnap.slots;
                targets = gDzSnap.targets;
                drawable = gDzSnap.ents.size();
                lootItems = gDzSnap.loot ? gDzSnap.loot->size() : 0;
                lootSlots = gDzSnap.lootSlots;
                dead = gDzSnap.dead;
                for (const DzSnap::E& e : gDzSnap.ents) {
                    if (e.kind != 1 && e.kind != 2) continue;
                    (e.hasBones ? rigged : fallback)++;
                    if (e.kind != 1) continue;
                    if (!e.hasBones) ++missingPlayers;
                    else if (overlay_skeleton::freshPose(e.jointsUs, sampledNow, dz::kBoneMidUs)) ++freshPlayers;
                    else ++stalePlayers;
                }
            }
            logLine("[log] DayZ: %zu slots, %zu targets, %zu drawable, %d dead, loot %zu/%zu, bones %zu present / %zu missing; players %zu fresh / %zu stale / %zu missing",
                    slots, targets, drawable, dead, lootItems, lootSlots,
                    rigged, fallback, freshPlayers, stalePlayers, missingPlayers);
            lastLog = t;
        }
#endif
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void dzLootLoop() {
    markBackgroundReadThread();
    while (gDzReadRun.load(std::memory_order_relaxed)) {
        const ULONGLONG t0 = GetTickCount64();
        const uint64_t world = gDzWorldPub.load(std::memory_order_relaxed);
        const unsigned requested = gDzLootInterval.load(std::memory_order_relaxed);
        if (requested && world) dzLootPass(world);
        const ULONGLONG interval = requested ? requested : 300;
        const ULONGLONG spent = GetTickCount64() - t0;
        std::this_thread::sleep_for(std::chrono::milliseconds(spent < interval ? interval - spent : 1));
    }
}

void updateWebmapReaders() {
    auto& web = gSettings.webmap;
    web.stashLootMask = gSettings.radarStashLootMask();
    const bool stashLoot = web.stashLootMask != 0;
    const bool coveredVehicles = loot::shown(gSettings.dzLootCats, loot::CoveredVehicle);
    if (stashLoot) web.release |= webmap::StashLoot;
    else web.release &= ~unsigned(webmap::StashLoot);
    if (gSettings.dzVehicles || coveredVehicles) web.release |= webmap::Vehicles;
    else web.release &= ~unsigned(webmap::Vehicles);
    if (gSettings.dzHighValues) web.release |= webmap::HighValues;
    else web.release &= ~unsigned(webmap::HighValues);
    const bool published = web.enabled && web.shares(webmap::CurrentMap);
    gDzReadHealth.store(gSettings.dzEspHealth || gSettings.dzRadarHealth || (published && web.shares(webmap::PlayerHealth)),
                        std::memory_order_relaxed);
    const bool events = gSettings.dzRadarEvents || (published && web.shares(webmap::Events));
    if (gDzReadEvents.exchange(events, std::memory_order_relaxed) != events)
        ++gDzEventRevision;
    gDzReadStashLoot.store(stashLoot, std::memory_order_relaxed);
    gDzReadCoveredVehicles.store(coveredVehicles, std::memory_order_relaxed);
    gDzReadHighValues.store(gSettings.dzHighValues, std::memory_order_relaxed);
    gDzLootInterval.store(gSettings.dzLoot ? kLootPassMs : events || stashLoot || coveredVehicles || gSettings.dzHighValues ? 300 : 0,
                          std::memory_order_relaxed);
    gDzReadWebHeld.store(published && web.shares(webmap::PlayerHeld) &&
        (web.shares(webmap::Players) || web.shares(webmap::Own)), std::memory_order_relaxed);
    webmap::configure(web, exeDir());
}

void startDzThread() {
    if (gDzReadThread.joinable()) return;
    gDzGone = false;
    gDzReadRun = true;
    gDzWorldPub = 0;
    updateWebmapReaders();
    gDzLootThread = std::thread(dzLootLoop);
    gDzReadThread = std::thread(dzReadLoop);
    gDzCamThread = std::thread(dzCamLoop);
}

void stopDzThread() {
    gDzReadRun = false;
    gDzTriggerBoneRange.store(0, std::memory_order_relaxed);
    if (gDzReadThread.joinable()) gDzReadThread.join();
    if (gDzCamThread.joinable()) gDzCamThread.join();
    if (gDzLootThread.joinable()) gDzLootThread.join();
}

void publishWebmap(const DzSnap& snap, const Vec3* heading) {
    const auto& options = gSettings.webmap;
    if (!options.enabled || !options.shares(webmap::CurrentMap)) return;
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    if (now - last < uint64_t(1000 / options.hz)) return;
    last = now;
    if (!snap.tUs || qpcUs() - snap.tUs > 1500000) {
        webmap::clear();
        return;
    }

    const auto& id = gSettings.dzMapAuto && !snap.mapId.empty() ? snap.mapId : gSettings.dzMap;
    if (id.empty()) {
        webmap::clear();
        return;
    }
    radar::Frame frame;
    frame.mapSize = dzMapSize(id);
    if (options.shares(webmap::Events)) frame.events = gDzVisibleEvents;
    if (options.shares(webmap::Corpses)) frame.corpses = gDzVisibleCorpses;
    frame.ok = options.shares(webmap::Own) && snap.haveMe;
    if (frame.ok) {
        frame.meX = snap.me.x;
        frame.meZ = snap.me.z;
        if (options.shares(webmap::PlayerNames)) frame.meName = snap.meName;
        if (options.shares(webmap::PlayerHeld)) frame.meHeld = snap.meHeld;
        if (options.shares(webmap::PlayerHealth)) frame.meHealth = snap.meHealth;
        if (options.shares(webmap::Heading) && heading) {
            frame.fwdX = heading->x;
            frame.fwdZ = heading->z;
        }
    }
    const auto add = [&](float x, float z, radar::Icon icon, int cat = 0, const DzSnap::E* player = nullptr) {
        radar::Dot d;
        d.x = x; d.z = z; d.icon = icon; d.cat = cat;
        if (player) {
            d.fwdX = player->fwdX;
            d.fwdZ = player->fwdZ;
            d.webTrackId = player->webTrackId;
            d.webFriend = !player->name.empty() && friends::contains(player->name);
            if (options.shares(webmap::PlayerNames)) d.name = player->name;
            if (options.shares(webmap::PlayerHeld)) d.held = player->held;
            if (options.shares(webmap::PlayerHealth)) d.health = player->health;
        }
        frame.dots.push_back(std::move(d));
    };
    unsigned counts[4]{};
    const bool radarLayer[]{true, gSettings.dzInfected, gSettings.dzAnimals, gSettings.dzVehicles};
    constexpr webmap::Release release[]{webmap::Players, webmap::Infected, webmap::Animals, webmap::Vehicles};
    constexpr radar::Icon icon[]{radar::Icon::Survivor, radar::Icon::Infected, radar::Icon::Animal, radar::Icon::Vehicle};
    if (options.release & (webmap::Players | webmap::Infected | webmap::Animals | webmap::Vehicles)) {
        for (const auto& d : snap.ents) {
            if (d.kind < 1 || d.kind > 4) continue;
            const size_t kind = size_t(d.kind - 1);
            if (!radarLayer[kind] || !options.shares(release[kind]) || counts[kind] == 512) continue;
            if (!std::isfinite(d.feet.x) || !std::isfinite(d.feet.z)) continue;
            add(d.feet.x, d.feet.z, icon[kind], 0, d.kind == 1 ? &d : nullptr);
            ++counts[kind];
        }
    }
    const bool shareLoot = options.shares(webmap::Loot) && gSettings.dzLoot;
    const bool mapMatches = snap.mapId.empty() || snap.mapId == id;
    const bool shareStashLoot = options.shares(webmap::StashLoot) && mapMatches;
    const bool shareCoveredVehicles = options.shares(webmap::Vehicles) && mapMatches &&
                                      loot::shown(gSettings.dzLootCats, loot::CoveredVehicle);
    const bool shareHighValues = options.shares(webmap::HighValues) && mapMatches;
    if ((shareLoot || shareStashLoot || shareCoveredVehicles || shareHighValues) && snap.loot) {
        unsigned ordinary = 0, special = 0, highValues = 0;
        for (const auto& d : *snap.loot) {
            if (!radar_event::valid({d.pos.x, d.pos.z}) || d.pos.x > frame.mapSize || d.pos.z > frame.mapSize) continue;
            if (d.cat == loot::HighValue) {
                if (shareHighValues && highValues < 512) {
                    add(d.pos.x, d.pos.z, radar::Icon::Loot, d.cat);
                    frame.dots.back().label = d.name; // Internal type; only Bitcoin's flag goes on the wire.
                    ++highValues;
                }
            } else if (d.cat == loot::CoveredVehicle) {
                if (shareCoveredVehicles && counts[3] < 512) {
                    add(d.pos.x, d.pos.z, radar::Icon::Loot, d.cat);
                    ++counts[3];
                }
            } else if (loot::shown(loot::kStashLoot, d.cat)) {
                if (!shareStashLoot || !loot::shown(options.stashLootMask, d.cat) || special == webmap::kStashLootLimit) continue;
                add(d.pos.x, d.pos.z, radar::Icon::Loot, d.cat);
                frame.dots.back().webStashLoot = true;
                ++special;
            } else if (shareLoot && !d.mapOnly && ordinary < 512 && loot::visible(gSettings.dzLootCats, d.cat, d.name)) {
                add(d.pos.x, d.pos.z, radar::Icon::Loot, d.cat);
                ++ordinary;
            }
        }
    }
    webmap::publish(id, std::move(frame));
}

void saveSettingsSoon();
void updateAimAssist(const DzSnap& snap,const DzCamShare& camera) {
    auto& runtime=aim_assist::runtime();
    runtime.camera=camera.c;runtime.cameraAt=camera.tUs;
    const auto stored=aim_assist::validated(gSettings.assist);
    const int view=aim_assist::activeView(stored,camera.c);
    const auto config=aim_assist::forView(stored,view,aim_assist::scopedView(stored,camera.c,view));
    gDzAssistDrawRadiusPx=config.radiusPx;
    aim_assist::Frame frame;
    frame.now=qpcUs();frame.session=snap.world;frame.cameraAt=camera.tUs;frame.camera=camera.c;
    frame.width=gView.right-gView.left;frame.height=gView.bottom-gView.top;
    frame.held=runtime.hotkey.active;frame.inputReady=runtime.hotkey.ready;
    frame.capturing=runtime.hotkey.binding || trigger::capturing() || trigger::probing() ||
        clutch::runtime().binding || trigger::cfg().leadPreview;
    frame.deviceReady=trigger::motionDeviceReady() && trigger::motionFeedback().verified && !trigger::motionFeedback().fault;
    frame.directOnly=true; // No live ballistic feed; legacy preference never blocks direct mode.
    // No verified muzzle/ballistic model exists in the current reader. Leave
    // frame.physics invalid; prediction explicitly blocks rather than guessing.
    static std::vector<aim_assist::Candidate> candidates;
    runtime.diagnostics=aim_assist::prepare(snap.ents,frame,config,runtime.engine.live().target,
        [](const std::string& name){return friends::contains(name);},candidates);
    frame.candidates=&candidates;
    frame.diagnostics=&runtime.diagnostics;
    const auto& feedback=trigger::motionFeedback();
    if(runtime.outputCycle.pending()){
        const bool multiView=std::any_of(stored.extraViews.begin(),stored.extraViews.end(),aim_assist::usableView);
        if(runtime.outputCycle.update(frame.camera,frame.cameraAt,frame.now,frame.session,multiView)){
            trigger::completeMotionInterval(frame.now);
        }
        else if(runtime.outputCycle.failed()){
            trigger::pauseMotionOutput(runtime.outputCycle.reason());
            logLine("[assist-output] %s; deviceVerified=%d fault=%d",runtime.outputCycle.reason(),int(feedback.verified),int(feedback.fault));
        }
    }
    const auto remote=trigger::remoteSample();
    const bool boundKeyDown=config.key && dma_keyboard::down(remote.bits,unsigned(config.key));
    const bool savedCalibration=config.enabled && config.outputVerified && config.countsX && config.countsY &&
        config.lensX && config.lensY && std::abs(frame.camera.px/config.lensX-1)<=.001 &&
        std::abs(frame.camera.py/config.lensY-1)<=.001;
    if(savedCalibration && frame.inputReady && !frame.held && !boundKeyDown && !frame.capturing &&
       !runtime.calibrationStart && !runtime.calibration.running() && trigger::beginMotionRestore()){
        logLine("[assist-output] Checking device connection for saved calibration");
    }
    if(aim_assist::mayRearm(config,frame,feedback,boundKeyDown)){
        if(runtime.outputCycle.releasedSourceReady(frame.camera,frame.cameraAt,frame.now,frame.session) && trigger::resumeMotionOutput()){
            runtime.outputCycle.reset();runtime.engine.reset();
            logLine("[assist-output] Hold key released; checking channel, calibration retained");
        }
    } else if(feedback.paused)runtime.outputCycle.resetReleaseObservation();
    aim_assist::Calibration::Input measurement;
    measurement.now=frame.now;measurement.session=frame.session;measurement.cameraAt=frame.cameraAt;measurement.camera=frame.camera;
    measurement.cameraSource=camera.source;
    measurement.device=trigger::motionSetupAvailable();measurement.idle=feedback.idleFresh(frame.now);
    measurement.idleAt=feedback.at;measurement.fault=feedback.fault;measurement.generation=feedback.generation;
    measurement.cameraOnly=feedback.cameraOnly;
    bool heldRemote=false;
    for(unsigned key=1;key<255;++key)heldRemote|=dma_keyboard::down(remote.bits,key);
    measurement.interrupted=!config.enabled || !frame.inputReady || frame.capturing || heldRemote ||
        trigger::motionPhysicalBusy() || trigger::live().keyHeld || (GetAsyncKeyState(VK_ESCAPE)&0x8000)!=0;
    if(runtime.calibrationStart){
        runtime.calibrationStart=false;runtime.calibrationApplied=false;
        runtime.measuringView=aim_assist::measurementSlot(stored,frame.camera,stored.setupScoped);
        const bool opened=runtime.measuringView>=0 && trigger::beginMotionSetup();
        runtime.outputCycle.reset();
        measurement.device=opened;measurement.generation=trigger::motionFeedback().generation;
        measurement.idle=false;measurement.fault=false;
        measurement.cameraOnly=false;
        measurement.compensateDrift=runtime.measuringView>0;
        runtime.calibration.start(measurement);
        if(!runtime.calibration.running()){
            runtime.resumeLiveAfterSetup=false;
            trigger::endMotionSetup(false);
        }
    }
    const bool measuring=runtime.calibration.running();
    if(measuring){
        const auto previousStep=runtime.calibration.progress();
        const auto command=runtime.calibration.tick(measurement);
        if(feedback.cameraOnly && runtime.calibration.progress()>previousStep)
            trigger::completeMotionInterval(frame.now,!runtime.calibration.usesScopeSequence());
        if(command.x||command.y)runtime.calibration.submitted(trigger::calibrationMove(
            command.x,command.y,frame.now+5000,runtime.calibration.usesScopeSequence()),measurement);
        if(!runtime.calibration.running()){
            if(runtime.calibration.complete()){
                const auto& result=runtime.calibration.result();
                aim_assist::saveView(gSettings.assist,runtime.measuringView,{result.countsX,result.countsY,
                    result.lensX,result.lensY,double(result.responseUs)/1000.,result.commandLimit});
                logLine("[assist-profile] slot=%d lens=%.6f/%.6f counts=%.6f/%.6f responseMs=%.1f stepLimit=%d",
                    runtime.measuringView,result.lensX,result.lensY,result.countsX,result.countsY,
                    double(result.responseUs)/1000.,result.commandLimit);
                const bool resumeLive=aim_assist::resumeMeasuredView(gSettings.assist,frame.camera,
                    runtime.measuringView,runtime.resumeLiveAfterSetup);
                gSettings.assist.dryRun=!resumeLive;
                if(resumeLive){runtime.hotkey.reset();runtime.engine.reset();}
                runtime.calibrationApplied=true;saveSettingsSoon();
            }
            logLine("[assist-setup] %s; profile=%s steps=%u device=%s legacyCamera=%d responseMs=%.1f dryRun=%d",
                runtime.calibration.complete()?"Calibration measured and saved":runtime.calibration.status(),
                aim_assist::viewLabel(runtime.measuringView).c_str(),runtime.calibration.progress(),feedback.note,int(feedback.cameraOnly),
                double(runtime.calibration.observedResponseUs())/1000.,int(gSettings.assist.dryRun));
            runtime.resumeLiveAfterSetup=false;
            trigger::endMotionSetup(runtime.calibration.complete());
        }
    }
    if(measuring)frame.capturing=true;
    frame.deviceReady=trigger::motionDeviceReady() && feedback.verified && !feedback.fault;
    frame.outputBusy=!config.dryRun && (!feedback.idleFresh(frame.now) || !trigger::motionSetupAvailable());
    // Readiness is a state, not a one-frame event: an existing click may defer
    // the next move after the paced interval has already finished.
    frame.outputCycleComplete=feedback.idleFresh(frame.now) && (!feedback.cameraOnly||!runtime.outputCycle.pending());
    frame.outputPaused=feedback.paused;
    frame.outputIssue=(feedback.fault||feedback.paused)?feedback.note:feedback.restoring?"CHECKING DEVICE - saved calibration":
        !feedback.verified?"OUTPUT BLOCKED - device not verified":
        !config.outputVerified?"OUTPUT BLOCKED - calibration not verified":nullptr;
    frame.commandLimit=feedback.cameraOnly?config.cameraCommandLimit:127;
    const auto live=runtime.engine.update(config,frame);
    static uint64_t lastDiagnostic=0;
    if(config.enabled && frame.held && frame.now-lastDiagnostic>=1000000) {
        lastDiagnostic=frame.now;
        const auto& d=live.diagnostics;
        logLine("[assist] %s; profile=%d target=%llu error=%.1fpx correction=%.1fpx range=%.1fm lead=%.1fms players=%u ready=%u identityPending=%u friends=%u noBones=%u staleRoot=%u staleBones=%u offscreen=%u rangeRejected=%u circleRejected=%u calibration=%d dryRun=%d verified=%d paused=%d fault=%d",
            live.status,view,static_cast<unsigned long long>(live.target),live.errorPx,live.correctionPx,live.range,live.trackingLeadMs,d.players,
            d.get(aim_assist::Rejection::Ready),d.get(aim_assist::Rejection::IdentityPending),d.get(aim_assist::Rejection::Friend),
            d.get(aim_assist::Rejection::NoBones),d.get(aim_assist::Rejection::StaleRoot),d.get(aim_assist::Rejection::StaleBones),
            d.get(aim_assist::Rejection::Offscreen),d.get(aim_assist::Rejection::Range),d.get(aim_assist::Rejection::Area),
            int(config.countsX!=0 && config.countsY!=0),int(config.dryRun),int(feedback.verified),int(feedback.paused),int(feedback.fault));
    }
    if (live.active && trigger::live().holdAim) {
        runtime.outputStatus = "Trigger is checking a measured overlap";
    } else if(live.active && (live.proposed.x || live.proposed.y)) {
        if(config.dryRun)runtime.outputStatus="DRY RUN - no device command";
        else {
            const bool sent=trigger::moveRelative(live.proposed.x,live.proposed.y,frame.now+5000,config.outputVerified);
            runtime.outputStatus=sent?"relative movement submitted":"movement dropped (click priority, feedback, capture, expiry or device)";
            if(sent && trigger::cfg().showDebug){
                logLine("[assist-move] t=%llu counts=%+d,%+d error=%.1fpx correction=%.1fpx lead=%.1fms smoothing=%.0fms",
                    static_cast<unsigned long long>(frame.now),live.proposed.x,live.proposed.y,
                    live.errorPx,live.correctionPx,live.trackingLeadMs,config.smoothMs);
            }
            if(sent && feedback.cameraOnly)runtime.outputCycle.start(frame.camera,frame.now,frame.session,
                live.proposed.x,live.proposed.y,config.countsX,config.countsY,config.responseMs,frame.commandLimit);
        }
    } else runtime.outputStatus="no movement pending";
    if(feedback.paused||feedback.fault)runtime.outputStatus=feedback.note;
    if(runtime.calibration.running() || feedback.restoring || (live.active&&!config.dryRun))trigger::serviceMotion();
}

#ifndef HIRSCHGANGWARE_NO_DIAG
void traceOverlayPose(const DzSnap& snap, const DzCamShare& camera, bool holdingVisual, bool gotCam) {
    static uint64_t world = 0, lastVisibleAt = 0, lastLogAt = 0;
    static uint32_t track = 0;
    static const char* lastDraw = nullptr;
    static PoseRead lastRead = PoseRead::NotDue;
    const uint64_t now = qpcUs();
    if (world != snap.world) {
        world = snap.world;
        track = 0;
        lastLogAt = 0;
    }
    if (!world) return;
    const auto findBox = [&]() {
        return std::find_if(gBoxes.begin(), gBoxes.end(),
            [&](const Box& box) { return box.kind == 1 && box.trackId == track; });
    };
    auto box = findBox();
    if (gotCam && !holdingVisual && (!track || (box == gBoxes.end() && now - lastVisibleAt >= 1500000))) {
        const float x = crosshair::center(gView.left, gView.right);
        const float y = crosshair::center(gView.top, gView.bottom);
        float best = INFINITY;
        for (auto it = gBoxes.begin(); it != gBoxes.end(); ++it) {
            if (it->kind != 1 || !it->trackId) continue;
            const float dx = it->x + it->w * .5f - x, dy = it->y + it->h * .5f - y;
            const float distance = dx * dx + dy * dy;
            if (distance < best) { best = distance; box = it; }
        }
        if (box != gBoxes.end()) {
            track = box->trackId;
            lastLogAt = 0;
        }
    }
    if (!track) return;
    if (box != gBoxes.end() && !holdingVisual) lastVisibleAt = now;
    const auto observer = std::find_if(snap.ents.begin(), snap.ents.end(),
        [&](const DzSnap::E& entity) { return entity.webTrackId == track; });
    const auto* entity = observer == snap.ents.end() ? nullptr : &*observer;
    const char* draw = holdingVisual ? "held-camera" : !gotCam ? "camera-missing" :
        !entity ? "entity-missing" : box == gBoxes.end() ? "not-projected" :
        hasProjectedSkeleton(box->skel) ? "pose" : "position-only";
    const auto poseRead = entity ? entity->poseRead : PoseRead::NotDue;
    if (lastLogAt && (now - lastLogAt < 50000 ||
        (lastDraw == draw && lastRead == poseRead && now - lastLogAt < 250000))) return;
    lastLogAt = now;
    lastDraw = draw;
    lastRead = poseRead;
    const char* reads[]{"not-due", "accepted", "root-unavailable", "chain-unavailable", "source-changed", "joints-rejected"};
    logLine("[pose-timing] now=%llu track=%u draw=%s read=%s requested=%llu root=%llu pose=%llu scan=%llu published=%llu camera=%llu valid=%04X rejected=%04X",
        now, track, draw, reads[static_cast<size_t>(poseRead)], entity ? entity->poseRequestedAt : 0,
        entity ? entity->rootUs : 0, entity ? entity->jointsUs : 0, snap.tUs, snap.publishedUs, camera.tUs,
        entity ? entity->validJoints : 0, entity ? entity->rejectedJoints : 0);
}
#endif

bool drawDayzFrame() {
    const auto& trig = trigger::cfg();
    const int triggerRange = trig.enabled || trig.moduleOpen || trig.showRegions
        ? (trig.maxDistM > 0 ? trig.maxDistM : gSettings.dzRange) : 0;
    const int previewRange = trig.leadPreview && trig.leadProfile.valid() ? trig.leadProfile.farSample.rangeM : 0;
    gDzTriggerBoneRange.store(std::max(triggerRange, previewRange), std::memory_order_relaxed);
    if (gDzGone.exchange(false)) {
        logLine("[*] Game or DMA connection lost. Start again from the launcher.");
        stopEsp();
        return false;
    }
    DzSnap snap;
    {
        std::lock_guard<std::mutex> lk(gDzSnapMx);
        snap = gDzSnap;
    }
    DzCamShare cs;
    {
        std::lock_guard<std::mutex> lk(gDzCamMx);
        cs = gDzCamShare;
    }
    const uint64_t nowUs = qpcUs();
    const bool eventMapMatches = gSettings.dzMapAuto || snap.mapId.empty() || snap.mapId == gSettings.dzMap;
    gDzVisibleEvents = eventMapMatches && snap.eventRevision == gDzEventRevision.load(std::memory_order_relaxed) &&
        snap.tUs && nowUs - snap.tUs <= 1500000 ? snap.events : nullptr;
    gDzVisibleCorpses = eventMapMatches && snap.corpseMapRevision == gDzCorpseMapRevision.load(std::memory_order_relaxed) &&
        snap.tUs && nowUs - snap.tUs <= 1500000 ? snap.corpses : nullptr;
    if (snap.tUs) tel::time(tel::T_SNAPAGE, nowUs - snap.tUs);
    const bool sameWorld = snap.world && cs.world == snap.world;
    const bool recentPose = sameWorld && dayz_camera::fresh(cs.tUs, nowUs, 250000);
    const bool recentHeading = sameWorld && dayz_camera::fresh(cs.tUs, nowUs, 1500000);
    const Vec3 me = snap.haveMe ? snap.me : cs.c.pos;
    const Vec3 heading = recentHeading ? cs.c.fwd : Vec3{};
    gDzMeNameDraw = snap.meName;
    gDzMeHeldDraw = snap.meHeld;
    gDzOnlineDraw = snap.online;
    if (dayz_camera::fresh(snap.tUs, nowUs, 1500000) && (snap.haveMe || recentPose))
        updateDzRadar(snap, me, heading);
    else
        gDzRadar.ok = false;
    publishWebmap(snap, recentHeading ? &heading : nullptr);

    const bool haveViewport = placeDmaView();
    const bool gotCam = haveViewport && recentPose && dayz_camera::validLens(cs.c) &&
        dayz_camera::fresh(cs.tUs, nowUs, dayz_camera::kProjectionMaxAgeUs);
    const dayz_camera::VisualProjection currentVisual{cs.world,cs.source,cs.tUs,cs.c.px,cs.c.py,
        gView.left,gView.top,gView.right,gView.bottom};
    const bool missingWorldDrawables = snap.missingEntityTable && snap.ents.empty();
    const bool canHoldVisual = haveViewport && sameWorld &&
        gDzVisualProjection.canHold(currentVisual,nowUs);
    bool holdingVisual = (!gotCam || missingWorldDrawables) && canHoldVisual;
    DrawCounts frameCounts;
    if (gotCam) {
        const dz::Cam view = dzViewCam(cs, nowUs);
        projectDzTrigger(snap, cs.c, me, nowUs);
        const float ccx = crosshair::center(gView.left, gView.right);
        const float ccy = crosshair::center(gView.top, gView.bottom);
        trigger::update(gDzTriggerRegions, ccx, ccy, cs.tUs);
        if (!holdingVisual) {
            static std::vector<Box> previousBoxes;
            if (canHoldVisual) gBoxes.swap(previousBoxes);
            frameCounts = projectDz(snap, view, me);
            const bool missingPositions = gBoxes.empty() && frameCounts.invalidPosition && !frameCounts.offscreen && !frameCounts.outOfRange;
            if (canHoldVisual && missingPositions && !previousBoxes.empty()) {
                gBoxes.swap(previousBoxes);
                holdingVisual = true;
            } else {
                // Empty frames based on unreadable data cannot extend the hold.
                gDzVisualProjection = missingWorldDrawables || missingPositions ?
                    dayz_camera::VisualProjection{} : currentVisual;
            }
            previousBoxes.clear();
        }
#ifndef HIRSCHGANGWARE_NO_DIAG
        static RECT lastView{};
        if (!EqualRect(&lastView, &gView)) {
            lastView = gView;
            logLine("[cam] overlay viewport %ldx%ld at (%ld,%ld) on %ldx%ld output; lens ratio %.5f",
                    gView.right - gView.left, gView.bottom - gView.top, gView.left, gView.top,
                    gOutputView.right, gOutputView.bottom, cs.c.px / cs.c.py);
        }
#endif

        {
            static uint64_t lastHeadLog = 0;
            if ((trigger::live().keyHeld || trigger::cfg().showDebug) && nowUs-lastHeadLog>=1000000) {
                lastHeadLog=nowUs;
                const auto& probe=trigger::live().head;
                logLine("[trigger-head] %s; range=%.1fm gap=%.4fm poseAge=%.1fms radius=%.3fpx offset=%.3fpx target=%d bone=%d dwell=%d/%dms limit=%dm gate=%s",
                        probe.reason,probe.range,probe.gap,probe.ageMs,probe.radiusPx,probe.offsetPx,
                        int(trigger::live().target),trigger::live().bone,trigger::live().heldMs,trigger::cfg().delayMs,trigger::cfg().maxDistM,
                        trigger::live().shotGate);
            }
            static std::string lastRxSeen;
            if (trigger::cfg().showDebug && trigger::live().lastRx != lastRxSeen) {
                lastRxSeen = trigger::live().lastRx;
                if (!lastRxSeen.empty()) logLine("[trg] rx: %s", lastRxSeen.c_str());
            }
        }

#ifndef HIRSCHGANGWARE_NO_DIAG
        gDzDbgBones.clear();
        if (gSettings.dzBoneIds && !snap.dbgBones.empty()) {
            const float w = float(gView.right - gView.left), h = float(gView.bottom - gView.top);
            for (int i = 0; i < int(snap.dbgBones.size()); ++i) {
                const Vec3& b = snap.dbgBones[i];
                float sx, sy;
                if (!std::isfinite(b.x) || !dz::toScreen(view, b, w, h, sx, sy)) continue;
                gDzDbgBones.push_back({{LONG(gView.left + sx), LONG(gView.top + sy)}, i});
            }
            static ULONGLONG lastBoneLog = 0;
            const ULONGLONG t = GetTickCount64();
            if (t - lastBoneLog >= 2000) {
                const Vec3& p0 = snap.dbgBones[0];
                logLine("[log] bones: kind %d, %zu read, %zu on-screen, bone0 %.2f %.2f %.2f", snap.dbgKind,
                        snap.dbgBones.size(), gDzDbgBones.size(), p0.x, p0.y, p0.z);
                const auto entity = std::find_if(snap.ents.begin(), snap.ents.end(),
                    [&](const auto& entry) { return entry.ptr == snap.dbgEntity; });
                const auto box = std::find_if(gBoxes.begin(), gBoxes.end(),
                    [&](const auto& entry) { return entry.id == snap.dbgEntity; });
                if (entity != snap.ents.end() && entity->hasBones && box != gBoxes.end()) {
                    logLine("[pose-reference] kind=%d range=%.1f poseUs=%llu rootUs=%llu cameraUs=%llu lens=%.5f,%.5f",
                            entity->kind, box->dist, static_cast<unsigned long long>(entity->jointsUs),
                            static_cast<unsigned long long>(entity->rootUs), static_cast<unsigned long long>(cs.tUs),
                            cs.c.px, cs.c.py);
                    if (snap.dbgTransform) {
                        const auto& m = *snap.dbgTransform;
                        logLine("[pose-reference] transform %.5f %.5f %.5f / %.5f %.5f %.5f / %.5f %.5f %.5f / %.5f %.5f %.5f",
                                m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11]);
                    }
                    const int* indices = entity->kind == 1 ? dz::kBonePlayer : dz::kBoneInfected;
                    for (const int joint : {DJ_Head, DJ_Pelvis, DJ_LHip, DJ_RHip, DJ_LKnee, DJ_RKnee, DJ_LFoot, DJ_RFoot}) {
                        const Vec3 raw = entity->joints[joint];
                        const POINT pixel = box->skel.pt[joint];
                        logLine("[pose-reference] joint=%d index=%d world=%.4f,%.4f,%.4f projected=%d pixel=%ld,%ld",
                                joint, indices[joint], raw.x, raw.y, raw.z, int(box->skel.ok[joint]), pixel.x, pixel.y);
                    }
                }
                lastBoneLog = t;
            }
        }
#endif
    } else {
        if (!holdingVisual) {
            gBoxes.clear();
            gDzLootPts.clear();
            gDzVisualProjection = {};
        }
        gDzTriggerRegions.clear();
        gDzLeadMarker.reset();
        gDzLeadTarget = 0;
#ifndef HIRSCHGANGWARE_NO_DIAG
        gDzDbgBones.clear();
#endif
        trigger::update({}, 0.f, 0.f, 0);
        trigger::live().head = {};
        trigger::live().head.reason = "camera unavailable";
        static std::string lastRxSeen2;
        if (trigger::cfg().showDebug && trigger::live().lastRx != lastRxSeen2) {
            lastRxSeen2 = trigger::live().lastRx;
            if (!lastRxSeen2.empty()) logLine("[trg] rx: %s", lastRxSeen2.c_str());
        }
    }
    // Control uses the same measured camera as the click decision. Visual
    // extrapolation is confined to the overlay.
    const auto& controlCamera = cs;
    const uint64_t controlNow = qpcUs();
    const bool controlWorld = snap.world && controlCamera.world == snap.world;
    if(haveViewport && controlWorld && dayz_camera::validLens(controlCamera.c) &&
       dayz_camera::fresh(controlCamera.tUs,controlNow,35000))updateAimAssist(snap,controlCamera);
    else {
        aim_assist::runtime().engine.suspend("CAMERA INVALID/STALE");
        aim_assist::runtime().outputStatus="no movement pending";aim_assist::runtime().cameraAt=0;
        if(!controlWorld || !haveViewport)gDzAssistDrawRadiusPx=0;
        if((aim_assist::runtime().calibration.running() || aim_assist::runtime().calibrationStart) &&
           aim_assist::calibrationSourceLost(controlNow,controlCamera.tUs,controlWorld && haveViewport)){
            logLine("[assist-setup] Cancelled: sustained camera/world loss (sameWorld=%d ageMs=%.1f)",int(controlWorld),
                controlCamera.tUs && controlNow>=controlCamera.tUs?double(controlNow-controlCamera.tUs)/1000.:-1.);
            aim_assist::runtime().calibration.cancel();aim_assist::runtime().calibrationStart=false;trigger::endMotionSetup(false);
        }
    }
    static ULONGLONG lastFps = GetTickCount64();
    static int frames = 0;
    ++frames;
    const ULONGLONG now = GetTickCount64();
    if (now - lastFps >= 1000) {
        gFps = int(frames * 1000 / (now - lastFps));
        frames = 0;
        lastFps = now;
    }
#ifndef HIRSCHGANGWARE_NO_DIAG
    if (gWantPoseTrace) traceOverlayPose(snap, cs, holdingVisual, gotCam);
    static ULONGLONG lastRlog = lastFps;
    static unsigned projectionMisses = 0, heldVisualFrames = 0, entityTableMisses = 0, peakAgeUs = 0;
    projectionMisses += !gotCam;
    heldVisualFrames += holdingVisual;
    entityTableMisses += missingWorldDrawables;
    if (gotCam) peakAgeUs = std::max(peakAgeUs, unsigned(nowUs - cs.tUs));
    if (now - lastRlog >= 2000) {
        logLine("[log] render: %d fps, cam %.2f ms, paint %.2f ms, %d boxes; projection misses=%u entity-table misses=%u visual holds=%u peak age=%.2f ms regions=%u",
                gFps, gDzCamMs.load(), gPaintMs, int(gBoxes.size()), projectionMisses, entityTableMisses, heldVisualFrames,
                peakAgeUs / 1000.0, trigger::live().regionCount);
        logLine("[frame] captured=%zu projected=%zu invalidPosition=%zu outOfRange=%zu offscreen=%zu pointMarkers=%zu rejectedLegPoints=%zu",
                snap.ents.size(), gBoxes.size(), frameCounts.invalidPosition, frameCounts.outOfRange,
                frameCounts.offscreen, frameCounts.projectedMarkers, frameCounts.rejectedLegPoints);
        projectionMisses = heldVisualFrames = entityTableMisses = peakAgeUs = 0;
        lastRlog = now;
    }
#endif
    return true;
}

bool updateFrame(const char*& stage, int& count) {
    gBoxes.clear();
    stage = "game window not focused (overlay hidden)";
    if (!gDma && !placeOverlay()) return true;
    return updateDayz(stage, count);
}

struct BackBuffer {
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    int w = 0, h = 0;
    void release() {
        if (!dc) return;
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        dc = nullptr;
        w = h = 0;
    }
} gBack;

class GdiCanvas final : public Canvas {
public:
    explicit GdiCanvas(HDC dc) : dc_(dc) {
        SetBkMode(dc_, TRANSPARENT);
        oldBrush_ = SelectObject(dc_, GetStockObject(NULL_BRUSH));
        oldPen_ = SelectObject(dc_, GetStockObject(WHITE_PEN));
    }
    ~GdiCanvas() override {
        SelectObject(dc_, oldPen_);
        SelectObject(dc_, oldBrush_);
        for (const auto& p : pens_) DeleteObject(p.second);
        for (const auto& b : brushes_) DeleteObject(b.second);
        for (const auto& f : fonts_) DeleteObject(f.second);
    }
    void pen(COLORREF c, int width) override {
        const uint64_t key = (uint64_t(width) << 32) | c;
        auto it = pens_.find(key);
        if (it == pens_.end()) it = pens_.emplace(key, CreatePen(PS_SOLID, width, c)).first;
        SelectObject(dc_, it->second);
    }
    void line(int x0, int y0, int x1, int y1) override {
        MoveToEx(dc_, x0, y0, nullptr);
        LineTo(dc_, x1, y1);
    }
    void rect(int l, int t, int r, int b) override { Rectangle(dc_, l, t, r, b); }
    void ellipse(int l, int t, int r, int b) override { Ellipse(dc_, l, t, r, b); }
    void roundRect(int l, int t, int r, int b, int cw, int ch) override { RoundRect(dc_, l, t, r, b, cw, ch); }
    void polyline(const POINT* p, int n) override { Polyline(dc_, p, n); }
    void fill(const RECT& r, COLORREF c) override {
        auto it = brushes_.find(c);
        if (it == brushes_.end()) it = brushes_.emplace(c, CreateSolidBrush(c)).first;
        FillRect(dc_, &r, it->second);
    }
    HFONT fontFor(int size) {
        const int px = size > 0 ? size : 13;
        auto it = fonts_.find(px);
        if (it == fonts_.end())
            it = fonts_.emplace(px, CreateFontA(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Segoe UI")).first;
        return it->second;
    }
    void text(const char* s, const RECT& r, COLORREF c, UINT dt, int size = 0) override {
        SelectObject(dc_, fontFor(size));
        SetTextColor(dc_, c);
        RECT rr = r;
        DrawTextA(dc_, s, -1, &rr, dt | DT_SINGLELINE | DT_NOCLIP);
    }

private:
    HDC dc_;
    HGDIOBJ oldBrush_, oldPen_;
    std::unordered_map<uint64_t, HPEN> pens_;
    std::unordered_map<COLORREF, HBRUSH> brushes_;
    std::unordered_map<int, HFONT> fonts_;
};

COLORREF dzKindColor(int kind, bool enemy) {
    switch (kind) {
        case 2: return RGB(255, 160, 40);
        case 3: return RGB(210, 180, 110);
        case 4: return RGB(170, 130, 255);
        default: return enemy ? RGB(255, 60, 60) : RGB(60, 220, 120);
    }
}

COLORREF dzLootColor(int cat) { return loot::info(cat).color; }

struct DzPlace {
    float x, z;
    int tier;
    std::string name;
};
const std::vector<DzPlace>& dzPlaces() {
    static std::string loadedFor;
    static int loadedGen = -1;
    static std::vector<DzPlace> places;
    if (loadedFor == gSettings.dzMap && loadedGen == gMapsGen) return places;
    loadedFor = gSettings.dzMap;
    loadedGen = gMapsGen;
    places.clear();
    FILE* f = nullptr;
    if (fopen_s(&f, (exeDir() + "maps\\" + gSettings.dzMap + "_names.txt").c_str(), "r") || !f) return places;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        float x = 0, z = 0;
        char type[32] = {};
        int used = 0;
        if (sscanf_s(line, "%f %f %31s %n", &x, &z, type, unsigned(sizeof type), &used) < 3 || !used) continue;
        std::string name = line + used;
        while (!name.empty() && (name.back() == '\n' || name.back() == '\r' || name.back() == ' ')) name.pop_back();
        if (name.empty()) continue;
        const std::string t = type;
        const int tier = t == "Capital" ? 0 : t == "City" ? 1 : t == "Village" ? 2 : 3;
        places.push_back({x, z, tier, name});
        if (tier == 0)
            for (char& ch : places.back().name) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    }
    std::fclose(f);
    logLine("[*] radar: %zu place names for %s", places.size(), gSettings.dzMap.c_str());
    return places;
}

using DzIcon = const char* const[7];
constexpr DzIcon kIconPerson = {"..###..", "..###..", "...#...", ".#####.", "#.###.#", "..#.#..", ".##.##."};
constexpr DzIcon kIconPaw = {".#.#.#.", ".#.#.#.", ".......", "..###..", ".#####.", ".#####.", "..###.."};
constexpr DzIcon kIconCar = {".......", "..###..", ".#####.", "#######", "#######", ".#...#.", "......."};
constexpr DzIcon kIconLoot[loot::Count] = {
    {"#######", "#..#..#", "#######", "#..#..#", "#..#..#", "#..#..#", "#######"},
    {".......", "......#", "#######", "###.#..", "#...#..", "#......", "......."},
    {".#...#.", "###.###", "###.###", "###.###", "###.###", "###.###", "......."},
    {"..###..", ".#...#.", "#..#..#", "#.###.#", "#..#..#", ".#...#.", "..###.."},
    {"......#", ".....##", "....##.", "...##..", ".###...", "##.....", "#......"},
    {"..##.#.", "..###..", ".#####.", "#######", "#######", ".#####.", "..###.."},
    {"..###..", "..###..", "#######", "#######", "#######", "..###..", "..###.."},
    {".#####.", "#######", "#.....#", "#.....#", "#######", "#######", ".#####."},
    {"...#...", "...#...", "..###..", ".#####.", ".#####.", ".#####.", "..###.."},
    {"....#.#", "....###", "...###.", "..###..", ".###...", "###....", ".#....."},
    {".##.##.", "#######", "#######", ".#####.", ".#####.", ".#####.", ".#####."},
    {"..###..", ".#...#.", "#######", "#######", "#.###.#", "#.###.#", "#######"},
    {"...#...", ".#####.", ".##.##.", "###.###", ".##.##.", ".#####.", "...#..."},
    {"...#...", "..###..", ".#####.", "#######", ".##.##.", ".##.##.", ".##.##."},
    {"...#...", "...#...", "#######", ".#####.", "..###..", ".##.##.", "#.....#"},
    {"..###..", ".#####.", "#######", "#..#..#", "#######", "#.....#", "#######"},
    {".###...", "#...#..", "#...#..", ".######", "....#.#", "......#", "......."},
    {".......", "..###..", ".#####.", "#######", "#######", ".#...#.", "......."},
    {"...#...", ".#####.", "#..#...", ".#####.", "...#..#", ".#####.", "...#..."},
};

void drawDzIcon(Canvas& cv, const char* const* icon, int cx, int cy, int cell, COLORREF col) {
    const int x0 = cx - 7 * cell / 2, y0 = cy - 7 * cell / 2;
    for (int pass = 0; pass < 2; ++pass) {
        const int o = pass == 0 ? 1 : 0;
        const COLORREF c = pass == 0 ? RGB(1, 1, 1) : col;
        for (int r = 0; r < 7; ++r)
            for (int i = 0; i < 7;) {
                if (icon[r][i] != '#') { ++i; continue; }
                int j = i;
                while (j < 7 && icon[r][j] == '#') ++j;
                cv.fill({x0 + i * cell - o, y0 + r * cell - o, x0 + j * cell + o, y0 + (r + 1) * cell + o}, c);
                i = j;
            }
    }
}

float drawRadarView(Canvas& cv, const RECT& area, const Vec3& c, float R, bool full) {
    const int l = area.left, t = area.top, r = area.right, b = area.bottom;
    const float w = float(r - l), h = float(b - t);
    const float k = std::min(w, h) / 2.f / R;
    const float cx = l + w / 2.f, cy = t + h / 2.f;
    auto sx = [&](float x) { return cx + (x - c.x) * k; };
    auto sy = [&](float z) { return cy - (z - c.z) * k; };
    cv.fill(area, RGB(24, 26, 30));

    const float M = dzMapSize(gSettings.dzMap);
    const float x0 = c.x - w / 2.f / k, x1 = c.x + w / 2.f / k, z0 = c.z - h / 2.f / k, z1 = c.z + h / 2.f / k;
    const float cx0 = std::max(0.f, x0), cx1 = std::min(M, x1), cz0 = std::max(0.f, z0), cz1 = std::min(M, z1);
    if (cx1 > cx0 && cz1 > cz0) {
        const RECT dst{LONG(sx(cx0)), LONG(sy(cz1)), LONG(sx(cx1)), LONG(sy(cz0))};
        const std::string base = dzMapBase(gSettings.dzMap);
        if (!cv.image(base + ".png", cx0 / M, (M - cz1) / M, cx1 / M, (M - cz0) / M, dst, full ? 1.f : 0.85f))
            cv.image(base + ".jpg", cx0 / M, (M - cz1) / M, cx1 / M, (M - cz0) / M, dst, full ? 1.f : 0.85f);
    }

    if (full) {
        const float step = R > 400 ? 1000.f : 100.f;
        cv.pen(RGB(90, 95, 105), 1);
        for (float gx = std::ceil(x0 / step) * step; gx <= x1; gx += step) {
            const int px = int(sx(gx));
            cv.line(px, t, px, b);
            char lab[16];
            std::snprintf(lab, sizeof lab, step >= 1000 ? "%02.0f" : "%03.0f", gx / 100.f / (step >= 1000 ? 10.f : 1.f));
            cv.text(lab, {px + 3, b - 18, px + 60, b - 2}, RGB(170, 175, 185), DT_LEFT | DT_TOP);
        }
        for (float gz = std::ceil(z0 / step) * step; gz <= z1; gz += step) {
            const int py = int(sy(gz));
            cv.line(l, py, r, py);
            char lab[16];
            std::snprintf(lab, sizeof lab, step >= 1000 ? "%02.0f" : "%03.0f", (M - gz) / 100.f / (step >= 1000 ? 10.f : 1.f));
            cv.text(lab, {r - 40, py + 2, r - 2, py + 18}, RGB(170, 175, 185), DT_LEFT | DT_TOP);
        }
    } else {
        cv.pen(RGB(70, 75, 85), 1);
        cv.ellipse(int(cx - w / 4.f), int(cy - h / 4.f), int(cx + w / 4.f), int(cy + h / 4.f));
        cv.line(int(cx), t, int(cx), b);
        cv.line(l, int(cy), r, int(cy));
    }
    {
        const int maxTier = full ? (R <= 1200 ? 3 : R <= 4000 ? 2 : 1) : (R <= 600 ? 2 : 1);
        static const COLORREF kTierCol[] = {RGB(255, 255, 255), RGB(250, 245, 225), RGB(215, 215, 205), RGB(170, 190, 205)};
        for (const DzPlace& p : dzPlaces()) {
            if (p.tier > maxTier) continue;
            const int px = int(sx(p.x)), py = int(sy(p.z));
            if (px < l + 4 || px > r - 4 || py < t + 18 || py > b - 18) continue;
            const RECT box{px - 150, py - 8, px + 150, py + 8};
            cv.text(p.name.c_str(), {box.left + 1, box.top + 1, box.right + 1, box.bottom + 1}, RGB(1, 1, 1), DT_CENTER | DT_TOP);
            cv.text(p.name.c_str(), box, kTierCol[p.tier], DT_CENTER | DT_TOP);
        }
    }

    cv.pen(RGB(120, 125, 140), 1);
    cv.rect(l, t, r, b);
    cv.text("N", {l, t + 2, r, t + 18}, RGB(230, 230, 230), DT_CENTER | DT_TOP);

    const Vec3& me = gDzRadar.me;
    const float scale = std::clamp(gSettings.dzRadarMarker, 0.5f, 2.5f);
    const int entCell = std::max(1, int((full ? 2.f : 1.5f) * scale + 0.5f));
    const int lootCell = std::max(1, int((full ? 1.5f : 1.f) * scale + 0.5f));
    auto layer = [](int kind) { return kind >= 10 ? 0 : kind >= 3 ? 1 : kind == 2 ? 2 : 3; };
    for (int pass = 0; pass < 4; ++pass)
    for (const RadarPt& p : gDzRadar.pts) {
        if (layer(p.kind) != pass) continue;
        if ((p.kind == 2 && !gSettings.dzInfected) || (p.kind == 4 && !gSettings.dzVehicles)) continue;
        const int px = int(sx(p.x)), py = int(sy(p.z));
        const bool loot = p.kind >= 10;
        if (loot && !::loot::mapVisible(gSettings.dzLoot, gSettings.dzLootCats, gSettings.radarStashLootMask(),
                                      p.kind - 10, p.name ? *p.name : std::string(), gSettings.dzHighValues)) continue;
        const COLORREF col = loot ? dzLootColor(p.kind - 10) : dzKindColor(p.kind, !(p.name && friends::contains(*p.name)));
        int hs = 0;
        if (loot) {
            const bool highlighted = p.kind == 10 + LC_Rare || ::loot::shown(gSettings.radarStashLootMask(), p.kind - 10);
            const int cell = highlighted ? entCell : lootCell;
            hs = 7 * cell / 2 + 1;
            if (px - hs < l || px + hs >= r || py - hs < t || py + hs >= b) continue;
            static constexpr DzIcon bitcoinIcon{".#.#...", ".#####.", ".#.#..#", ".#####.", ".#.#..#", ".#####.", ".#.#..."};
            const bool bitcoin = p.kind == 10 + ::loot::HighValue && p.name && ::loot::bitcoin(*p.name);
            drawDzIcon(cv, bitcoin ? bitcoinIcon : kIconLoot[std::clamp(p.kind - 10, 0, ::loot::Count - 1)], px, py, cell, col);
        } else {
            const int s = std::max(2, (full ? 2 : 1) * entCell + 1);
            const int w2 = p.kind == 4 ? s + 2 : s;
            hs = w2 + 2;
            if (px - hs < l || px + hs >= r || py - hs < t || py + hs >= b) continue;
            cv.fill({px - w2 - 1, py - s - 1, px + w2 + 1, py + s + 1}, RGB(8, 9, 11));
            cv.fill({px - w2, py - s, px + w2, py + s}, col);
            if (p.kind == 1) cv.fill({px - 1, py - 1, px + 1, py + 1}, RGB(248, 248, 250));
        }
        if (!gSettings.dzRadarNames || !p.name) continue;
        const float d = std::sqrt((p.x - me.x) * (p.x - me.x) + (p.z - me.z) * (p.z - me.z));
        const bool label = loot ? (p.kind == 10 + LC_Rare || ::loot::shown(gSettings.radarStashLootMask(), p.kind - 10) ||
                                  d <= float(std::max(25, gSettings.dzRadarLootLabel))) : p.kind != 2;
        if (!label) continue;
        char txt[96];
        if (loot) std::snprintf(txt, sizeof txt, "%s", p.name->c_str());
        else std::snprintf(txt, sizeof txt, "%s  %.0fm", p.name->empty() ? "?" : p.name->c_str(), d);
        const int tw = int(std::strlen(txt)) * 6 + 8;
        const RECT bg{px + hs + 3, py - 7, px + hs + 3 + tw, py + 8};
        cv.fill({bg.left, bg.top, bg.right, bg.bottom}, RGB(14, 16, 20));
        cv.text(txt, {bg.left + 3, bg.top - 1, bg.right, bg.bottom}, col, DT_LEFT | DT_TOP, 11);
    }

    float fx = gDzRadar.fwd.x, fz = gDzRadar.fwd.z;
    const float fl = std::sqrt(fx * fx + fz * fz);
    const float ax = sx(me.x), ay = sy(me.z), as = full ? 2.f : 1.f;
    if (fl > 1e-3f && ax > l && ax < r && ay > t && ay < b) {
        fx /= fl;
        fz /= fl;
        const POINT tip{LONG(ax + fx * 12 * as), LONG(ay - fz * 12 * as)};
        const POINT lw{LONG(ax - (fx * 6 + fz * 6) * as), LONG(ay + (fz * 6 - fx * 6) * as)};
        const POINT rw{LONG(ax - (fx * 6 - fz * 6) * as), LONG(ay + (fz * 6 + fx * 6) * as)};
        const POINT arrow[4] = {lw, tip, rw, lw};
        cv.pen(RGB(1, 1, 1), 4);
        cv.polyline(arrow, 4);
        cv.pen(RGB(255, 255, 255), 2);
        cv.polyline(arrow, 4);
    }
    if (!gDzMeNameDraw.empty() && ax > l && ax < r && ay > t && ay < b && false) {
        const LONG tx = LONG(ax + 14 * as), ty = LONG(ay - 8);
        cv.text(gDzMeNameDraw.c_str(), {tx + 1, ty + 1, tx + 301, ty + 17}, RGB(1, 1, 1), DT_LEFT | DT_TOP);
        cv.text(gDzMeNameDraw.c_str(), {tx, ty, tx + 300, ty + 16}, RGB(255, 255, 255), DT_LEFT | DT_TOP);
    }
    return k;
}

void drawDzRadar(Canvas& cv) {
    const int S = std::clamp(gSettings.dzRadarSize, 110, 900);
    const RECT area{gOutputView.right - S - 16, gOutputView.top + 16, gOutputView.right - 16, gOutputView.top + 16 + S};
    drawRadarView(cv, area, gDzRadar.me, float(std::max(25, gSettings.dzRadarRange)), false);
    char scale[32];
    std::snprintf(scale, sizeof scale, "%dm", std::max(25, gSettings.dzRadarRange));
    cv.text(scale, {area.left + 5, area.bottom - 18, area.left + 120, area.bottom - 2}, RGB(200, 200, 200), DT_LEFT | DT_TOP);
}

void drawScene(Canvas& cv) {
    const clutch::Policy policy{clutch::runtime().active, gSettings.clutch.realBonesOnly};
    if (policy.extras() && gDma && !gFull) {
        cv.pen(RGB(70, 70, 70), 1);
        cv.rect(gView.left, gView.top, gView.right, gView.bottom);
    }
    if (policy.extras() && gSettings.fps) {
        char fps[24];
        std::snprintf(fps, sizeof fps, "%d FPS", gFps);
        cv.text(fps, {gOutputView.left + 7, gOutputView.top + 7, gOutputView.right, gOutputView.top + 27}, RGB(1, 1, 1), DT_LEFT | DT_TOP);
        cv.text(fps, {gOutputView.left + 6, gOutputView.top + 6, gOutputView.right, gOutputView.top + 26}, RGB(255, 220, 80), DT_LEFT | DT_TOP);
    }
    for (const auto& b : gBoxes) {
        const Skeleton& s = b.skel;
        const auto present = [&](int joint) { return s.ok[joint] ? joint : -1; };
        const auto leg = [&](int hip) {
            return overlay_skeleton::upperLeg(present(DJ_Pelvis), present(DJ_Spine), present(hip));
        };
        const auto left = leg(DJ_LHip), right = leg(DJ_RHip);
        const bool realBones = hasProjectedSkeleton(s);
        if (!policy.entity(b.kind, realBones)) continue;
        const COLORREF col = b.kind == 1 && b.enemy ? gSettings.enemyColor : dzKindColor(b.kind, b.enemy);
        const auto caption = [&](const char* text, const RECT& bounds, UINT align) {
            for (const POINT offset : {POINT{-1, 0}, POINT{1, 0}, POINT{0, -1}, POINT{0, 1}}) {
                const RECT edge{bounds.left + offset.x, bounds.top + offset.y, bounds.right + offset.x, bounds.bottom + offset.y};
                cv.text(text, edge, RGB(1, 1, 1), align);
            }
            cv.text(text, bounds, col, align);
        };
        const int l = int(b.x), t = int(b.y), r = int(b.x + b.w), btm = int(b.y + b.h);
        const auto& opt = gSettings;
        if (b.kind >= 3) {
            cv.pen(RGB(1, 1, 1), 3);
            cv.rect(l, t, r, btm);
            cv.pen(col, 1);
            cv.rect(l, t, r, btm);
            if (opt.names) caption(b.e.name.c_str(), {l - 80, t - 16, r + 80, t - 1}, DT_CENTER | DT_BOTTOM);
            if (opt.info) {
                char info[16];
                std::snprintf(info, sizeof info, "%.0fm", b.dist);
                caption(info, {l - 80, btm + 1, r + 80, btm + 16}, DT_CENTER | DT_TOP);
            }
            continue;
        }

        auto outlined = [&](auto&& draw) {
            cv.pen(RGB(1, 1, 1), 3);
            draw();
            cv.pen(col, 1);
            draw();
        };
        if (policy.extras() && opt.box) outlined([&] { cv.rect(l, t, r, btm); });
        if (policy.positionMarker(opt.skeleton, realBones)) outlined([&] {
            const int x = l + (r - l) / 2, y = b.positionOnly ? t + 3 : btm - 3;
            cv.ellipse(x - 3, y - 3, x + 3, y + 3);
        });
        if (policy.skeleton(opt.skeleton) && realBones) {
            outlined([&] {
                for (const auto& bone : dz::kDzSkelBones) {
                    if (!s.ok[bone.first] || !s.ok[bone.second]) continue;
                    cv.line(s.pt[bone.first].x, s.pt[bone.first].y, s.pt[bone.second].x, s.pt[bone.second].y);
                }
                for (const auto leg : {left, right}) {
                    if (leg.valid()) cv.line(s.pt[leg.base].x, s.pt[leg.base].y, s.pt[leg.thigh].x, s.pt[leg.thigh].y);
                }
            });
            if (s.head.valid && s.ok[DJ_Head]) {
                cv.pen(col,1);
                cv.ellipseF(s.head.x,s.head.y,s.head.rx,s.head.ry);
            }
        }

        if (!policy.extras()) {
            // Clutch keeps a compact distance label, independent of normal Info.
            if (std::isfinite(b.dist) && b.dist >= 0) {
                char distance[24];
                std::snprintf(distance, sizeof distance, "%.0fm", b.dist);
                caption(distance, {l - 40, btm + 1, r + 40, btm + 16}, DT_CENTER | DT_TOP);
            }
            continue;
        }
        if (opt.names) caption(b.e.name.c_str(), {l - 80, t - 16, r + 80, t - 1}, DT_CENTER | DT_BOTTOM);
        if (opt.info) {
            char info[64];
            std::snprintf(info, sizeof info, b.weapon.empty() ? "%.0fm" : "%.0fm  %s", b.dist, b.weapon.c_str());
            caption(info, {l - 80, btm + 1, r + 80, btm + 16}, DT_CENTER | DT_TOP);
        }
        if (opt.dzEspHealth && player_health::valid(b.health)) {
            const auto hp = player_health::label(b.health);
            const int y = btm + (opt.info ? 16 : 1);
            caption(hp.c_str(), {l - 80, y, r + 80, y + 15}, DT_CENTER | DT_TOP);
        }
    }

    const auto drawCrosshair = [&] {
        if (gSettings.crosshair) {
            crosshair::draw(gView, gSettings.crosshairStyle, gSettings.crosshairSize, gSettings.crosshairColor,
                            [&](const RECT& bounds, COLORREF color) { cv.fill(bounds, color); });
        }
    };
    if (!policy.extras()) {
        drawCrosshair();
        return;
    }
    if (gDzLeadMarker && trigger::cfg().leadPreview && trigger::live().keyHeld) {
        cv.pen(RGB(60, 230, 205), 1);
        cv.ellipseF(gDzLeadMarker->x, gDzLeadMarker->y, 4.f, 4.f);
    }
    if(gDma && gSettings.assist.enabled && gSettings.assist.showArea){
        const float radius=float(gDzAssistDrawRadiusPx>0?gDzAssistDrawRadiusPx:gSettings.assist.radiusPx);
        cv.pen(RGB(65,170,155),1);
        cv.ellipseF(crosshair::center(gView.left,gView.right),crosshair::center(gView.top,gView.bottom),
            radius,radius);
    }
    if (trigger::cfg().showRegions) {
        const float cx = crosshair::center(gView.left, gView.right), cy = crosshair::center(gView.top, gView.bottom);
        const auto match = trigger::targetAt(trigger::cfg(), gDzTriggerRegions, cx, cy);
        for (const auto& region : gDzTriggerRegions) {
            if (!(trigger::cfg().hitMask & (1u << region.bone)) || region.regionSize < 3) continue;
            const COLORREF ink = match.candidate == &region ? RGB(90, 255, 150) : RGB(70, 145, 170);
            cv.pen(ink, 1);
            for (unsigned i = 0; i < region.regionSize; ++i) {
                const auto a = region.region[i], b = region.region[(i + 1) % region.regionSize];
                cv.line(int(std::lround(a.x)), int(std::lround(a.y)), int(std::lround(b.x)), int(std::lround(b.y)));
            }
        }
    }
    if (gSettings.dzLoot && !gDzLootPts.empty()) {
        for (const auto& lp : gDzLootPts) {
            const COLORREF lc = dzLootColor(lp.cat);
            const int x = lp.pt.x, y = lp.pt.y, r = lp.cat == LC_Rare ? 6 : 4;
            const POINT d[5] = {{x, y - r}, {x + r, y}, {x, y + r}, {x - r, y}, {x, y - r}};
            cv.pen(RGB(1, 1, 1), 3);
            cv.polyline(d, 5);
            cv.pen(lc, lp.cat == LC_Rare ? 2 : 1);
            cv.polyline(d, 5);
            if (!lp.name.empty())
                cv.text(lp.name.c_str(), {x - 90, y - r - 16, x + 90, y - r - 2}, lc, DT_CENTER | DT_BOTTOM);
            if (gSettings.info) {
                char info[16];
                std::snprintf(info, sizeof info, "%.0fm", lp.dist);
                cv.text(info, {x - 40, y + r + 1, x + 40, y + r + 15}, lc, DT_CENTER | DT_TOP);
            }
        }
    }

    if (gDzRadar.ok && gSettings.dzRadar) drawDzRadar(cv);

#ifndef HIRSCHGANGWARE_NO_DIAG
    if (gSettings.dzBoneIds && !gDzDbgBones.empty()) {
        cv.pen(RGB(0, 255, 255), 1);
        for (const auto& b : gDzDbgBones) {
            cv.ellipse(b.pt.x - 2, b.pt.y - 2, b.pt.x + 2, b.pt.y + 2);
            char num[8];
            std::snprintf(num, sizeof num, "%d", b.idx);
            cv.text(num, {b.pt.x + 3, b.pt.y - 7, b.pt.x + 40, b.pt.y + 8}, RGB(0, 255, 255), DT_LEFT | DT_TOP);
        }
    }
#endif

    drawCrosshair();
    if (gDma && gSettings.fullscreen && gSettings.showAlignmentGuides &&
        gView.right > gView.left && gView.bottom > gView.top) {
        const auto marker = [&](float x, float y, int arm, COLORREF color) {
            const int px = int(std::lround(x)), py = int(std::lround(y));
            cv.pen(RGB(1, 1, 1), 5);
            cv.line(px - arm, py, px + arm, py);
            cv.line(px, py - arm, px, py + arm);
            cv.pen(color, 2);
            cv.line(px - arm, py, px + arm, py);
            cv.line(px, py - arm, px, py + arm);
        };
        const float w = float(gView.right - gView.left), h = float(gView.bottom - gView.top);
        const float cx = crosshair::center(gView.left, gView.right), cy = crosshair::center(gView.top, gView.bottom);
        marker(cx, cy, 16, RGB(255, 120, 240));
        marker(cx - w * 0.4f, cy, 9, RGB(60, 240, 225));
        marker(cx + w * 0.4f, cy, 9, RGB(60, 240, 225));
        marker(cx, cy - h * 0.4f, 9, RGB(60, 240, 225));
        marker(cx, cy + h * 0.4f, 9, RGB(60, 240, 225));
    }
}

void paint(HDC hdc, int w, int h) {
    if (!gBack.dc || gBack.w != w || gBack.h != h) {
        gBack.release();
        gBack.dc = CreateCompatibleDC(hdc);
        gBack.bmp = CreateCompatibleBitmap(hdc, w, h);
        gBack.old = SelectObject(gBack.dc, gBack.bmp);
        gBack.w = w;
        gBack.h = h;
    }
    HDC mem = gBack.dc;
    RECT all{0, 0, w, h};
    HBRUSH key = CreateSolidBrush(kKey);
    FillRect(mem, &all, key);
    DeleteObject(key);
    {
        GdiCanvas cv(mem);
        drawScene(cv);
    }
    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
}

enum class Run { Idle, Attaching, Stopping, Running } gRun = Run::Idle;
unsigned gGen = 0;
std::shared_ptr<std::atomic<bool>> gCancel;
HWND gPanel = nullptr, gCtl = nullptr;
RECT gScreen{};
constexpr UINT WM_ATTACHED = WM_APP + 10;

struct AttachResult {
    unsigned gen = 0;
    std::unique_ptr<Process> proc;
    std::map<uint64_t, int> dzKinds;
    std::map<uint64_t, int> dzLootVts;
    std::string err;
};

constexpr const char* kGameExe = "DayZ_x64.exe";

PanelInfo espInfo() {
    PanelInfo in;
    if (gRun != Run::Running || !gProc) return in;
    in.pid = gProc->pid();
    {
        std::lock_guard<std::mutex> lk(gDzServerMx);
        in.server = gDzServer;
    }
    if (gDma) in.mbps = speed::gLinkMBps;
    return in;
}

void destroyRadarScreen();

void stopEsp() {
    gDzLeadMarker.reset();
    gDzLeadTarget = 0;
    aim_assist::runtime().outputCycle.reset();
    aim_assist::runtime().calibration.cancel();aim_assist::runtime().calibrationStart=false;trigger::endMotionSetup(false);
    aim_assist::runtime().hotkey.cancelBinding();
    aim_assist::runtime().engine.suspend("STOPPED");
    aim_assist::runtime().outputStatus="no movement pending";
    aim_assist::runtime().cameraAt=0;
    gAssistBoneRange.store(0,std::memory_order_relaxed);
    clutch::runtime().cancelBinding();
    gClutchBones.store(false, std::memory_order_relaxed);
    trigger::setRemoteInputNeeded(false);
    trigger::resetRemoteInput();
    if (gRun == Run::Attaching) {
        if (gCancel) *gCancel = true;
        gRun = Run::Stopping;
        logLine("[*] Cancelling attach");
        if (gPanel) InvalidateRect(gPanel, nullptr, FALSE);
        return;
    }
    if (gRun == Run::Stopping) return;
    ++gGen;
    if (gCancel) *gCancel = true;
    gCancel.reset();
    destroyRadarScreen();
    stopDzThread();
    if (trigger::connected()) trigger::disconnectDevice();
    gGpu.reset();
    gGpuFails = 0;
    if (gOverlay) DestroyWindow(gOverlay);
    gOverlay = nullptr;
    gGame = nullptr;
    gProc.reset();
    { std::lock_guard<std::mutex> lk(gDzSnapMx); gDzSnap = DzSnap{}; }
    gDzKinds.clear();
    gDzLootVts.clear();
    gDzLootCat.clear();
    gDzEntHeld.clear();
    gDzItemName.clear();
    gDzRoster.clear();
    gDzUseIdentityRoster = false;
    gDzRosterClient = {};
    gDzEntNetId.clear();
    gDzRadar = DzRadar{};
    {
        std::lock_guard<std::mutex> lock(gDzMapMx);
        gDzMapSeenWorld = 0;
    }
    gDzMapRedetect = true;
    webmap::clear();
    ++gDzEventRevision;
    gDzVisibleEvents.reset();
    ++gDzCorpseMapRevision;
    gDzVisibleCorpses.reset();
    gDzCorpseTracker.clear();
    gDzEntKind.clear();
    gDzEntPos.clear();
    gDzEntVs.clear();
    gDzEntVel.clear();
    gDzEntPosUs.clear();
    gDzEntFwd.clear();
    gDzWebTrackIds.clear();
    gDzWebTrackNetIds.clear();
    gDzEntName.clear();
    gDzEntChain.clear();
    gDzEntJointOfs.clear();
    gDzEntJointUs.clear();
    gDzEntReadUs.clear();
    gDzEntDead.clear();
    { std::lock_guard<std::mutex> lk(gDzCamMx); gDzCamShare = DzCamShare{}; }
    gDzVisualProjection = {};
    gDzAssistDrawRadiusPx = 0;
    gSettings.showAlignmentGuides = false;
    gDzLootVs.clear();
    gDzLootPos.clear();
    gDzLootName.clear();
    gDzLootPts.clear();
    {
        std::lock_guard<std::mutex> lk(gDzLootMx);
        gDzLootList.reset();
        gDzLootEvents.reset();
        gDzLootWorld = gDzLootSlotsPub = 0;
        gDzEventSlots.clear();
        gDzEventSlotsWorld = gDzEventSlotsAt = 0;
    }
    gDzWorld = 0;
    gBoxes.clear();
    gBack.release();
    gFps = 0;
    if (gRun != Run::Idle) logLine("[*] stopped");
    gRun = Run::Idle;
    { std::lock_guard<std::mutex> lk(gDzServerMx); gDzServer.clear(); }
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (!(gGpu && hwnd == gOverlay)) {
                RECT rc;
                GetClientRect(hwnd, &rc);
                paint(hdc, rc.right, rc.bottom);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CLOSE: stopEsp(); return 0;
#ifndef HIRSCHGANGWARE_NO_DIAG
        case WM_DISPLAYCHANGE: logLine("[log] display change: %ux%u", LOWORD(lp), HIWORD(lp)); break;
        case WM_DPICHANGED: logLine("[log] window moved to a monitor with dpi %u", LOWORD(wp)); break;
#endif
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

ULONGLONG gRadarTick = 0;

constexpr ULONGLONG kSaveDelayMs = 500;
ULONGLONG gSaveDue = 0;
void saveSettingsSoon() { gSaveDue = GetTickCount64() + kSaveDelayMs; }
void flushSettings(bool now = false) {
    if (!gSaveDue || (!now && GetTickCount64() < gSaveDue)) return;
    gSaveDue = 0;
    saveSettings(gSettings);
}

void destroyRadarScreen() { radar::destroy(); }

#ifndef HIRSCHGANGWARE_NO_DIAG
const bool gRadarLogWired = [] {
    radar::setLog([](const char* s) { logLine("%s", s); });
    mapdl::setLog([](const char* s) { logLine("%s", s); });
    return true;
}();
#endif

void syncRadarScreen() {
    static bool f8Was = false;
    const bool f8 = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
    if (f8 && !f8Was) {
        gSettings.dzRadarScreen = !gSettings.dzRadarScreen;
        saveSettings(gSettings);
        if (gPanel) InvalidateRect(gPanel, nullptr, FALSE);
    }
    f8Was = f8;

    dzMapDownloads();

    {
        std::string detected;
        {
            std::lock_guard<std::mutex> lk(gDzMapMx);
            detected.swap(gDzMapDetected);
        }
        if (!detected.empty() && gSettings.dzMapAuto && gSettings.dzMap != detected) {
            gSettings.dzMap = detected;
            ++gDzEventRevision;
            gDzVisibleCorpses.reset();
            gDzVisibleEvents.reset();
            saveSettings(gSettings);
        }
    }

    const bool wantShow = gSettings.dzRadarScreen;
    if (!wantShow && !radar::visible()) return;
    if (wantShow && radar::visible()) {
        const ULONGLONG now = GetTickCount64();
        if (now - gRadarTick < 33) return;
        gRadarTick = now;
    }

    RECT tgt{};
    const RECT* ptgt = nullptr;
    for (const auto& d : listDisplays())
        if (!EqualRect(&d.rc, &gScreen)) {
            tgt = d.rc;
            ptgt = &tgt;
            break;
        }

    radar::Frame fr;
    fr.events = gDzVisibleEvents;
    fr.corpses = gDzVisibleCorpses;
    fr.ok = gDzRadar.ok;
    if (fr.ok) {
        fr.meX = gDzRadar.me.x;
        fr.meZ = gDzRadar.me.z;
        fr.fwdX = gDzRadar.fwd.x;
        fr.fwdZ = gDzRadar.fwd.z;
        fr.meName = gDzMeNameDraw;
        fr.meHealth = gDzRadarSnap.meHealth;
        fr.mapBase = dzMapBase(gSettings.dzMap);
        fr.mapSize = dzMapSize(gSettings.dzMap);
        const Vec3& me = gDzRadar.me;

        static const COLORREF kTierCol[] = {RGB(255, 255, 255), RGB(250, 245, 225), RGB(215, 215, 205), RGB(170, 190, 205)};
        for (const DzPlace& p : dzPlaces()) fr.places.push_back({p.x, p.z, p.tier, kTierCol[p.tier], p.name});

        for (const RadarPt& p : gDzRadar.pts) {
            const bool isLoot = p.kind >= 10;
            radar::Dot dot;
            dot.x = p.x;
            dot.z = p.z;
            if (isLoot) {
                dot.icon = radar::Icon::Loot;
                dot.cat = p.kind - 10;
            } else {
                dot.color = dzKindColor(p.kind, !(p.name && friends::contains(*p.name)));
                dot.fwdX = p.fwdX;
                dot.fwdZ = p.fwdZ;
                switch (p.kind) {
                    case 2: dot.icon = radar::Icon::Infected; break;
                    case 3: dot.icon = radar::Icon::Animal; break;
                    case 4: dot.icon = radar::Icon::Vehicle; break;
                    default: dot.icon = radar::Icon::Survivor; break;
                }
            }
            if (p.name && !(isLoot ? p.name->empty() : p.kind == 2)) {
                char txt[160];
                if (isLoot) {
                    std::snprintf(txt, sizeof txt, "%s", p.name->c_str());
                } else {
                    const float d = std::sqrt((p.x - me.x) * (p.x - me.x) + (p.z - me.z) * (p.z - me.z));
                    const bool held = p.held && !p.held->empty() && gSettings.dzHeld;
                    std::snprintf(txt, sizeof txt, held ? "%s  %.0fm\n%s" : "%s  %.0fm", p.name->empty() ? "?" : p.name->c_str(), d,
                                  held ? p.held->c_str() : "");
                }
                dot.label = txt;
            }
            if (p.kind == 1) dot.health = p.health;
            if (!isLoot && p.name) dot.name = *p.name;
            fr.dots.push_back(std::move(dot));
        }

        if (gDzOnlineDraw) {
            std::unordered_map<std::string, float> nearby;
            for (const RadarPt& p : gDzRadar.pts)
                if (p.kind == 1 && p.name && !p.name->empty()) {
                    const float d = std::sqrt((p.x - me.x) * (p.x - me.x) + (p.z - me.z) * (p.z - me.z));
                    const auto it = nearby.find(*p.name);
                    if (it == nearby.end() || d < it->second) nearby[*p.name] = d;
                }
            for (const std::string& nm : *gDzOnlineDraw) {
                const auto it = nearby.find(nm);
                fr.online.push_back({nm, it != nearby.end() ? it->second : -1.f, nm == fr.meName});
            }
        }
    }

    radar::Config cfg;
    cfg.webmap = gSettings.webmap;
    cfg.events = gSettings.dzRadarEvents;
    cfg.corpses = gSettings.dzRadarCorpses;
    cfg.health = gSettings.dzRadarHealth;
    cfg.healthStatus = gDzRadarSnap.healthStatus;
    cfg.loot = gSettings.dzLoot;
    cfg.lootMask = gSettings.dzLootCats & loot::kAll;
    cfg.stashLootMask = gSettings.dzRadarStashLoot;
    cfg.stashLootEnabled = gSettings.dzRadarStashLootEnabled;
    cfg.highValues = gSettings.dzHighValues;
    cfg.filter = loot::filter();
    cfg.headings = gSettings.dzRadarHeadings;
    cfg.headingLen = gSettings.dzRadarHeadingLen;
    cfg.esp.skeleton = gSettings.skeleton;
    cfg.esp.clutch = gSettings.clutch;
    cfg.esp.assist = gSettings.assist;
    cfg.esp.clutchActive = clutch::runtime().active;
    cfg.esp.clutchReady = clutch::runtime().ready;
    cfg.esp.clutchBinding = clutch::runtime().binding;
    const auto& clutchInput = clutch::runtime().lastInput();
    cfg.esp.clutchOverLan = clutchInput.pid && clutchInput.transport == dma_keyboard::Transport::Lan;
    if (cfg.esp.clutchOverLan && clutch::bindable(gSettings.clutch.key)) {
        const auto key = unsigned(gSettings.clutch.key);
        cfg.esp.clutchKeyHeld = dma_keyboard::down(clutchInput.bits, key);
        cfg.esp.clutchEdges = clutchInput.edges[key];
    }
    cfg.esp.box = gSettings.box;
    cfg.esp.names = gSettings.names;
    cfg.esp.distance = gSettings.info;
    cfg.esp.fps = gSettings.fps;
    cfg.esp.uncapped = gSettings.uncapped;
    cfg.esp.held = gSettings.dzHeld;
    cfg.esp.health = gSettings.dzEspHealth;
    cfg.esp.valuables = gSettings.dzLootValuables;
    cfg.esp.minimap = gSettings.dzRadar;
    cfg.esp.minimapSize = gSettings.dzRadarSize;
    cfg.esp.range = gSettings.dzRange;
    cfg.esp.crosshair = gSettings.crosshair;
    cfg.esp.crosshairSize = gSettings.crosshairSize;
    cfg.esp.crosshairStyle = gSettings.crosshairStyle;
    cfg.esp.crosshairColor = gSettings.crosshairColor;
    cfg.esp.videoAlignment = gSettings.videoAlignment;
    cfg.esp.fullscreenDma = gDma && gFull;
    cfg.esp.showAlignmentGuides = gSettings.showAlignmentGuides;
    cfg.esp.enemyColor = gSettings.enemyColor;
    cfg.animals = gSettings.dzAnimals;
    cfg.vehicles = gSettings.dzVehicles;
    cfg.infected = gSettings.dzInfected;
    cfg.names = gSettings.dzRadarNames;
    cfg.lootLabelRange = gSettings.dzRadarLootLabel;
    cfg.markerScale = gSettings.dzRadarMarker;
    cfg.sideOpen = gSettings.dzSideOpen;
    cfg.menuOpen = gSettings.dzMenu;
    cfg.mapAuto = gSettings.dzMapAuto;
    cfg.map = gSettings.dzMap;
    cfg.mapTopo = gSettings.dzMapTopo;
    {
        std::lock_guard<std::mutex> lk(gDzMapMx);
        cfg.mapDetected = gDzMapSeen.empty() ? std::string() : mapdl::label(gDzMapSeen);
    }
    cfg.mapHigh = gSettings.dzMapHigh;
    cfg.mapList = radarMapList();
    {
        const mapdl::Status st = mapdl::status();
        cfg.dl.busy = st.busy;
        cfg.dl.label = mapdl::label(st.id);
        cfg.dl.phase = st.phase;
        cfg.dl.done = st.done;
        cfg.dl.total = st.total;
        cfg.dl.mbps = float(st.mbps);
        if (st.id == gSettings.dzMap && st.topo == gSettings.dzMapTopo) cfg.dl.error = st.error;
    }

    bool want = wantShow;
    int zoom = std::max(25, gSettings.dzRadarZoom);
    if (!radar::sync(want, zoom, cfg, fr, ptgt)) {
        gSettings.dzRadarScreen = false;
        saveSettings(gSettings);
        if (gPanel) InvalidateRect(gPanel, nullptr, FALSE);
        return;
    }
    if (cfg.webmapChanged) {
        gSettings.webmap = cfg.webmap;
        updateWebmapReaders();
        saveSettingsSoon();
    }
    if (cfg.openWebmap) {
        const auto url = "http://127.0.0.1:" + std::to_string(gSettings.webmap.port) + "/";
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    const bool zoomed = zoom != gSettings.dzRadarZoom;
    gSettings.dzRadarZoom = zoom;
    if (zoomed) saveSettingsSoon();
    if (cfg.cancelReq) mapdl::cancel();
    if (!cfg.downloadReq.empty()) dzMapDownloadNow(cfg.downloadReq);
    if (cfg.showSetup && gPanel) {
        ShowWindow(gPanel, SW_RESTORE);
        SetWindowPos(gPanel, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetForegroundWindow(gPanel);
    }
    if (cfg.changed) {
        gSettings.clutch = clutch::validated(cfg.esp.clutch);
        const bool enablingAssistOutput=gSettings.assist.dryRun && !cfg.esp.assist.dryRun;
        gSettings.assist = aim_assist::applyMenuSettings(gSettings.assist,cfg.esp.assist);
        if(enablingAssistOutput){aim_assist::runtime().hotkey.reset();aim_assist::runtime().engine.reset();}
        aim_assist::runtime().hotkey.configure({gSettings.assist.enabled,gSettings.assist.key,clutch::Activation::Hold,false});
        clutch::runtime().configure(gSettings.clutch);
        gSettings.dzLoot = cfg.loot;
        gSettings.dzLootCats = cfg.lootMask;
        gSettings.dzRadarStashLoot = cfg.stashLootMask;
        gSettings.dzRadarStashLootEnabled = cfg.stashLootEnabled;
        gSettings.dzHighValues = cfg.highValues;
        loot::setFilter(cfg.filter);
        const loot::Filter fl = loot::filter();
        gSettings.dzFilterMode = fl.mode;
        gSettings.dzFilterList = loot::serializeList(fl.list);
        gSettings.dzRadarHeadings = cfg.headings;
        gSettings.dzRadarHeadingLen = cfg.headingLen;
        gSettings.skeleton = cfg.esp.skeleton;
        gSettings.box = cfg.esp.box;
        gSettings.names = cfg.esp.names;
        gSettings.info = cfg.esp.distance;
        gSettings.fps = cfg.esp.fps;
        gSettings.uncapped = cfg.esp.uncapped;
        gSettings.dzHeld = cfg.esp.held;
        gSettings.dzLootValuables = cfg.esp.valuables;
        gSettings.dzRadar = cfg.esp.minimap;
        gSettings.dzRadarSize = cfg.esp.minimapSize;
        gSettings.dzRange = cfg.esp.range;
        gSettings.crosshair = cfg.esp.crosshair;
        gSettings.crosshairSize = cfg.esp.crosshairSize;
        gSettings.crosshairStyle = cfg.esp.crosshairStyle;
        gSettings.crosshairColor = cfg.esp.crosshairColor;
        gSettings.videoAlignment = overlay_viewport::validated(cfg.esp.videoAlignment);
        gSettings.showAlignmentGuides = cfg.esp.showAlignmentGuides;
        gSettings.enemyColor = cfg.esp.enemyColor;
        gSettings.dzAnimals = cfg.animals;
        gSettings.dzVehicles = cfg.vehicles;
        gSettings.dzInfected = cfg.infected;
        gSettings.dzRadarNames = cfg.names;
        gSettings.dzRadarEvents = cfg.events;
        gSettings.dzRadarCorpses = cfg.corpses;
        gSettings.dzRadarHealth = cfg.health;
        gSettings.dzEspHealth = cfg.esp.health;
        updateWebmapReaders();
        gSettings.dzRadarLootLabel = cfg.lootLabelRange;
        gSettings.dzRadarMarker = cfg.markerScale;
        gSettings.dzSideOpen = cfg.sideOpen;
        gSettings.dzMenu = cfg.menuOpen;
        if (cfg.mapAuto && !gSettings.dzMapAuto) gDzMapRedetect = true;
        if (gSettings.dzMap != cfg.map || gSettings.dzMapAuto != cfg.mapAuto) {
            ++gDzEventRevision;
            ++gDzCorpseMapRevision;
            gDzVisibleEvents.reset();
            gDzVisibleCorpses.reset();
        }
        gSettings.dzMapAuto = cfg.mapAuto;
        gSettings.dzMap = cfg.map;
        gSettings.dzMapTopo = cfg.mapTopo;
        gSettings.dzMapHigh = cfg.mapHigh;
        saveSettingsSoon();
    }
    if (cfg.esp.clutchCancel) clutch::runtime().cancelBinding();
    if (cfg.esp.clutchBind) {
        aim_assist::runtime().hotkey.cancelBinding();
        aim_assist::runtime().engine.reset();
        trigger::stopCapture();
        clutch::runtime().beginBinding();
    }
    if(cfg.esp.assistCancel) {
        aim_assist::runtime().hotkey.cancelBinding();
        aim_assist::runtime().engine.reset();
    }
    if(cfg.esp.assistBind) {
        if(trigger::capturing())trigger::stopCapture();
        if(clutch::runtime().binding)clutch::runtime().cancelBinding();
        aim_assist::runtime().hotkey.beginBinding();
        aim_assist::runtime().engine.reset();
    }
    if(cfg.esp.assistSetupCancel || cfg.esp.assistSetupReset){
        aim_assist::runtime().calibration.cancel();aim_assist::runtime().calibrationStart=false;
        aim_assist::runtime().resumeLiveAfterSetup=false;
        trigger::endMotionSetup(false);aim_assist::runtime().engine.reset();
    }
    if(cfg.esp.assistSetupReset){
        auto& assist=gSettings.assist;
        auto& runtime=aim_assist::runtime();
        const int slot=assist.setupScoped?aim_assist::activeView(assist,runtime.camera):0;
        if(!assist.setupScoped || (slot>0 && aim_assist::fresh(runtime.cameraAt,qpcUs(),35000))){
            aim_assist::saveView(assist,slot,{});
            assist.dryRun=true;runtime.calibration.reset();saveSettingsSoon();
        }
    }
    if(cfg.esp.assistSetupStart && !cfg.esp.assistSetupReset){
        auto& runtime=aim_assist::runtime();
        runtime.resumeLiveAfterSetup=cfg.esp.assistSetupResumeLive;
        runtime.calibrationStart=true;
    }
    if (wantShow && !want) {
        gSettings.dzRadarScreen = false;
        saveSettings(gSettings);
        if (gPanel) InvalidateRect(gPanel, nullptr, FALSE);
    }
}

void runFrame() {
    if (GetAsyncKeyState(VK_END) & 0x8000) {
        PostMessage(gPanel, WM_CLOSE, 0, 0);
        return;
    }
    const bool uncapped = gSettings.uncapped;
    if (gGpu && !uncapped) gGpu->waitForFrame();
    {
        static uint64_t lastFrameUs = 0;
        const uint64_t nowUs = qpcUs();
        if (lastFrameUs) tel::time(tel::T_FRAME, nowUs - lastFrameUs);
        lastFrameUs = nowUs;
        tel::count(tel::C_FRAMES);
    }
    if (gDma) {
        if (!drawDayzFrame()) return;
    } else if (!update()) {
        logLine("[*] game closed");
        stopEsp();
        return;
    }
    if (gGpu) {
        static bool hadMinimap = false;
        static std::string mapWas;
        if ((hadMinimap && !gSettings.dzRadar) || (hadMinimap && mapWas != gSettings.dzMap)) {
            gGpu->releaseImages();
            logLine("[log] minimap: map image released");
        }
        hadMinimap = gSettings.dzRadar;
        mapWas = gSettings.dzMap;
    }
#ifndef HIRSCHGANGWARE_NO_DIAG
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
#endif
    bool gpuOk = true;
    if (gGpu) {
        Canvas* cv = gGpu->begin(kKey);
        gpuOk = cv != nullptr;
        if (gpuOk) {
            drawScene(*cv);
            gpuOk = gGpu->end();
        }
    } else {
        RECT rc;
        GetClientRect(gOverlay, &rc);
        HDC hdc = GetDC(gOverlay);
        paint(hdc, rc.right, rc.bottom);
        ReleaseDC(gOverlay, hdc);
    }
    ValidateRect(gOverlay, nullptr);
#ifndef HIRSCHGANGWARE_NO_DIAG
    QueryPerformanceCounter(&t1);
#endif
    if (gGpu) {
        const uint64_t p0 = qpcUs();
        gpuOk = gpuOk && gGpu->present(!uncapped);
        tel::time(tel::T_PRESENT, qpcUs() - p0);
        if (!gpuOk) {
            gGpu.reset();
            std::string err;
            if (++gGpuFails <= 3) gGpu = GpuRenderer::create(gOverlay, err);
            logLine(gGpu ? "[!] GPU renderer lost; recreated" : "[!] GPU renderer lost; using GDI (%s)", err.c_str());
        }
    }
#ifndef HIRSCHGANGWARE_NO_DIAG
    const double paintMs = double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(f.QuadPart);
    gPaintMs = gPaintMs * 0.9 + paintMs * 0.1;
    tel::time(tel::T_PAINT, uint64_t(paintMs * 1000.0));
#endif
    {
        static uint64_t lastRadarUs = 0;
        const uint64_t nowUs = qpcUs();
        if (!uncapped || nowUs - lastRadarUs >= 6000) {
            lastRadarUs = nowUs;
            syncRadarScreen();
        }
    }
}

bool createOverlay() {
    const HINSTANCE inst = GetModuleHandleA(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSA wc{};
        wc.lpfnWndProc = wndProc;
        wc.hInstance = inst;
        wc.lpszClassName = "hirschgangware_fullscreen";
        RegisterClassA(&wc);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "hirschgangware_overlay";
        RegisterClassA(&wc);
        registered = true;
    }
    if (gFull) {
        gOverlay = CreateWindowExA(WS_EX_TOPMOST, "hirschgangware_fullscreen", "HirschgangWare - DMA view (END quits)", WS_POPUP | WS_VISIBLE, gScreen.left,
                                   gScreen.top, gScreen.right - gScreen.left, gScreen.bottom - gScreen.top, nullptr, nullptr, inst, nullptr);
        if (gOverlay)
            SetWindowPos(gOverlay, HWND_TOPMOST, gScreen.left, gScreen.top, gScreen.right - gScreen.left, gScreen.bottom - gScreen.top,
                         SWP_NOACTIVATE);
    } else if (gDma) {
        gOverlay = CreateWindowExA(0, "hirschgangware_overlay", "HirschgangWare - DMA view (END quits)", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT,
                                   CW_USEDEFAULT, 1280, 760, nullptr, nullptr, inst, nullptr);
    } else {
        gOverlay = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, "hirschgangware_overlay",
                                   "HirschgangWare", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
        if (gOverlay) SetLayeredWindowAttributes(gOverlay, kKey, 0, LWA_COLORKEY);
    }
    if (!gOverlay) {
        logLine("[-] could not create the window (error %lu)", GetLastError());
        return false;
    }
    if (gDma) logWindow("window created", gOverlay);
    if (gFull) {
        std::string err = "disabled by --gdi";
        if (!gForceGdi) gGpu = GpuRenderer::create(gOverlay, err);
        if (gGpu) logLine("[+] renderer: %s", gGpu->describe().c_str());
        else logLine("[!] renderer: GDI (%s)", err.c_str());
    }
    return true;
}

void startEsp() {
    if (gRun != Run::Idle) return;
    gDma = gSettings.dma;
    gFull = gDma && gSettings.fullscreen;
#ifndef HIRSCHGANGWARE_NO_DIAG
    const EspSettings& o = gSettings;
    logLine("[log] start: %s%s, draw: skeleton=%d box=%d names=%d info=%d fps=%d", gDma ? "DMA" : "this PC", gFull ? " fullscreen" : "",
            o.skeleton, o.box, o.names, o.info, o.fps);
#endif
    if (gFull) {
        const auto displays = listDisplays();
#ifndef HIRSCHGANGWARE_NO_DIAG
        for (const auto& d : displays) {
            DEVMODEA dm{};
            dm.dmSize = sizeof dm;
            const DWORD hz = EnumDisplaySettingsA(d.device.c_str(), ENUM_CURRENT_SETTINGS, &dm) ? dm.dmDisplayFrequency : 0;
            logLine("[log] display %d: %ldx%ld at %ld,%ld @ %lu Hz%s  (%s)", d.number, d.width(), d.height(), d.rc.left, d.rc.top, hz,
                    d.primary ? " (primary)" : "", d.device.c_str());
        }
#endif
        const DisplayInfo* pick = pickDisplay(displays, gSettings);
        if (!pick) {
            logLine("[-] no display to go fullscreen on");
            return;
        }
        gScreen = pick->rc;
        logLine("[+] fullscreen on display %d (%ldx%ld)", pick->number, pick->width(), pick->height());
#ifndef HIRSCHGANGWARE_NO_DIAG
        DEVMODEA pdm{};
        pdm.dmSize = sizeof pdm;
        if (EnumDisplaySettingsA(pick->device.c_str(), ENUM_CURRENT_SETTINGS, &pdm)) {
            std::vector<DWORD> rates;
            DEVMODEA m{};
            m.dmSize = sizeof m;
            for (DWORD i = 0; EnumDisplaySettingsA(pick->device.c_str(), i, &m); ++i)
                if (m.dmPelsWidth == pdm.dmPelsWidth && m.dmPelsHeight == pdm.dmPelsHeight &&
                    std::find(rates.begin(), rates.end(), m.dmDisplayFrequency) == rates.end())
                    rates.push_back(m.dmDisplayFrequency);
            std::sort(rates.begin(), rates.end());
            std::string list;
            for (DWORD r : rates) list += (list.empty() ? "" : ", ") + std::to_string(r);
            logLine("[log] display %d refresh rates at %lux%lu: %s Hz (current %lu)", pick->number, pdm.dmPelsWidth, pdm.dmPelsHeight, list.c_str(),
                    pdm.dmDisplayFrequency);
        }
#endif
    }

    gRun = Run::Attaching;
    const unsigned gen = ++gGen;
    auto cancel = gCancel = std::make_shared<std::atomic<bool>>(false);
    logLine(gDma ? "[*] waiting for DayZ_x64.exe on the target PC over DMA (offline mode, spawned in)"
                 : "[*] waiting for DayZ_x64.exe (offline mode, spawned in)");
    std::thread([gen, cancel, dma = gDma, device = gSettings.device, dmaDir = gSettings.dmaDir, ctl = gCtl] {
        auto res = std::make_unique<AttachResult>();
        res->gen = gen;
        res->proc = dma ? makeDmaProcess(device, dmaDir, true) : makeLocalProcess();
        std::string err;
#ifndef HIRSCHGANGWARE_NO_DIAG
        std::string lastErr;
#endif
        const auto attach = [&] {
            while (!*cancel && !res->proc->attach(kGameExe, err)) {
                if (*cancel) return;
                if (err.rfind("fatal:", 0) == 0) {
                    res->err = err.substr(7);
                    res->proc.reset();
                    return;
                }
#ifndef HIRSCHGANGWARE_NO_DIAG
                if (dma && err != lastErr) logLine("[*] %s", (lastErr = err).c_str());
#endif
                Sleep(500);
            }
            if (*cancel) return;
            if (dma) {
                logLine("[input] PCIe transport: target process attached");
                const uint64_t before = qpcUs();
                std::string keyboardDetail;
                const bool keyboardReady = res->proc->prepareRemoteKeys(keyboardDetail);
                logLine("[input] PCIe keyboard setup before capture: %s (%.1f ms) %s",
                        keyboardReady ? "ready" : "unavailable", double(qpcUs() - before) / 1000.0,
                        keyboardDetail.c_str());
                if (!keyboardReady)
                    logLine("[input] PCIe keyboard sampling unavailable for this capture session");
            }
            if (*cancel) return;
            Image img;
            std::vector<VTableInfo> vts;
            const bool loaded = img.load(*res->proc, err);
            for (const auto& [cls, kind] : {std::pair<const char*, int>{"DayZPlayer", 1}, {"DayZInfected", 2}}) {
                if (*cancel) return;
                if (loaded && findVTables(img, cls, vts, err)) {
                    for (const auto& v : vts) res->dzKinds[static_cast<uint64_t>(img.base) + v.rva] = kind;
                    logLine("[+] %s: %zu vtable(s)", cls, vts.size());
                } else {
                    const uint64_t rva = kind == 1 ? 0x12E2160 : 0x12FBF70;
                    res->dzKinds[res->proc->module().base + rva] = kind;
                    logLine("[!] %s RTTI unavailable (%s); using RVA 0x%llX from DayZ 1.30 Main", cls, err.c_str(),
                            static_cast<unsigned long long>(rva));
                }
            }
            if (loaded) {
                for (const auto& [cls, kind] : {std::pair<const char*, int>{"DayZAnimal", 3}, {"Transport", 4}}) {
                    if (*cancel) return;
                    if (!findVTables(img, cls, vts, err)) { logLine("[!] %s RTTI unavailable (%s)", cls, err.c_str()); continue; }
                    for (const auto& v : vts) res->dzKinds.emplace(static_cast<uint64_t>(img.base) + v.rva, kind);
                    logLine("[+] %s: %zu vtable(s)", cls, vts.size());
                }
                for (const auto& [cls, cat] : {std::pair<const char*, int>{"Weapon", LC_Weapon}, {"Magazine", LC_Ammo}, {"Clothing_Base", LC_Clothing}}) {
                    if (!findVTables(img, cls, vts, err)) { logLine("[!] %s RTTI unavailable (%s)", cls, err.c_str()); continue; }
                    for (const auto& v : vts) res->dzLootVts.emplace(static_cast<uint64_t>(img.base) + v.rva, cat);
                    logLine("[+] loot class %s: %zu vtable(s)", cls, vts.size());
                }
            }
        };
        attach();
        if (*cancel) res->proc.reset();
        auto* result = res.release();
        if (!PostMessage(ctl, WM_ATTACHED, 0, reinterpret_cast<LPARAM>(result))) delete result;
    }).detach();
}

LRESULT CALLBACK ctlProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_ATTACHED) {
        std::unique_ptr<AttachResult> r(reinterpret_cast<AttachResult*>(lp));
        if (r->gen != gGen) return 0;
        if (gRun == Run::Stopping) {
            r.reset();
            gCancel.reset();
            gRun = Run::Idle;
            logLine("[*] Attach cancelled");
            if (gPanel) InvalidateRect(gPanel, nullptr, FALSE);
            return 0;
        }
        if (gRun != Run::Attaching) return 0;
        if (!r->proc) {
            logLine("[-] %s", r->err.c_str());
            gRun = Run::Idle;
            stopEsp();
            if (gPanel) InvalidateRect(gPanel, nullptr, FALSE);
            MessageBoxA(gPanel, r->err.c_str(), "HirschgangWare", MB_OK | MB_ICONERROR);
            return 0;
        }
        gProc = std::move(r->proc);
        gDzKinds = std::move(r->dzKinds);
        gDzLootVts = std::move(r->dzLootVts);
        dzLoadRare();
        const size_t overrides = loot::loadOverrides(exeDir() + "dayz_loot_cats.txt");
        logLine("[*] dayz_loot_cats.txt: %zu category override(s)", overrides);
        gCancel.reset();
        logLine("[+] attached: pid %lu, base 0x%llX. END quits.", static_cast<unsigned long>(gProc->pid()),
                static_cast<unsigned long long>(gProc->module().base));
        const auto& module = gProc->module();
        IMAGE_DOS_HEADER dos{};
        IMAGE_NT_HEADERS64 header{};
        gDzUseIdentityRoster = false;
        if (gProc->read(module.base, dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
            dos.e_lfanew > 0 && size_t(dos.e_lfanew) + sizeof header <= module.size &&
            gProc->read(module.base + dos.e_lfanew, header) && header.Signature == IMAGE_NT_SIGNATURE) {
            gDzUseIdentityRoster = header.FileHeader.TimeDateStamp == 0x6B042880 &&
                header.OptionalHeader.SizeOfImage == 0x04BC7000 && header.OptionalHeader.CheckSum == 0x018C3F44;
            logLine("[game-image] PE timestamp=%08lX image size=%08lX checksum=%08lX",
                    header.FileHeader.TimeDateStamp, header.OptionalHeader.SizeOfImage, header.OptionalHeader.CheckSum);
        }
        gRun = Run::Running;
        if (!createOverlay()) {
            logLine("[-] could not create the overlay window");
            stopEsp();
            return 0;
        }
        if (gDma) startDzThread();
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

#ifndef HIRSCHGANGWARE_NO_DIAG
std::string exeDir0() {
    char self[MAX_PATH];
    GetModuleFileNameA(nullptr, self, MAX_PATH);
    return std::string(self).substr(0, std::string(self).find_last_of("\\/"));
}

bool updatePending() {
    static ULONGLONG last = GetTickCount64();
    const ULONGLONG now = GetTickCount64();
    if (now - last < 1000) return false;
    last = now;
    const std::string pending = exeDir0() + "\\HirschgangWare_pending.exe";
    if (GetFileAttributesA(pending.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    const HANDLE h = CreateFileA(pending.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    logLine("[log] update pending - exiting to relaunch into the new build");
    return true;
}

int swapAndRelaunch() {
    char selfBuf[MAX_PATH];
    GetModuleFileNameA(nullptr, selfBuf, MAX_PATH);
    const std::string self = selfBuf, dir = exeDir0();
    const std::string old = dir + "\\HirschgangWare_old.exe", pending = dir + "\\HirschgangWare_pending.exe";
    const auto moveRetry = [](const std::string& from, const std::string& to) {
        for (int i = 0; i < 40; ++i) {
            if (MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
            Sleep(250);
        }
        return false;
    };
    if (moveRetry(self, old)) {
        if (moveRetry(pending, self)) {
            logLine("[log] swapped in the new build");
        } else {
            logLine("[!] update: could not move HirschgangWare_pending.exe into place (error %lu) - restarting the old build",
                    GetLastError());
            moveRetry(old, self);
        }
    } else {
        logLine("[!] update: could not rename the running exe (error %lu) - restarting it", GetLastError());
    }
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, GetCommandLineW(), nullptr, nullptr, FALSE, 0, nullptr, std::wstring(dir.begin(), dir.end()).c_str(),
                        &si, &pi)) {
        logLine("[!] update: could not relaunch (error %lu)", GetLastError());
        return 10;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    logLine("[log] relaunched (pid %lu)", pi.dwProcessId);
    return 0;
}
#endif

}

int main(int argc, char** argv) {
    const bool perMonitorDpi = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) != FALSE;
    if (!perMonitorDpi) SetProcessDPIAware();

    loadSettings(gSettings);
    friends::load();
    trigger::load();
    loot::setFilter({gSettings.dzFilterMode, loot::parseList(gSettings.dzFilterList)});
    int monitor = 0;
    long wantW = 0, wantH = 0;
    bool requestedFullscreen = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--dma") gSettings.dma = true;
        else if (a == "--device" && i + 1 < argc) gSettings.device = argv[++i];
        else if (a == "--dma-dir" && i + 1 < argc) gSettings.dmaDir = argv[++i];
        else if (a == "--fullscreen") requestedFullscreen = gSettings.fullscreen = true;
        else if (a == "--gdi") gForceGdi = true;
        else if (a == "--loot") gSettings.dzLoot = true;
        else if (a == "--radar") gSettings.dzRadar = true;
        else if (a == "--webmap") gSettings.webmap.enabled = true;
        else if (a == "--map" && i + 1 < argc) { gSettings.dzMap = argv[++i]; gSettings.dzMapAuto = false; }
        else if (a == "--local") gSettings.dma = false;
        else if (a == "--sweep") gWantSweep = true;
        else if (a == "--pose-trace") gWantPoseTrace = true;
        else if (a == "--monitor" && i + 1 < argc) {
            const char* v = argv[++i];
            if (sscanf_s(v, "%ldx%ld", &wantW, &wantH) != 2) monitor = std::atoi(v);
        } else {
            MessageBoxA(nullptr,
                "HirschgangWare [--local | --dma] [--device fpga] [--dma-dir dir] [--fullscreen]\n"
                "      [--monitor n|WxH] [--gdi] [--loot] [--radar] [--map name] [--webmap]\n"
                "Options configure the launcher. Click Start to connect.",
                "HirschgangWare", a == "-h" || a == "--help" ? MB_OK | MB_ICONINFORMATION : MB_OK | MB_ICONERROR);
            return a == "-h" || a == "--help" ? 0 : 2;
        }
    }
    if (requestedFullscreen && !gSettings.dma) {
        MessageBoxA(nullptr, "--fullscreen only applies with --dma", "HirschgangWare", MB_OK | MB_ICONERROR);
        return 2;
    }
    if (monitor || wantW) {
        const auto displays = listDisplays();
        const DisplayInfo* pick = nullptr;
        for (const auto& d : displays)
            if (!pick && (wantW ? d.width() == wantW && d.height() == wantH : d.number == monitor)) pick = &d;
        if (!pick) {
            char msg[96];
            if (wantW) std::snprintf(msg, sizeof msg, "No display is %ldx%ld.", wantW, wantH);
            else std::snprintf(msg, sizeof msg, "No display %d.", monitor);
            MessageBoxA(nullptr, msg, "HirschgangWare", MB_OK | MB_ICONERROR);
            return 2;
        }
        gSettings.displayDevice = pick->device;
        gSettings.displayW = pick->width();
        gSettings.displayH = pick->height();
    }

#ifndef HIRSCHGANGWARE_NO_DIAG
    openLog();
    trigger::setLog([](const char* s) { logLine("%s", s); });
    updateWebmapReaders();
    installCrashHandlers();
    DeleteFileA((exeDir0() + "\\HirschgangWare_old.exe").c_str());
#endif
    const bool fineTimer = timeBeginPeriod(1) == TIMERR_NOERROR;
    std::string args;
    for (int i = 1; i < argc; ++i) args += std::string(" ") + argv[i];
    logLine("[log] HirschgangWare " HIRSCHGANGWARE_VERSION " launcher%s (per-monitor dpi %s)", args.c_str(), perMonitorDpi ? "on" : "unavailable");

    tel::start([](const char* l) { logLine("%s", l); });

    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &gsi, nullptr);
    ui::init();

    WNDCLASSA cc{};
    cc.lpfnWndProc = ctlProc;
    cc.hInstance = GetModuleHandleA(nullptr);
    cc.lpszClassName = "hirschgangware_ctl";
    RegisterClassA(&cc);
    gCtl = CreateWindowExA(0, cc.lpszClassName, "", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, cc.hInstance, nullptr);

    gPanel = createPanel(gSettings, {[] { startEsp(); }, [] { stopEsp(); },
                                     [] { return gRun != Run::Idle; }, [] { return espInfo(); },
                                     [] { return gRun == Run::Stopping; }});
    if (!gPanel) {
        logLine("[-] could not create the panel (error %lu)", GetLastError());
        return 1;
    }
    trigger::setRemoteKeys([] {
        const auto pcie = gProc ? gProc->remoteKeySample() : dma_keyboard::Sample{};
        return pcie.pid ? pcie : lan_keyboard::sample();
    });
    lan_keyboard::start(exeDir() + "lan-keyboard-receiver.ini", [](const char* s) { logLine("%s", s); });

#ifndef HIRSCHGANGWARE_NO_DIAG
    bool updating = false;
#endif
    MSG m;
    for (bool quit = false; !quit;) {
        while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                quit = true;
                break;
            }
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        if (quit) break;
#ifndef HIRSCHGANGWARE_NO_DIAG
        if (updatePending()) {
            updating = true;
            break;
        }
#endif
        flushSettings();
        {
            static bool tabWas = false;
            const bool tabDown = (GetAsyncKeyState(VK_TAB) & 0x8000) != 0;
            if (tabDown && !tabWas) {
                gSettings.dzSideOpen = !gSettings.dzSideOpen;
                saveSettingsSoon();
                logLine("[*] sidebar %s (Tab)", gSettings.dzSideOpen ? "open" : "collapsed");
            }
            tabWas = tabDown;
        }
        if (gRun == Run::Running && gOverlay) {
            auto& clutchState = clutch::runtime();
            clutchState.configure(gSettings.clutch);
            gClutchBones.store(gSettings.clutch.enabled && clutch::bindable(gSettings.clutch.key), std::memory_order_relaxed);
            auto& assistState=aim_assist::runtime();
            assistState.hotkey.configure({gSettings.assist.enabled,gSettings.assist.key,clutch::Activation::Hold,false});
            const auto& assist=gSettings.assist;
            const int assistRange=assist.enabled && clutch::bindable(assist.key)?
                int(std::ceil(std::max(assist.maxRange,assist.scoped.maxRange))):0;
            gAssistBoneRange.store(assistRange,std::memory_order_relaxed);
            trigger::setRemoteInputNeeded(gDma && (gSettings.clutch.enabled || clutchState.binding || gSettings.assist.enabled || assistState.hotkey.binding));
            trigger::pollInputs();
            const auto sharedKeys = trigger::remoteSample();
            const auto clutchKeys = gSettings.clutch.enabled || clutchState.binding
                ? clutch::mainPcInput(lan_keyboard::sample(), sharedKeys, gDma) : dma_keyboard::Sample{};
            const auto clutchKey = unsigned(gSettings.clutch.key);
            const auto clutchEdges = dma_keyboard::edgesSince(clutchState.lastInput(), clutchKeys, clutchKey);
            clutchState.update(clutchKeys, true, trigger::capturing(),
                               (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0);
            if (clutchEdges.pressed || clutchEdges.released) {
                logLine("[clutch] LAN vk=%u down=+%u up=+%u active=%d", clutchKey, clutchEdges.pressed,
                        clutchEdges.released, int(clutchState.active));
            }
            assistState.hotkey.update(gDma ? sharedKeys : dma_keyboard::Sample{},gDma,
                                     trigger::capturing() || clutchState.binding,(GetAsyncKeyState(VK_ESCAPE)&0x8000)!=0);
            if(assistState.hotkey.boundKey) {
                gSettings.assist.key=assistState.hotkey.boundKey;
                assistState.hotkey.boundKey=0;
                assistState.hotkey.configure({gSettings.assist.enabled,gSettings.assist.key,clutch::Activation::Hold,false});
                saveSettingsSoon();
            }
            if (clutchState.boundKey) {
                gSettings.clutch.key = clutchState.boundKey;
                logLine("[clutch] bound vk=%d source=%s", gSettings.clutch.key,
                        clutchKeys.transport == dma_keyboard::Transport::Lan ? "LAN" : "PCIe");
                clutchState.boundKey = 0;
                clutchState.configure(gSettings.clutch);
                saveSettingsSoon();
            }
            runFrame();
            if (!gGpu && !gSettings.uncapped && FAILED(DwmFlush())) Sleep(5);
        } else {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        }
    }
    stopEsp();
    lan_keyboard::stop();
    webmap::shutdown();
    flushSettings(true);
    if (fineTimer) timeEndPeriod(1);
    tel::stop();
    ui::shutdown();
    Gdiplus::GdiplusShutdown(token);
    int exitCode = 0;
#ifndef HIRSCHGANGWARE_NO_DIAG
    if (updating) exitCode = swapAndRelaunch();
    logLine("[log] quit%s", updating ? " (for update)" : "");
    if (gLog) std::fclose(gLog);
#endif
    TerminateProcess(GetCurrentProcess(), UINT(exitCode));
    return exitCode;
}
