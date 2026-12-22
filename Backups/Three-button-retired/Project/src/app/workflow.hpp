#pragma once
#include "install.hpp"
#include "ipc.hpp"
#include "sim.hpp"
#include <tuple>
namespace alignvr {
using Entry = std::tuple<unsigned, uint64_t, uint64_t, uint64_t>;
inline Entry token(const Status& s) {
    return {s.pid, s.instance, s.session, s.entry};
}
enum class Step {
    Idle,
    Clear,
    Arm,
    Fresh,
    Mark,
    Observe,
    Apply,
    ProbeBefore,
    ManualWait,
    ProbeAfter,
    PointSample,
    ApproveView,
    MountTest,
    MountSave,
    MountRestore
};
enum class Purpose { Setup, Restore, Preview, Verification, RoomRestore };
enum class PointMode { None, Test, Enroll, Restore };
struct Workflow {
    Installation installation;
    Simulator sim;
    Status xr{};
    fs::path simulator;
    Profile profile, candidate;
    bool haveProfile{}, paused{}, sandbox{}, candidateActive{}, testing{}, tuning{}, lastApplied{},
        appliedThisEntry{}, needsRecovery{};
    bool previewDirty{}, stageCandidate{}, manual{}, synthetic{}, simApproved{}, staged{}, freshReset{},
        waitingConfirm{}, sampledBase{}, resumeCandidate{};
    unsigned checks{}, lastFresh{}, stepSize{1};
    int approvedCamera{-1};
    uint32_t expectedSignature{};
    uint64_t id{}, pendingId{}, expires{}, lastSearch{}, originSerial{}, lastPoll{}, lastLog{};
    Entry entry{}, attempt{}, calibrationEntry{}, confirmedEntry{};
    Step step{Step::Idle};
    Purpose purpose{Purpose::Setup};
    Pose sessionAnchor{identity}, baseline{identity}, k{identity}, startK{identity}, previewBefore{identity},
        manualBefore{identity};
    std::vector<Pose> undo;
    uint64_t spaceMarker{}, spaceOrigin{};
    int spaceCamera{-1};
    Entry spaceEntry{};
    std::string spaceAircraft;
    Pose approvedHead{identity}, recoveredReference{identity};
    bool canPreviewRecovery{};
    std::optional<MountReference> tuningMount;
    bool saveAfterMount{};
    bool mountRecheck{};
    unsigned mountRetries{};
    uint64_t mountRetryAt{}, ownResetSettlesUntil{};
    uint64_t mountOrigin{};
    Pose restoreTarget{identity};
    std::optional<Pose> measuredRoomTarget;
    PointMode pointMode{};
    std::array<Vec,3> touches{};
    std::vector<Vec> unmatchedRetouches;
    bool confirmingTouches{};
    unsigned pointIndex{};
    uint64_t pointDue{}, pointOrigin{};
    Entry pointEntry{};
    std::string pointAircraft;
    int pointCamera{-1};
    std::optional<PointReference> tuningPoints;
    bool pointRetry{}, pointTargetReady{};
    uint64_t placementRemainingMs() const {
        const auto now = GetTickCount64();
        return pointDue > now ? pointDue - now : 0;
    }
    unsigned pointSeconds() const { return unsigned((placementRemainingMs() + 999) / 1000); }
    std::wstring pointLabel() const {
        if (pointMode == PointMode::Test) return L"Right index fingertip test";
        auto label = L"Guide " + std::to_wstring(pointIndex + 1) + L" of 3";
        if (pointMode == PointMode::Enroll) label += confirmingTouches ? L" (round 2 of 2)" : L" (round 1 of 2)";
        return label;
    }
    bool trackedHead() const {
        return xr.viewTick && GetTickCount64() - xr.viewTick < 1000 && tracked(xr.viewFlags);
    }
    bool canStartPoints(PointMode mode) const {
        if (!ready() || !trackedHead() || step != Step::Idle || pointMode != PointMode::None) return false;
        if (mode == PointMode::Test) return true;
        if (mode == PointMode::Enroll)
            return tuning && lastApplied && !testing && !manual && !synthetic && calibrationEntry == entry;
        if (mode != PointMode::Restore) return false;
        const auto& p = testing ? candidate : profile;
        return p.points && compatible(p) && sim.eligible(p.camera) &&
               (testing ? !waitingConfirm && entry != calibrationEntry && entry != confirmedEntry :
                          haveProfile && !candidateActive);
    }
    bool samePointContext() const {
        return pointMode != PointMode::None && ready() && trackedHead() && pointOrigin == xr.originSerial &&
               pointEntry == token(xr) && pointAircraft == sim.aircraftFile && pointCamera == sim.camera.index;
    }
    void stopPoints() {
        pointMode = PointMode::None;
        pointIndex = 0;
        pointRetry = false;
        pointDue = 0;
        touches = {};
        unmatchedRetouches.clear();
        confirmingTouches = false;
        if (step == Step::PointSample) step = Step::Idle;
    }
    void cancelPoints() {
        if (pointMode == PointMode::None) return;
        if (step == Step::PointSample && pointEntry == token(xr)) {
            Status ignored{};
            exchange(command(Op::Abort), ignored);
        }
        stopPoints();
        log(L"Fingertip capture cancelled.");
    }
    void requestPoint() {
        pointRetry = false;
        pointDue = GetTickCount64() + tipPlacementMs;
        const bool reseat = !unmatchedRetouches.empty();
        Pose previous = identity;
        if (reseat) previous.position = unmatchedRetouches.back();
        if (send(reseat ? Op::ResampleTip : Op::SampleTip, Step::PointSample, previous, pointDue)) {
            expires = pointDue + tipHoldMs + 1500;
            log(pointLabel() + (reseat
                ? L". Touches differed by more than 5 mm. Lift your finger about 2 cm and reseat it in this guide. Hold until the beep."
                : L". Place your right index finger in five seconds. Hold it still for half a second until the beep."));
        } else stopPoints();
    }
    void retryPoint() {
        if (pointRetry && samePointContext()) requestPoint();
    }
    void startPoints(PointMode mode) {
        if (!canStartPoints(mode)) return;
        if (!xr.tipAvailable) {
            log(L"VDXR did not expose optical hand tracking for this MSFS session. Check Quest hand tracking and Virtual Desktop hand tracking, then re-enter VR.");
            return;
        }
        pointEntry = attempt = entry;
        pointAircraft = sim.aircraftFile;
        pointCamera = sim.camera.index;
        pointOrigin = xr.originSerial;
        pointMode = mode;
        pointIndex = 0;
        if (mode == PointMode::Restore) clearPointTarget();
        requestPoint();
    }
    void finishPoint() {
        const auto mode = pointMode;
        step = Step::Idle;
        pointDue = 0;
        if (!samePointContext()) {
            stopPoints();
            log(L"Tracking or the cockpit changed. Start the three-button sequence again.");
            return;
        }
        if (xr.result != Result::Sampled || !valid(xr.sample) || !xr.sampleTick ||
            GetTickCount64() - xr.sampleTick > 1000) {
            pointRetry = true;
            MessageBeep(MB_ICONEXCLAMATION);
            const wchar_t* reason = L"The fingertip was not tracked continuously. Keep the right index in view.";
            if (xr.tipIssue == TipIssue::NoOpticalHand) reason = L"No optical right hand was visible. Set controllers down and look toward your hand.";
            if (xr.tipIssue == TipIssue::Moving) reason = L"The fingertip moved. Rest it lightly on the same spot before time runs out.";
            if (xr.tipIssue == TipIssue::StillSeated) reason = L"A separate touch is needed. After selecting Retry this point, lift your finger about 2 cm and reseat it.";
            if (xr.tipIssue == TipIssue::Unavailable) reason = L"VDXR could not open the optical right-hand tracker. Check hand tracking in Quest and Virtual Desktop.";
            log(std::wstring(reason) + L" Select Retry this point.");
            return;
        }
        MessageBeep(MB_OK);
        if (mode == PointMode::Test) {
            stopPoints();
            log(L"Right index fingertip tracked. Sample spread " + std::to_wstring(xr.scatter * 1000) + L" mm.");
            return;
        }
        const Vec current = xr.sample.position;
        if (mode == PointMode::Enroll && confirmingTouches) {
            Vec closest = touches[pointIndex];
            float distance = length(difference(current, closest));
            for (const Vec previous : unmatchedRetouches) {
                const float otherDistance = length(difference(current, previous));
                if (otherDistance < distance) { closest = previous; distance = otherDistance; }
            }
            if (distance > .005f) {
                unmatchedRetouches.push_back(current);
                requestPoint();
                return;
            }
            touches[pointIndex] = scale(add(closest, current), .5f);
            unmatchedRetouches.clear();
        } else {
            touches[pointIndex] = current;
        }
        ++pointIndex;
        if (mode == PointMode::Enroll && pointIndex == touches.size() && !confirmingTouches) {
            confirmingTouches = true;
            pointIndex = 0;
        }
        if (pointIndex < touches.size()) { requestPoint(); return; }
        const auto measured = touches;
        stopPoints();
        if (mode == PointMode::Enroll) {
            if (!goodPoints(measured)) {
                log(L"Choose a wider triangle. Space two buttons at least 30 cm apart horizontally and put the third off their line. Record all three again.");
                return;
            }
            tuningMount.reset();
            tuningPoints = PointReference{measured, k};
            saveCandidate();
        } else {
            const auto& ref = (testing ? candidate : profile).points;
            const auto room = ref ? fitButtons(ref->positions, measured) : std::nullopt;
            if (!room) {
                log(L"The three touches did not match the saved triangle. Select Three buttons and touch the same centers in the original order.");
                return;
            }
            measuredRoomTarget = compose(*room, ref->target);
            pointTargetReady = true;
            begin(testing ? Purpose::Verification : Purpose::Restore);
        }
    }
    void checkMount() {
        if (!ready() || !live() || step != Step::Idle || candidateActive) return;
        attempt = entry;
        mountOrigin = xr.originSerial;
        if (send(Op::MeasureMount, Step::MountTest))
            note = L"Testing right controller tracking. Rest the awake controller in view of the headset.";
    }
    bool canSaveMount() const {
        if (!ready() || manual || synthetic || (tuning && tuningPoints) || pointMode != PointMode::None ||
            step != Step::Idle || !lastApplied || testing) return false;
        return tuning ? calibrationEntry == entry : !candidateActive && !resumeCandidate && haveProfile &&
            compatible(profile) && !profile.manual && !profile.synthetic && !needsRecovery;
    }
    void saveMount(bool finishCalibration = false) {
        if (!canSaveMount()) return;
        const auto source = haveProfile && profile.mount ? profile.mount->kind : MountPose::None;
        attempt = entry;
        mountOrigin = xr.originSerial;
        saveAfterMount = finishCalibration;
        if (send(Op::MeasureMount, Step::MountSave, identity, unsigned(source)))
            note = L"Measuring the fixed right Touch controller. Keep it still and visible to the headset.";
    }
    bool sameSpaceContext() const {
        return spaceMarker && token(xr) == spaceEntry && spaceOrigin == xr.originSerial &&
               sim.camera.index == spaceCamera && spaceAircraft == sim.aircraftFile;
    }
    bool hasSpaceSample() const {
        return sameSpaceContext() && xr.rememberedId == spaceMarker;
    }
    void rememberSpace() {
        spaceMarker = 0;
        if ((haveProfile && profile.points && !candidateActive) || (testing && candidate.points)) {
            if (pointMode != PointMode::None) cancelPoints();
            if (step != Step::Idle || !live() || !sim.eligible()) return;
            clearPointTarget();
            lastApplied = waitingConfirm = false;
            needsRecovery = true;
            log(L"Manual recenter observed. Select Three buttons to align this entry.");
            if (testing) return;
        }
        if (!live() || !sim.eligible() || step != Step::Idle || testing || pointMode != PointMode::None) return;
        if (pointMode == PointMode::None && !candidateActive && haveProfile && profile.mount && profile.autoAlign && !paused &&
            !resumeCandidate && compatible(profile) && sim.eligible(profile.camera)) {
            // Sample the fixed controller first. The native simulator reset is sent only after
            // the stable sampling window and the usual fresh parked-camera check.
            mountRecheck = true;
            attempt = {};
            return;
        }
        auto c = command(Op::RememberView);
        Status reply{};
        if (exchange(c, reply) && reply.reply == Result::Pending) {
            spaceMarker = c.id;
            spaceEntry = token(reply);
            spaceOrigin = reply.originSerial;
            spaceCamera = sim.camera.index;
            spaceAircraft = sim.aircraftFile;
            attempt = spaceEntry;
        }
    }
    std::wstring configuredRuntime;
    std::wstring note = L"Open Setup wizard to begin.", knownBuild;
    DWORD pid{};
    fs::path profileFile() const {
        return installation.data / L"profile.json";
    }
    void load() {
        auto runtimeManifest =
            registryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", L"ActiveRuntime");
        if (!runtimeManifest.empty())
            try {
                auto j = Json::parse(readFile(runtimeManifest, 65536));
                configuredRuntime =
                    wide(j.at("runtime").value("name", utf8(fs::path(runtimeManifest).stem().wstring())));
            } catch (...) {
                configuredRuntime = L"unreadable active runtime manifest";
            }
        simulator = fs::path(registryString(HKEY_CURRENT_USER, registryKey, L"Simulator"));
        if (simulator.empty())
            simulator = discoverSim();
        knownBuild = simulator.empty() ? L"" : fileVersion(simulator);
        if (fs::exists(profileFile())) {
            try {
                profile = Profile::load(profileFile());
                haveProfile = true;
                manual = profile.manual;
                synthetic = profile.synthetic;
            } catch (...) {
                note = L"Profile is invalid. Use rollback or set up a new calibration.";
            }
        }
    }
    void log(std::wstring message) {
        note = std::move(message);
        auto file = installation.data / L"events.log";
        fs::create_directories(installation.data);
        if (fs::exists(file) && fs::file_size(file) > 128 * 1024) {
            auto old = file.parent_path() / L"events.previous.log";
            MoveFileExW(file.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
        std::ofstream f(file, std::ios::app | std::ios::binary);
        f << utc() << " " << utf8(note) << "\n";
    }
    bool compatible(const Profile& p) const {
        return p.runtime == xr.runtimeVersion && p.sim == sim.build && p.aircraft == sim.model() &&
               p.app == xr.app && p.exeBuild == utf8(knownBuild);
    }
    bool live() const {
        return xr.pid && xr.entry && xr.state == XR_SESSION_STATE_FOCUSED && xr.spaces == 3 && !xr.unsupported &&
               xr.lastFrame && GetTickCount64() - xr.lastFrame < 1000;
    }
    bool ready() const {
        return live() && sim.eligible(approvedCamera);
    }
    uint64_t nextId() {
        LARGE_INTEGER q;
        QueryPerformanceCounter(&q);
        id = std::max(id + 1, uint64_t(q.QuadPart));
        return id;
    }
    Command command(Op op, Pose pose = identity) {
        Command c;
        c.pid = pid;
        c.instance = xr.instance;
        c.session = xr.session;
        c.entry = xr.entry;
        c.id = nextId();
        c.op = op;
        c.pose = pose;
        c.expires = GetTickCount64() + 2500;
        return c;
    }
    void fail(std::wstring why) {
        if (step != Step::Idle && pid && token(xr) == attempt) {
            Status ignored{};
            auto c = command(Op::Abort);
            exchange(c, ignored);
        }
        stopPoints();
        if (pointTargetReady) {
            clearPointTarget();
            needsRecovery = true;
        }
        step = Step::Idle;
        previewDirty = false;
        waitingConfirm = false;
        lastApplied = false;
        paused = true;
        attempt = entry;
        log(std::move(why));
    }
    bool send(Op op, Step next, Pose p = identity, uint64_t marker = 0) {
        Status reply{};
        auto c = command(op, p);
        c.index = marker;
        if (!exchange(c, reply) || reply.reply != Result::Pending) {
            fail(L"Layer rejected the request or disconnected. Check the session, then retry while parked.");
            return false;
        }
        pendingId = c.id;
        step = next;
        expires = GetTickCount64() + 4500;
        return true;
    }
    void begin(Purpose why) {
        if (step != Step::Idle || pointMode != PointMode::None) {
            note = L"An alignment operation is in progress.";
            return;
        }
        if ((why == Purpose::Restore || why == Purpose::RoomRestore) && (!haveProfile || !compatible(profile))) {
            note = L"Calibrate this aircraft, runtime and simulator build first.";
            return;
        }
        const auto& p = why == Purpose::Verification ? candidate : profile;
        if (why == Purpose::RoomRestore && (!measuredRoomTarget || p.manual || p.synthetic)) return;
        if (why != Purpose::Setup) {
            approvedCamera = p.camera;
            manual = p.manual;
            synthetic = p.synthetic;
            expectedSignature = p.signature;
        }
        if (!ready()) {
            note = L"Wait for a focused VR session, valid room spaces and the parked PMDG captain view.";
            return;
        }
        if ((why == Purpose::Verification || why == Purpose::Restore) && p.points && !pointTargetReady) {
            note = L"Start Three buttons in Flight to locate the cockpit for this entry.";
            return;
        }
        if (why == Purpose::Restore && (needsRecovery || profile.recovery) && !profile.mount && !pointTargetReady) {
            note = L"Room recovery required. Check the room or approve a new setup view.";
            return;
        }
        purpose = why;
        mountRecheck = false;
        mountRetryAt = 0;
        lastApplied = false;
        waitingConfirm = false;
        attempt = entry;
        if (why == Purpose::Setup) {
            candidateActive = true;
            testing = false;
            tuning = false;
            sampledBase = false;
            expectedSignature = 0;
            canPreviewRecovery = false;
            tuningMount.reset();
            tuningPoints.reset();
            clearPointTarget();
            if (send(Op::ApproveView, Step::ApproveView, identity, hasSpaceSample() ? spaceMarker : 0))
                note = L"Reading the approved cockpit alignment.";
            return;
        }
        restoreTarget = (why == Purpose::RoomRestore || (pointTargetReady && p.points)) ? *measuredRoomTarget : p.k;
        if (why == Purpose::RoomRestore) resumeCandidate = false;
        if (why != Purpose::RoomRestore && p.mount) {
            mountOrigin = xr.originSerial;
            if (send(Op::MeasureMount, Step::MountRestore, identity, unsigned(p.mount->kind)))
                note = L"Locating the mounted right controller before aligning the cockpit.";
            return;
        }
        if (send(Op::Clear, Step::Clear))
            note = L"Checking tracking before removing the previous mapping at a frame boundary.";
    }
    void applied() {
        lastApplied = appliedThisEntry = true;
        step = Step::Idle;
        if (pointTargetReady && measuredRoomTarget && (purpose == Purpose::RoomRestore || purpose == Purpose::Verification || purpose == Purpose::Restore)) {
            sessionAnchor = k;
            needsRecovery = false;
            ownResetSettlesUntil = GetTickCount64() + 2000;
        }
        if ((purpose == Purpose::Restore && profile.mount) || (purpose == Purpose::Verification && candidate.mount)) {
            sessionAnchor = k;
            needsRecovery = stageCandidate = false;
            mountRetries = 0;
            ownResetSettlesUntil = GetTickCount64() + 2000;
        }
        if (purpose == Purpose::Setup) {
            tuning = true;
            candidateActive = true;
            startK = k;
            previewBefore = k;
            undo.clear();
            calibrationEntry = entry;
            log(canPreviewRecovery ? L"Current view approved. Choose Preview recovered reference to try the saved candidate."
                                   : L"Current view approved. Fine-tune the PFD and MCP, then select Record three buttons.");
        } else if (purpose == Purpose::Verification) {
            waitingConfirm = true;
            log(L"Alignment applied on a new VR entry. Check the physical panel points and confirm.");
        } else if (purpose == Purpose::RoomRestore)
            log(L"Measured cockpit alignment applied for this entry. Check the real controls. The saved calibration is intact.");
        else
            log(L"Alignment applied. Physical coincidence can be checked at the PFD and MCP.");
        MessageBeep(MB_OK);
    }
    void afterBaseline(Pose raw, unsigned signature) {
        auto flat = upright(raw);
        if (!flat) {
            fail(L"Head heading was near vertical or invalid. Retry while seated.");
            return;
        }
        baseline = *flat;
        sampledBase = true;
        if (expectedSignature && signature != expectedSignature) {
            fail(L"The observed reset sequence changed. Capture diagnostics and verify this build.");
            return;
        }
        if (purpose == Purpose::Verification && !candidate.manual && !candidate.signature && signature)
            candidate.signature = signature;
        k = restoreTarget;
        if (synthetic) {
            applied();
            return;
        }
        send(Op::Apply, Step::Apply, correction(baseline, k));
    }
    void manualConfirm() {
        if (step != Step::ManualWait)
            return;
        send(Op::Probe, Step::ProbeAfter);
        note = L"Checking that the head remained at the baseline.";
    }
    void transition() {
        if (step == Step::Idle)
            return;
        if (step == Step::Fresh && !sim.dialogKnown && live() && token(xr) == attempt &&
            GetTickCount64() <= expires)
            return;
        if (!ready() || token(xr) != attempt) {
            fail(L"Aircraft, focus, tracking session or parked camera changed. Restore when ready.");
            return;
        }
        if (step == Step::ManualWait) {
            if (GetTickCount64() > expires)
                fail(L"Manual confirmation expired. Retry the baseline.");
            return;
        }
        if (GetTickCount64() > expires) {
            fail(L"Timed out awaiting layer or simulator evidence. Use Diagnostics or the stationary manual "
                 L"baseline.");
            return;
        }
        if (step == Step::Fresh) {
            if (sim.freshSerial == lastFresh)
                return;
            send(Op::Trigger, Step::Mark);
            return;
        }
        if (xr.ack != pendingId)
            return;
        if (step == Step::Mark) {
            // The layer publishes the marker at its frame boundary, before the sole simulator write.
            if (xr.result != Result::Pending) {
                fail(L"Reset marker was not armed in time.");
                return;
            }
            if (!sim.reset()) {
                fail(L"Fresh camera state or SimConnect reset failed. Retry or use the manual binding.");
                return;
            }
            step = Step::Observe;
            return;
        }
        if (xr.result == Result::Pending || xr.result == Result::None)
            return;
        switch (step) {
        case Step::PointSample:
            finishPoint();
            return;
        case Step::MountTest:
        case Step::MountSave:
        case Step::MountRestore: {
            const bool saving = step == Step::MountSave;
            const bool checking = step == Step::MountTest;
            step = Step::Idle;
            if (xr.originSerial != mountOrigin || xr.result != Result::Sampled ||
                xr.mountPose == MountPose::None || !valid(xr.sample)) {
                if (!saving && !checking) needsRecovery = true;
                if (!saving && !checking && xr.result == Result::Timeout && !paused && mountRetries < 2 &&
                    (testing || profile.autoAlign)) {
                    ++mountRetries;
                    mountRetryAt = GetTickCount64() + 2500;
                    note = L"Waiting for the fixed right controller. Wake it in its mount. Tracking will retry automatically.";
                    return;
                }
                const wchar_t* reason = L"Right controller pose unavailable in MSFS.";
                if (xr.mountIssue == MountIssue::NoController) reason = L"VDXR reports no active right controller in MSFS.";
                if (xr.mountIssue == MountIssue::NoBinding) reason = L"MSFS provides no matching right controller grip or aim binding.";
                if (xr.mountIssue == MountIssue::WrongSource || xr.mountIssue == MountIssue::Profile) reason = L"Right controller interaction profile differs or is unsupported.";
                if (xr.mountIssue == MountIssue::Moving) reason = L"The right controller moved during the sample.";
                log(reason);
                return;
            }
            if (checking) {
                log(L"Right Touch controller tracked. Sample spread " + std::to_wstring(xr.scatter * 1000) +
                    L" mm. You can register its fixed mount while the cockpit is aligned.");
                return;
            }
            if (saving) {
                MountReference anchor{xr.mountPose, xr.sample, k};
                if (tuning) {
                    tuningMount = anchor;
                    if (saveAfterMount) { saveCandidate(); return; }
                } else {
                    Profile updated = profile;
                    updated.mount = anchor;
                    updated.points.reset();
                    updated.recovery = false;
                    updated.save(profileFile());
                    profile = updated;
                }
                log(tuning ? L"Controller measured for this calibration. Choose Verify alignment when the panels match."
                           : L"Fixed right controller saved. Each restore will measure the cockpit in its current room coordinates.");
                return;
            }
            const auto& ref = (purpose == Purpose::Verification ? candidate : profile).mount;
            if (!ref || ref->kind != xr.mountPose) { needsRecovery = true; return; }
            const auto delta = compose(xr.sample, inverse(ref->controller));
            const auto level = upright(delta);
            const auto target = upright(rebasePhysicalAnchor(ref->controller, xr.sample, ref->target));
            if (!level || !target || angle(delta.orientation, level->orientation) > rad(1)) {
                needsRecovery = true;
                log(L"Controller mount tilt changed. Reseat the controller and retry. The saved calibration is intact.");
                return;
            }
            restoreTarget = *target;
            send(Op::Clear, Step::Clear);
            return;
        }
        case Step::ApproveView: {
            if (xr.result != Result::Sampled) {
                fail(L"Tracking or the Spacebar reference changed. Check the current view and approve it again while parked.");
                return;
            }
            auto head = upright(xr.sample);
            if (!head || !valid(xr.sampleMapping)) {
                fail(L"Cannot read a level heading. Face forward and approve the view again.");
                return;
            }
            // MSFS recentered while seeing M * head. Preserve M exactly until the first intentional nudge.
            baseline = compose(xr.sampleMapping, *head);
            approvedHead = *head;
            if (resumeCandidate) {
                recoveredReference = k;
                canPreviewRecovery = true;
                resumeCandidate = false;
            }
            k = approvedHead;
            sampledBase = true;
            applied();
            return;
        }
        case Step::Clear:
            if (xr.result != Result::Applied)
                break;
            if (manual)
                send(Op::Probe, Step::ProbeBefore);
            else
                send(synthetic && purpose != Purpose::Setup ? Op::ArmSynthetic : Op::ArmBaseline, Step::Arm,
                     synthetic ? (purpose == Purpose::Preview
                                      ? k
                                      : (purpose == Purpose::Verification ? candidate : profile).k)
                               : identity);
            return;
        case Step::Arm:
            if (xr.result != Result::Ready)
                break;
            lastFresh = sim.freshSerial;
            if (!sim.refresh())
                break;
            step = Step::Fresh;
            return;
        case Step::Observe:
            if (xr.result != Result::Observed)
                break;
            afterBaseline(xr.sample, xr.signature);
            return;
        case Step::ProbeBefore:
            if (xr.result != Result::Sampled)
                break;
            manualBefore = xr.sample;
            step = Step::ManualWait;
            expires = GetTickCount64() + 20000;
            log(L"Hold still, press your existing VR recenter binding once, then confirm the visible reset with "
                L"Ctrl+Alt+Enter or Confirm reset.");
            MessageBeep(MB_OK);
            return;
        case Step::ProbeAfter:
            if (xr.result != Result::Sampled ||
                length(add(xr.sample.position, scale(manualBefore.position, -1))) > .003f ||
                angle(xr.sample.orientation, manualBefore.orientation) > rad(.15f)) {
                fail(L"Head moved during the manual baseline. Repeat while steady.");
                return;
            }
            afterBaseline(xr.sample, 0);
            return;
        case Step::Apply:
            if (xr.result == Result::Applied) {
                if (previewDirty && purpose == Purpose::Preview) {
                    previewDirty = false;
                    step = Step::Idle;
                    preview();
                } else
                    applied();
                return;
            }
            break;
        default:
            break;
        }
        fail(L"Layer could not complete the transaction (result " + std::to_wstring(unsigned(xr.result)) +
             L"). Check tracking and capture a reset trace.");
    }
    void edit(int axis, int sign) {
        if (!tuning || (step != Step::Idle && !(purpose == Purpose::Preview && step == Step::Apply)) || !ready())
            return;
        constexpr float mm[] = {.01f, .001f, .00025f}, deg[] = {1, .1f, .025f};
        Vec v{};
        if (axis == 0)
            v.x = mm[stepSize] * sign;
        if (axis == 1)
            v.y = mm[stepSize] * sign;
        if (axis == 2)
            v.z = mm[stepSize] * sign;
        auto next = nudge(startK, k, v, axis == 3 ? rad(deg[stepSize]) * sign : 0);
        if (!next) {
            note = L"Adjustment exceeds 1 m or 45 degrees from the starting reference.";
            return;
        }
        if (undo.size() == 256)
            undo.erase(undo.begin());
        undo.push_back(k);
        k = *next;
        preview();
    }
    void preview() {
        if (step == Step::Apply && purpose == Purpose::Preview) {
            previewDirty = true;
            return;
        }
        if (!ready() || step != Step::Idle)
            return;
        purpose = Purpose::Preview;
        attempt = entry;
        send(Op::Apply, Step::Apply, correction(baseline, k));
    }
    void previewRecoveredReference() {
        if (!canPreviewRecovery || !tuning || !ready() || step != Step::Idle) return;
        undo.push_back(k);
        k = recoveredReference;
        canPreviewRecovery = false;
        preview();
    }
    void saveCandidate() {
        if (!tuning || step != Step::Idle || !lastApplied || !ready())
            return;
        if (haveProfile && profile.mount && !tuningMount && !tuningPoints) { saveMount(true); return; }
        if (haveProfile && profile.points && !tuningPoints && !tuningMount) {
            note = L"Record the three buttons in Fine tune before verification.";
            return;
        }
        prepareCandidate();
        startVerification();
    }
    void prepareCandidate() {
        candidate = Profile{};
        candidate.k = k;
        candidate.mount = tuningMount;
        if (candidate.mount) candidate.mount->target = k;
        candidate.points = tuningPoints;
        if (candidate.points) candidate.points->target = k;
        candidate.camera = approvedCamera;
        candidate.signature = expectedSignature;
        candidate.sim = sim.build;
        candidate.runtime = xr.runtimeVersion;
        candidate.app = xr.app;
        candidate.exeBuild = utf8(knownBuild);
        candidate.aircraft = sim.model();
        candidate.manual = manual;
        candidate.synthetic = synthetic;
        candidate.verified = false;
    }
    void startVerification() {
        testing = true;
        paused = false;
        tuning = false;
        checks = 0;
        confirmedEntry = calibrationEntry = entry;
        log(L"Candidate held separately. Exit and re-enter VR in a different pose. Two distinct entries require "
            L"visual confirmation.");
    }
    void verify() {
        if (!testing || !waitingConfirm || entry == confirmedEntry || !ready() ||
            (candidate.points && (!pointTargetReady || !trackedHead() || token(xr) != pointEntry)))
            return;
        confirmedEntry = entry;
        waitingConfirm = false;
        if (++checks < 2) {
            log(L"First entry confirmed. Exit VR and re-enter once more from another position.");
            return;
        }
        candidate.verified = true;
        candidate.verifiedUtc = utc();
        candidate.recovery = false;
        candidate.autoAlign = !candidate.manual && !candidate.synthetic;
        if (candidate.mount || candidate.points) candidate.k = k;
        candidate.save(profileFile());
        profile = candidate;
        haveProfile = true;
        testing = candidateActive = needsRecovery = false;
        sessionAnchor = profile.k;
        stageCandidate = false;
        paused = false;
        log(L"Physical checks saved. Calibration verified on two separate entries.");
    }
    void clearPointTarget() {
        pointTargetReady = false;
        measuredRoomTarget.reset();
    }
    void tick(HWND owner) {
        if (sandbox)
            return;
        auto now = GetTickCount64();
        if (now - lastSearch >= 2000) {
            lastSearch = now;
            auto ids = simPids();
            pid = 0;
            if (ids.size() == 1 && !_wcsicmp(processPath(ids.front()).c_str(), simulator.c_str()))
                pid = ids.front();
            if (pid)
                sim.open(owner);
            else if (sim.conn)
                sim.disconnect();
        }
        if (now - lastPoll < (step == Step::Idle ? 350 : 35))
            return;
        lastPoll = now;
        Status update;
        Command c;
        c.pid = pid;
        if (!pid || !exchange(c, update)) {
            if (pointMode != PointMode::None) {
                stopPoints();
                log(L"Fingertip capture stopped because the layer disconnected. Start the sequence again.");
            }
            xr = {};
            clearPointTarget();
            if (step != Step::Idle)
                fail(L"Layer disconnected. Re-enter VR and restore while parked.");
            return;
        }
        consume(update);
    }
    void consume(const Status& update) {
        const bool recoveryStarted = update.recovery && !xr.recovery;
        const bool localChanged = token(xr) == token(update) && update.localOriginSerial != xr.localOriginSerial;
        xr = update;
        if (pointMode != PointMode::None && (!samePointContext() || recoveryStarted || localChanged)) {
            cancelPoints();
            log(L"Tracking, camera or room changed during capture. Start the sequence again while parked.");
        }
        if (pointTargetReady && (!live() || !trackedHead() || token(xr) != pointEntry || xr.originSerial != originSerial || recoveryStarted ||
            (localChanged && step == Step::Idle && GetTickCount64() > ownResetSettlesUntil))) {
            clearPointTarget();
            waitingConfirm = lastApplied = false;
            needsRecovery = true;
            if (step != Step::Idle) {
                fail(L"The tracking origin changed before alignment finished. Select Three buttons again.");
                originSerial = xr.originSerial;
                return;
            }
        }
        if (spaceMarker && (!sameSpaceContext() || !live() || !sim.eligible() ||
                            (xr.viewTick && (!tracked(xr.viewFlags) || GetTickCount64() - xr.viewTick >= 1000)) ||
                            (xr.ack >= spaceMarker && xr.rememberedId != spaceMarker)))
            spaceMarker = 0;
        auto newEntry = token(xr);
        const bool sessionChanged = std::get<0>(entry) != xr.pid || std::get<1>(entry) != xr.instance ||
                                    std::get<2>(entry) != xr.session;
        if (entry != newEntry) {
            if (step != Step::Idle)
                fail(L"Session changed during alignment.");
            if (sessionChanged) {
                sessionAnchor = haveProfile ? profile.k : identity;
                stageCandidate = false;
                resumeCandidate = false;
                originSerial = 0;
            }
            entry = newEntry;
            clearPointTarget();
            mountRecheck = false;
            mountRetries = 0;
            mountRetryAt = ownResetSettlesUntil = 0;
            appliedThisEntry = lastApplied = waitingConfirm = false;
            if (haveProfile && profile.points) needsRecovery = true;
        }
        if (xr.originSerial != originSerial || xr.recovery) {
            if (xr.originSerial != originSerial || recoveryStarted) {
                clearPointTarget();
            }
            const bool anchored = testing ? candidate.mount.has_value() : haveProfile && profile.mount && !candidateActive;
            if (anchored && (xr.originSerial != originSerial || (recoveryStarted && step == Step::Idle))) {
                waitingConfirm = lastApplied = false;
                needsRecovery = true;
                if (step != Step::Idle && xr.originSerial != originSerial) {
                    fail(L"Room changed during measurement. Retry the mounted controller in the parked cockpit.");
                    originSerial = xr.originSerial;
                    return;
                }
                if (step == Step::Idle) { mountRecheck = true; attempt = {}; }
            }
            if (xr.originSerial != originSerial)
                resumeCandidate = false;
            if (xr.originSerial != originSerial && xr.originKnown && xr.originSerial == originSerial + 1 &&
                haveProfile && !sessionChanged && (!needsRecovery || stageCandidate)) {
                sessionAnchor = rebased(xr.origin, sessionAnchor);
                stageCandidate = true;
            } else if (xr.originSerial != originSerial)
                stageCandidate = false;
            if (candidateActive && !(testing && (candidate.mount || candidate.points)) &&
                (xr.originSerial != originSerial || (xr.recovery && step == Step::Idle && (testing || tuning)))) {
                candidateActive = testing = tuning = waitingConfirm = false;
                stageCandidate = false;
                needsRecovery = true;
                fail(L"Room or tracking changed during calibration. The candidate was discarded. Recover while "
                     L"parked.");
                originSerial = xr.originSerial;
                return;
            }
            if (!needsRecovery && !candidateActive) {
                needsRecovery = true;
                log(L"Room or tracking changed. Automatic restore is on hold. Open Flight in the panel for recovery.");
            }
            originSerial = xr.originSerial;
        }
        if (step != Step::Idle) {
            transition();
            return;
        }
        if (pointMode != PointMode::None) return;
        if (!paused && !candidateActive && profile.mount && profile.autoAlign && localChanged &&
            GetTickCount64() >= ownResetSettlesUntil && ready()) {
            mountRecheck = true;
            attempt = {};
        }
        if (mountRetryAt && GetTickCount64() >= mountRetryAt) {
            mountRetryAt = 0;
            if (!paused && ready() && (testing || (!candidateActive && profile.autoAlign && profile.mount))) {
                mountRecheck = true;
                attempt = {};
            }
        }
        if (!live() || !sim.eligible() || attempt == entry)
            return;
        if (testing && compatible(candidate) && entry != calibrationEntry && entry != confirmedEntry && !paused) {
            if (candidate.points && !pointTargetReady) { attempt=entry; note=L"Start Three buttons for this verification entry."; return; }
            begin(Purpose::Verification);
        } else if (staged && haveProfile && !profile.points && !candidateActive && profile.autoAlign && !profile.manual &&
                   !profile.synthetic && (profile.mount || (!profile.recovery && !needsRecovery)) &&
                   !paused && (xr.sequence != xr.entry || mountRecheck) &&
                   compatible(profile))
            begin(Purpose::Restore);
    }
};
} // namespace alignvr
