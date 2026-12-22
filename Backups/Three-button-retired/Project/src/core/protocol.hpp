#pragma once
#include "alignment.hpp"
#include <windows.h>
#include <type_traits>
#include <string>

namespace alignvr {
constexpr char layerName[] = "XR_APILAYER_NOVENDOR_vr_cockpit_align";
constexpr wchar_t registryKey[] = L"Software\\VRCockpitAlign";
constexpr unsigned wireVersion = 6;
constexpr uint64_t tipPlacementMs = 5000, tipHoldMs = 500;
enum class MountPose : uint32_t { None, Grip, Aim, WmrGrip, WmrAim, IndexGrip, IndexAim, ViveGrip, ViveAim, SimpleGrip, SimpleAim };
constexpr const char* mountNames[] = {"none","grip","aim","wmr-grip","wmr-aim","index-grip","index-aim",
                                      "vive-grip","vive-aim","simple-grip","simple-aim"};
enum class MountIssue : uint32_t { None, NoController, Profile, NoBinding, WrongSource, NoTracking, Moving };
enum class TipIssue : uint32_t { None, Unavailable, NoOpticalHand, Untracked, Moving, StillSeated };
enum class Op : uint32_t {
    Status,
    Probe,
    Clear,
    ArmBaseline,
    ArmSynthetic,
    Trigger,
    Apply,
    Trace,
    ReadTrace,
    Abort,
    RememberView,
    ApproveView,
    MeasureMount,
    SampleTip,
    ResampleTip
};
constexpr bool tipCapture(Op op) { return op == Op::SampleTip || op == Op::ResampleTip; }
enum class Result : uint32_t {
    None,
    Pending,
    Ready,
    Observed,
    Applied,
    Sampled,
    InvalidTracking,
    Unfocused,
    Timeout,
    Unsupported,
    Ambiguous,
    Stale,
    Busy,
    Recovery,
    Cancelled
};
enum class Event : uint32_t {
    Wait,
    Begin,
    End,
    Reference,
    Action,
    Locate,
    Views,
    Batch,
    Hand,
    Submission,
    State,
    Origin,
    Command,
    Raw,
    ResetMarker,
    Destroy,
    Cpu
};
struct Trace {
    uint64_t qpc{};
    XrTime time{};
    Event event{};
    int32_t detail{};
    uint64_t a{}, b{}, flags{};
    Pose pose{identity};
};
struct Command {
    uint32_t version{wireVersion}, bytes{sizeof(Command)}, pid{};
    Op op{};
    uint64_t instance{}, session{}, entry{}, id{}, expires{}, index{};
    Pose pose{identity};
};
struct Status {
    uint32_t version{wireVersion}, bytes{sizeof(Status)}, pid{}, spaces{};
    uint64_t instance{}, session{}, entry{}, ack{}, lastFrame{}, sampleTick{}, sequence{}, originSerial{},
        traceCount{}, viewFlags{}, viewTick{};
    XrTime predicted{}, sampleTime{}, originTime{};
    XrVersion runtimeVersion{};
    XrSessionState state{};
    Result result{}, reply{};
    uint32_t active{}, ready{}, unsupported{}, recovery{}, signature{}, traceRunning{}, originKnown{};
    uint64_t rememberedId{};
    uint64_t localOriginSerial{};
    MountPose mountPose{};
    MountIssue mountIssue{};
    TipIssue tipIssue{};
    uint32_t tipAvailable{};
    Pose sample{identity}, origin{identity}, sampleMapping{identity};
    float scatter{}, angleScatter{};
    char runtime[XR_MAX_RUNTIME_NAME_SIZE]{}, app[XR_MAX_APPLICATION_NAME_SIZE]{};
    char unknownExtension[XR_MAX_EXTENSION_NAME_SIZE]{};
    char extensions[736]{}, downstreamLayers[256]{};
    Trace trace{};
};
inline bool addressed(const Command& c, const Status& s, uint64_t now, uint64_t last) {
    return c.version == wireVersion && c.bytes == sizeof(c) && c.pid == s.pid && c.instance == s.instance &&
           c.session == s.session && c.entry == s.entry && c.id > last && c.expires >= now &&
           c.expires - now <= 5000 && c.op <= Op::ResampleTip &&
           (!tipCapture(c.op) || (c.index >= now && c.index-now <= tipPlacementMs)) &&
           (c.op != Op::MeasureMount || c.index < std::size(mountNames)) && valid(c.pose) &&
           std::abs(dot(c.pose.orientation, c.pose.orientation) - 1) < .001f;
}
inline std::wstring pipeName(DWORD pid) {
    return L"\\\\.\\pipe\\VRCockpitAlign." + std::to_wstring(wireVersion) + L"." + std::to_wstring(pid);
}
static_assert(std::is_trivially_copyable_v<Command> && sizeof(Status) < 2048);
} // namespace alignvr
