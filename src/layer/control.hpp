#pragma once
#include "../core/win.hpp"
#include "routing.hpp"
#include "controller_mount.hpp"
#include <thread>
#include <string_view>

namespace alignvr {
// MSFS can unload this DLL between VR entries while retaining the same process.
inline uint64_t allocateInstanceId() {
    LUID id{};
    if (!AllocateLocallyUniqueId(&id))
        return 0;
    return (uint64_t(uint32_t(id.HighPart)) << 32) | id.LowPart;
}

struct Recorder {
    std::array<Trace, 4096> events{};
    std::atomic<uint64_t> until{};
    std::mutex mutex;
    size_t used{};
    void begin() {
        std::lock_guard lock(mutex);
        used = 0;
        until = GetTickCount64() + 10000;
    }
    void log(Event e, XrTime time = 0, int detail = 0, uint64_t a = 0, uint64_t b = 0, uint64_t flags = 0,
             Pose p = identity) {
        if (!until.load(std::memory_order_relaxed))
            return;
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock)
            return;
        if (!until || GetTickCount64() >= until || used == events.size()) {
            until = 0;
            return;
        }
        LARGE_INTEGER tick;
        QueryPerformanceCounter(&tick);
        events[used++] = {uint64_t(tick.QuadPart), time, e, detail, a, b, flags, p};
    }
};
// Probe only inside a bounded capture. Remove the downstream wait/call interval
// from elapsed ticks. The result includes our diagnostic overhead during capture.
struct CpuProbe {
    Recorder& recorder;
    XrTime time;
    Event function;
    LARGE_INTEGER start{};
    uint64_t downstream{};
    static uint64_t ticks() {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return uint64_t(t.QuadPart);
    }
    CpuProbe(Recorder& r, Event f, XrTime t) : recorder(r), time(t), function(f) {
        if (r.until.load(std::memory_order_relaxed))
            QueryPerformanceCounter(&start);
    }
    template <class Call> XrResult invoke(Call&& fn) {
        if (!start.QuadPart)
            return fn();
        auto before = ticks();
        auto r = fn();
        downstream += ticks() - before;
        return r;
    }
    ~CpuProbe() {
        if (start.QuadPart) {
            auto elapsed = ticks() - uint64_t(start.QuadPart);
            recorder.log(Event::Cpu, time, int(function), elapsed - downstream, downstream);
        }
    }
};
struct Controller {
    Dispatch api{};
    MountSpaces mount;
    MountPose measuringPose{};
    Mapping mapping{};
    Recorder trace;
    std::mutex control;
    Status status{};
    Command queued{};
    bool pending{}, busy{};
    std::array<std::atomic<XrSpace>, 64> publicViews{};
    std::atomic<XrSession> session{};
    XrSpace stage{}, view{};
    std::atomic<XrTime> clock{}, begun{}, waited{};
    std::atomic<uint64_t> viewFlags{}, viewTick{};
    std::atomic<uint64_t> lastFrame{};
    std::atomic<bool> work{}, bad{}, armed{}, querySeen{};
    std::atomic<int> createdType{};
    std::atomic<XrTime> queryTime{}, creationTime{};
    uint64_t lastId{}, start{}, validSince{}, deadline{};
    Op task{Op::Status};
    Pose requested{identity};
    // The first predicted XR frame available at the input/approval notification.
    XrTime requestedSampleTime{};
    uint64_t requestedMarker{};
    Pose rememberedHead{identity};
    bool transient{}, extensionIssue{}, changePending{};
    XrEventDataReferenceSpaceChangePending change{};
    std::array<Pose, 256> samples{};
    size_t count{};
    Handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    std::thread server;
    Controller() {
        mapping.api = &api;
    }
    void finish(Result r) {
        status.result = r;
        task = Op::Status;
        busy = false;
        armed = false;
        status.ready = 0;
        validSince = 0;
    }
    void resetSession(XrSession s) {
        mount.spaces = {};
        mount.privateSpaces = {};
        status.mountPose = MountPose::None;
        for (auto& h : publicViews)
            h = nullptr;
        session = s;
        mapping.session = s;
        stage = view = nullptr;
        status.session++;
        status.entry = 0;
        status.state = XR_SESSION_STATE_UNKNOWN;
        status.sequence = 0;
        status.active = status.spaces = status.recovery = status.ready = 0;
        status.rememberedId = 0;
        status.sampleTick = status.originSerial = 0;
        status.localOriginSerial = 0;
        status.signature = 0;
        bad = extensionIssue;
        status.unsupported = bad;
        work = false;
        pending = false;
        transient = false;
        changePending = false;
        finish(Result::None);
        clock = begun = waited = 0;
        lastFrame = viewFlags = viewTick = 0;
    }
    void reply(const Command& c, Status& out) {
        std::lock_guard lock(control);
        out = status;
        out.lastFrame = lastFrame;
        out.predicted = clock;
        out.viewFlags = viewFlags;
        out.viewTick = viewTick;
        out.unsupported = bad;
        {
            std::lock_guard tr(trace.mutex);
            out.traceCount = trace.used;
            out.traceRunning = trace.until > GetTickCount64();
            if (c.op == Op::ReadTrace && c.index < trace.used)
                out.trace = trace.events[size_t(c.index)];
        }
        if (c.version != wireVersion || c.bytes != sizeof(c) || c.pid != status.pid) {
            out.reply = Result::Stale;
            return;
        }
        if (c.op == Op::Status)
            return;
        if (!addressed(c, status, GetTickCount64(), lastId)) {
            out.reply = Result::Stale;
            return;
        }
        lastId = c.id;
        if (c.op == Op::ReadTrace)
            return;
        if (c.op == Op::Trace) {
            trace.begin();
            work = true;
            out.reply = Result::Ready;
            return;
        }
        // Reserved command numbers from older companions cannot start hand sampling.
        if (tipCapture(c.op)) {
            out.reply = Result::Unsupported;
            return;
        }
        if (pending || (busy && c.op != Op::Abort && !(c.op == Op::Trigger && status.result == Result::Ready))) {
            out.reply = Result::Busy;
            return;
        }
        if (!session || !status.entry) {
            out.reply = Result::Unfocused;
            return;
        }
        queued = c;
        if (c.op == Op::RememberView || c.op == Op::ApproveView)
            requestedSampleTime = clock.load();
        pending = true;
        work = true;
        out.reply = Result::Pending;
    }
    void serve() noexcept {
        try {
            UserSecurity security;
            auto name = pipeName(GetCurrentProcessId());
            Handle pipe(CreateNamedPipeW(
                name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                sizeof(Status), sizeof(Command), 500, &security.sa));
            Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
            if (!pipe.ok() || !event.ok())
                return;
            while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
                OVERLAPPED ov{};
                ov.hEvent = event;
                ResetEvent(event);
                DWORD bytes{};
                BOOL connected = ConnectNamedPipe(pipe, &ov);
                auto err = GetLastError();
                if (!connected && err != ERROR_PIPE_CONNECTED &&
                    (err != ERROR_IO_PENDING || !ioWait(pipe, ov, stop, INFINITE, bytes)))
                    break;
                Command c{};
                Status out{};
                // Client acknowledges the reply before disconnection. A broken client cannot stall XR.
                if (transfer(pipe, event, stop, &c, sizeof(c), false)) {
                    reply(c, out);
                    if (transfer(pipe, event, stop, &out, sizeof(out), true)) {
                        BYTE ack{};
                        transfer(pipe, event, stop, &ack, 1, false);
                    }
                }
                DisconnectNamedPipe(pipe);
            }
        } catch (...) {
        }
    }
    void shutdown() {
        SetEvent(stop);
        if (server.joinable())
            server.join();
    }
    void onQuery(XrTime t) {
        if (armed) {
            queryTime = t;
            querySeen = true;
        }
    }
    void onReference(XrReferenceSpaceType type) {
        if (armed && querySeen &&
            (type == XR_REFERENCE_SPACE_TYPE_LOCAL || type == XR_REFERENCE_SPACE_TYPE_STAGE)) {
            creationTime = queryTime.load();
            createdType = int(type);
        }
    }
    bool map(const Pose* f, XrTime t) {
        if (!mapping.publish(f, t, begun.load()))
            return false;
        status.rememberedId = 0;
        status.active = f != nullptr;
        return true;
    }
    void originEvent(const XrEventDataReferenceSpaceChangePending& e) {
        std::lock_guard lock(control);
        status.rememberedId = 0;
        change = e;
        if (changePending) {
            change.poseValid = XR_FALSE;
            status.recovery = 1;
        }
        changePending = true;
        mapping.originFence = e.changeTime;
        work = true;
        trace.log(Event::Origin, e.changeTime, e.referenceSpaceType, 0, 0, e.poseValid, e.poseInPreviousSpace);
    }
    void frame(XrTime t, bool render) {
        clock = t;
        waited = t;
        lastFrame = GetTickCount64();
        mapping.retireCompleted();
        if (!work.load(std::memory_order_acquire))
            return;
        std::unique_lock lock(control, std::try_to_lock);
        if (!lock)
            return;
        uint64_t now = GetTickCount64();
        if (bad && status.active) {
            if (!map(nullptr, t))
                return;
            status.recovery = 1;
            transient = false;
            pending = false;
            finish(Result::Unsupported);
        }
        if (changePending && t >= change.changeTime) {
            bool known = change.poseValid && valid(change.poseInPreviousSpace);
            Pose transform = mapping.banks[mapping.current()].transform;
            if (known && change.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_STAGE) {
                auto p = change.poseInPreviousSpace;
                transform = compose(inverse(p), compose(transform, p));
            }
            if (status.active && !map(known ? &transform : nullptr, change.changeTime))
                return;
            if (change.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_STAGE) {
                status.originKnown = known;
                status.origin = known ? change.poseInPreviousSpace : identity;
                status.originSerial++;
                status.originTime = change.changeTime;
            } else if (change.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL)
                ++status.localOriginSerial;
            mapping.originFence = 0;
            changePending = false;
            if (!known || change.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_STAGE || busy) {
                status.recovery = 1;
                finish(Result::Recovery);
                pending = false;
            }
            if (transient) {
                deadline = 0;
            }
        }
        if (pending) {
            auto c = queued;
            pending = false;
            status.ack = c.id;
            trace.log(Event::Command, t, int(c.op), c.id, c.entry, 0, c.pose);
            if (c.expires < now || c.entry != status.entry || c.session != status.session) {
                finish(Result::Stale);
            } else if (c.op == Op::Abort) {
                deadline = 0;
                finish(Result::Cancelled);
            } else if (c.op == Op::Trigger && busy && status.result == Result::Ready) {
                status.sequence = status.entry;
                status.result = Result::Pending;
                createdType = 0;
                querySeen = false;
                armed = true;
                trace.log(Event::ResetMarker, t, 0, c.id);
            } else {
                task = c.op;
                requested = c.pose;
                requestedMarker = c.index;
                if (task == Op::MeasureMount) {
                    mount.prepared = XR_NULL_PATH;
                    status.mountIssue = MountIssue::None;
                    measuringPose = static_cast<MountPose>(c.index);
                    status.mountPose = MountPose::None;
                }
                if (task == Op::RememberView) status.rememberedId = 0;
                busy = true;
                start = now;
                validSince = 0;
                count = 0;
                status.ready = 0;
                status.signature = 0;
                status.result = Result::Pending;
                deadline = now + 3500;
            }
        }
        if (transient && (!busy || now >= deadline || !render || status.state != XR_SESSION_STATE_FOCUSED)) {
            if (!map(nullptr, t))
                return;
            transient = false;
            if (busy)
                finish(Result::Timeout);
        }
        bool tracing = trace.until.load() > now;
        if (!tracing)
            trace.until = 0;
        if (!busy && !tracing) {
            work = changePending || transient;
            return;
        }
        if (busy && now >= deadline) {
            finish(Result::Timeout);
            return;
        }
        if (busy && (bad || !stage || !view)) {
            finish(Result::Unsupported);
            return;
        }
        if (busy && (status.state != XR_SESSION_STATE_FOCUSED || !render)) {
            finish(Result::Unfocused);
            return;
        }
        const bool readingView = task == Op::RememberView || task == Op::ApproveView;
        const XrTime sampleAt = readingView && !(task == Op::ApproveView && requestedMarker) ? requestedSampleTime : t;
        if (readingView && (changePending || transient || !sampleAt || t < sampleAt || t - sampleAt > 300000000 ||
                            sampleAt < mapping.banks[mapping.current()].since.load())) {
            finish(Result::Stale);
            return;
        }
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        if (task == Op::MeasureMount && busy) {
            Pose pose{};
            if (!mount.locate(api, session, stage, t, measuringPose, pose)) {
                status.mountIssue = mount.issue;
                validSince = 0;
                count = 0;
                return;
            }
            if (!validSince) validSince = now;
            if (count < samples.size()) samples[count++] = pose;
            if (now - validSince >= 900) {
                const auto measured = poseAverage(std::span(samples.data(), count));
                if (!measured || measured->radius > .003f || measured->angularRadius > rad(.3f)) {
                    status.mountIssue = MountIssue::Moving;
                    finish(Result::InvalidTracking);
                    return;
                }
                status.mountPose = measuringPose;
                status.mountIssue = MountIssue::None;
                status.sample = measured->mean;
                status.sampleTime = t;
                status.sampleTick = now;
                status.scatter = measured->radius;
                status.angleScatter = measured->angularRadius;
                finish(Result::Sampled);
            }
            return;
        }
        if (!stage || !view || XR_FAILED(api.LocateSpace(view, stage, sampleAt, &loc)) || !tracked(loc.locationFlags) ||
            !valid(loc.pose)) {
            validSince = 0;
            if (busy) {
                status.rememberedId = 0;
                if (!readingView) status.recovery = 1;
                finish(Result::InvalidTracking);
            }
            return;
        }
        trace.log(Event::Raw, t, 0, 0, 0, loc.locationFlags, loc.pose);
        if (!busy)
            return;
        status.sample = loc.pose;
        status.sampleTime = sampleAt;
        status.sampleTick = now;
        if (readingView) {
            if (task == Op::RememberView) {
                rememberedHead = loc.pose;
                status.rememberedId = status.ack;
            } else {
                if (requestedMarker && requestedMarker != status.rememberedId) {
                    finish(Result::Stale);
                    return;
                }
                if (requestedMarker) status.sample = rememberedHead;
                status.recovery = 0;
            }
            status.sampleMapping = status.active ? mapping.banks[mapping.current()].transform : identity;
            finish(Result::Sampled);
            return;
        }
        if (!validSince)
            validSince = now;
        if (armed) {
            int type = createdType.exchange(0);
            if (type && std::abs(t - creationTime.load()) < 100000000 && creationTime.load() > 0) {
                XrSpaceLocation measured{XR_TYPE_SPACE_LOCATION};
                if (XR_FAILED(api.LocateSpace(view, stage, creationTime, &measured)) ||
                    !tracked(measured.locationFlags) || !valid(measured.pose)) {
                    finish(Result::InvalidTracking);
                    return;
                }
                status.sample = measured.pose;
                status.sampleTime = creationTime;
                status.signature = type;
                if (transient) {
                    if (!map(nullptr, t)) {
                        createdType = type;
                        return;
                    }
                    transient = false;
                }
                finish(Result::Observed);
            }
            return;
        }
        if (status.result == Result::Ready || now - validSince < 450)
            return;
        if (task == Op::Clear) {
            if (map(nullptr, t)) {
                status.recovery = 0;
                finish(Result::Applied);
            }
            return;
        }
        if (task == Op::Probe) {
            finish(Result::Sampled);
            return;
        }
        if (task == Op::Apply) {
            if (map(&requested, t)) {
                status.recovery = 0;
                finish(Result::Applied);
            }
            return;
        }
        if (task == Op::ArmBaseline || task == Op::ArmSynthetic) {
            if (task == Op::ArmSynthetic) {
                auto g = correction(requested, loc.pose);
                if (!map(&g, t))
                    return;
                transient = true;
                deadline = now + 1000;
            } else if (status.active && !map(nullptr, t))
                return;
            status.ready = 1;
            status.result = Result::Ready;
        }
    }
};
} // namespace alignvr
