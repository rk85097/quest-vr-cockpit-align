#include "../src/app/panel.hpp"
#include "../src/layer/control.hpp"
#include <iostream>
using namespace alignvr;
namespace {
Controller* runtime;
bool acknowledge = true;
int resets{};
bool freshRequested{};
int checks{};
bool tracking = true;
Pose headAtReset{identity};
XrTime headTurnTime{};
void require(bool ok, const char* msg) {
    ++checks;
    if (!ok)
        throw std::runtime_error(msg);
}
Pose controllerPose{identity};
Pose controllerOffset{yaw(rad(12)), {.023f, .011f, -.008f}};
bool controllerTracked = true;
int trackers{}, jointReads{};
bool optical = true, tipTracked = true, tipMoving = false;
Vec fingertip{};
XrResult XRAPI_CALL createHand(XrSession, const XrHandTrackerCreateInfoEXT* info, XrHandTrackerEXT* out) {
    auto source = static_cast<const XrHandTrackingDataSourceInfoEXT*>(info->next);
    require(info->hand == XR_HAND_RIGHT_EXT && source && source->requestedDataSourceCount == 1 &&
            *source->requestedDataSources == XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT, "optical right hand requested");
    ++trackers; *out = (XrHandTrackerEXT)29; return XR_SUCCESS;
}
XrResult XRAPI_CALL destroyHand(XrHandTrackerEXT) { --trackers; return XR_SUCCESS; }
XrResult XRAPI_CALL readHand(XrHandTrackerEXT, const XrHandJointsLocateInfoEXT* info, XrHandJointLocationsEXT* out) {
    require(info->baseSpace == runtime->stage, "right index measured in raw stage");
    ++jointReads;
    auto* source = static_cast<XrHandTrackingDataSourceStateEXT*>(out->next);
    out->isActive = source->isActive = XR_TRUE;
    source->dataSource = optical ? XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT : XR_HAND_TRACKING_DATA_SOURCE_CONTROLLER_EXT;
    auto& tip = out->jointLocations[XR_HAND_JOINT_INDEX_TIP_EXT];
    tip.locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT | (tipTracked ? XR_SPACE_LOCATION_POSITION_TRACKED_BIT : 0);
    tip.pose.position = fingertip;
    if (tipMoving && jointReads % 2) tip.pose.position.x += .02f;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL interaction(XrSession, XrPath hand, XrInteractionProfileState* state) {
    state->interactionProfile = hand == 21 ? 22 : XR_NULL_PATH;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL locateRaw(XrSpace space, XrSpace, XrTime time, XrSpaceLocation* out) {
    if (space == (XrSpace)25) {
        out->locationFlags = controllerTracked ? trackingBits : 3;
        out->pose = compose(controllerPose, controllerOffset);
        return XR_SUCCESS;
    }
    out->pose = headAtReset;
    if (headTurnTime && time >= headTurnTime) {
        out->pose.orientation = yaw(rad(32));
        out->pose.position.x += .12f;
    }
    out->locationFlags = tracking ? trackingBits : 3;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL dispose(XrSpace) {
    return XR_SUCCESS;
}
} // namespace
// SDK test doubles are linked into this test process only.
extern "C" HRESULT SimConnect_Close(HANDLE) {
    return S_OK;
}
extern "C" HRESULT SimConnect_RequestSystemState(HANDLE, SIMCONNECT_DATA_REQUEST_ID, const char*) {
    return S_OK;
}
extern "C" HRESULT SimConnect_RequestDataOnSimObject(HANDLE, SIMCONNECT_DATA_REQUEST_ID,
                                                     SIMCONNECT_DATA_DEFINITION_ID, SIMCONNECT_OBJECT_ID,
                                                     SIMCONNECT_PERIOD, SIMCONNECT_DATA_REQUEST_FLAG, DWORD, DWORD,
                                                     DWORD) {
    freshRequested = true;
    return S_OK;
}
extern "C" HRESULT SimConnect_SetDataOnSimObject(HANDLE, SIMCONNECT_DATA_DEFINITION_ID, SIMCONNECT_OBJECT_ID,
                                                 SIMCONNECT_DATA_SET_FLAG, DWORD, DWORD size, void* value) {
    require(size == sizeof(int) && *(int*)value == 1, "unexpected simulator write");
    ++resets;
    if (acknowledge) {
        runtime->onQuery(runtime->clock);
        runtime->onReference(XR_REFERENCE_SPACE_TYPE_LOCAL);
    }
    return S_OK;
}
extern "C" HRESULT SimConnect_GetLastSentPacketID(HANDLE, DWORD* id) {
    *id = 71;
    return S_OK;
}
int main() {
    try {
        Controller c;
        runtime = &c;
        c.api.LocateSpace = locateRaw;
        c.api.DestroySpace = dispose;
        c.session = (XrSession)1;
        c.view = (XrSpace)2;
        c.stage = (XrSpace)3;
        c.mapping.session = c.session;
        c.mapping.stage = c.stage;
        c.status.instance = allocateInstanceId();
        require(c.status.instance != 0, "instance identity available");
        c.status.session = 3;
        c.status.entry = 1;
        c.status.state = XR_SESSION_STATE_FOCUSED;
        c.status.spaces = 3;
        c.status.pid = GetCurrentProcessId();
        c.status.runtimeVersion = XR_MAKE_VERSION(1, 1, 0);
        strcpy_s(c.status.app, "Test simulator");
        strcpy_s(c.status.runtime, "VirtualDesktopXR");
        c.server = std::thread(&Controller::serve, &c);
        struct Stop {
            Controller& c;
            ~Stop() {
                c.shutdown();
            }
        } stop{c};
        for (int i = 0; i < 100 && !WaitNamedPipeW(pipeName(c.status.pid).c_str(), 50); i++)
            Sleep(2);
        Workflow w;
        w.staged = true;
        w.installation.data = fs::current_path() / L"workflow-test";
        w.pid = c.status.pid;
        w.knownBuild = L"1.9.24.0";
        w.sim.conn = (HANDLE)7;
        w.sim.running = w.sim.dialogKnown = true;
        w.sim.build = "1.9.24.0";
        w.sim.aircraftFile = "SimObjects/airplanes/PMDG 737-800/aircraft.cfg";
        strcpy_s(w.sim.camera.title, "737-800 PAX BW");
        w.sim.camera.state = 2;
        w.sim.camera.substate = 1;
        w.sim.camera.type = 1;
        w.sim.camera.index = 2;
        w.sim.camera.onGround = 1;
        bool render = true;
        auto pump = [&] {
            if (freshRequested) {
                w.sim.fresh = w.sim.received = GetTickCount64();
                ++w.sim.freshSerial;
                w.sim.dialogKnown = true;
                freshRequested = false;
            }
            w.sim.received = GetTickCount64();
            c.frame(c.clock + 11000000, render);
            if (c.validSince)
                c.validSince = GetTickCount64() - (c.count >= 10 ? 1000 : 600);
            Command query;
            query.pid = w.pid;
            Status out{};
            require(exchange(query, out), "named pipe round trip");
            w.consume(out);
        };
        auto run = [&] {
            for (int i = 0; i < 16; i++)
                pump();
        };
        pump();
        require(w.ready(), "focused, tracked-space-capable cockpit");
        w.sim.camera.type = 2;
        w.begin(Purpose::Setup);
        require(w.step == Step::Idle && !resets, "instrument view excluded");
        w.sim.camera.type = 1;
        w.sim.camera.state = 3;
        require(!w.ready(), "external excluded");
        w.sim.camera.state = 2;
        w.sim.camera.index = 5;
        require(!w.ready(), "copilot excluded");
        w.sim.camera.index = 2;
        // STRING256, five INT32s and one FLOAT64 are consecutive in the production wire definition.
        std::array<unsigned char, 284> cameraPacket{};
        memcpy(cameraPacket.data(), &w.sim.camera, 276);
        double movingSpeed = 20;
        memcpy(cameraPacket.data() + 276, &movingSpeed, sizeof(movingSpeed));
        constexpr size_t dataStart = offsetof(SIMCONNECT_RECV_SIMOBJECT_DATA, dwData);
        alignas(SIMCONNECT_RECV_SIMOBJECT_DATA) std::array<unsigned char, dataStart + 284> message{};
        auto packet = reinterpret_cast<SIMCONNECT_RECV_SIMOBJECT_DATA*>(message.data());
        packet->dwRequestID = packet->dwDefineID = 1;
        packet->dwDefineCount = 7;
        memcpy(message.data() + dataStart, cameraPacket.data(), cameraPacket.size());
        require(!w.sim.readCamera(packet, message.size() - 1), "truncated production camera data rejected");
        require(w.sim.readCamera(packet, message.size()), "complete production camera packet accepted");
        require(w.sim.camera.knots == 20, "decode actual SimConnect camera packet layout");
        require(!w.ready(), "moving aircraft excluded");
        w.sim.camera.knots = 0;
        w.sim.running = false;
        require(!w.ready(), "menu excluded");
        w.sim.running = true;
        w.sim.dialog = true;
        require(!w.ready(), "dialog excluded");
        w.sim.dialog = false;
        w.sim.aircraftFile = "other";
        require(!w.ready(), "aircraft mismatch");
        w.sim.aircraftFile = "SimObjects/airplanes/PMDG 737-800/aircraft.cfg";
        w.approvedCamera = 2;
        headAtReset.position = {.2f,1.55f,.1f};
        w.synthetic = true; // Even the opt-in legacy restore strategy cannot reset the approved setup view.
        w.begin(Purpose::Setup);
        run();
        require(w.tuning && !resets && !c.status.active, "approval without a marker only reads the current pose");
        require(length(add(w.k.position, scale(headAtReset.position,-1))) < .00001f, "current upright reference");

        Pose priorMapping{yaw(rad(8)), {.025f,0,-.012f}};
        require(c.map(&priorMapping, c.clock), "existing paired mapping");
        auto generation = c.mapping.generation.load();
        w.rememberSpace();
        // The pilot turns towards the toolbar after the Space notification, even before the next frame.
        headTurnTime = c.clock + 1;
        run();
        require(w.hasSpaceSample(), "Spacebar sample available on this VR entry");
        const auto originalMarker = w.spaceMarker;
        w.begin(Purpose::Setup);
        run();
        require(w.tuning && w.lastApplied && resets == 0, "approval preserves manual simulator recenter");
        require(c.mapping.generation.load() == generation && c.status.active, "approval preserves existing routed view");
        require(length(add(w.k.position, scale(headAtReset.position,-1))) < .00001f &&
                angle(w.k.orientation, headAtReset.orientation) < .00001f, "uses Spacebar pose despite later turn");
        auto kept = correction(w.baseline, w.k);
        require(length(add(kept.position,scale(priorMapping.position,-1))) < .00001f &&
                angle(kept.orientation,priorMapping.orientation) < .00001f, "nudges compose from the approved view");
        // Drive a nudge through the toolbar protocol with a real local IPC preview.
        PanelSession panel;
        w.xr.viewTick = GetTickCount64();
        w.xr.viewFlags = trackingBits;
        auto request = [&](std::string action, std::string ticket = {}) {
            const Json msg = {{"id", "panel-1"}, {"v", 1}, {"action", action}, {"ticket", ticket}};
            return panel.receive(msg.dump(), w, [&](const std::string& name) {
                require(name == "right", "only an available nudge dispatched");
                w.edit(0, 1);
            });
        };
        auto firstTicket = request("status").at("ticket").get<std::string>();
        auto result = request("right", firstTicket);
        require(result.at("feedback") == "", "ready nudge accepted");
        require(std::abs(result.at("offset")[0].get<float>() - 1.f) < .001f, "displayed signed viewpoint offset");
        require(request("right", firstTicket).at("feedback") != "", "duplicate nudge rejected");
        run();
        w.xr.viewTick = GetTickCount64();
        w.xr.viewFlags = trackingBits;
        auto beforeMove = request("status").at("ticket").get<std::string>();
        w.sim.camera.knots = 3;
        require(request("right", beforeMove).at("feedback") != "", "movement invalidates a pending click");
        w.sim.camera.knots = 0;
        auto validAgain = request("status").at("ticket").get<std::string>();
        panel.until = 0;
        require(request("right", validAgain).at("feedback") != "", "expired action not applied");
        require(request("uninstall", request("status").at("ticket")).at("feedback") != "", "desktop-only commands rejected");
        require(resets == 0 && w.k.position.x < headAtReset.position.x, "paired preview without reset");
        require(!w.hasSpaceSample(), "a changed mapping invalidates the earlier Spacebar sample");
        auto staleApproval = w.command(Op::ApproveView);
        staleApproval.index = originalMarker;
        Status answer{};
        require(exchange(staleApproval, answer) && answer.reply == Result::Pending, "check stale marker on frame");
        const auto beforeStale = c.mapping.generation.load();
        run();
        require(w.xr.result == Result::Stale && c.mapping.generation.load() == beforeStale && !resets,
                "obsolete approval cannot change the view");
        w.synthetic = false; // Qualify ordinary native restore across independent VR entries.
        w.saveCandidate();
        require(w.testing && !w.haveProfile, "candidate not committed");
        run();
        require(resets == 0, "duplicate entry no reset");
        for (int i = 0; i < 2; i++) {
            {
                std::lock_guard guard(c.control);
                if (i == 0) {
                    // Simulate unloading and reloading the layer inside the same MSFS process.
                    const auto oldInstance = c.status.instance;
                    c.status.instance = allocateInstanceId();
                    require(c.status.instance && c.status.instance != oldInstance && c.status.entry == 1,
                            "new instance distinguishes two first entries with the same PID");
                    c.status.sequence = 0;
                } else {
                    ++c.status.entry;
                }
            }
            run();
            require(w.waitingConfirm, "new entry transaction completed");
            require(w.candidate.signature == XR_REFERENCE_SPACE_TYPE_LOCAL, "learn and check signature on verification");
            w.verify();
            if (i == 0)
                require(!w.haveProfile, "one physical check insufficient");
        }
        require(w.haveProfile && w.profile.verified && w.profile.autoAlign && resets == 2,
                "two real generations and explicit checks");
        auto saved = Profile::load(w.profileFile());
        require(saved.k.position.x == w.k.position.x, "persist K");
        run();
        require(resets == 2, "idempotent entry");
        c.status.state = XR_SESSION_STATE_VISIBLE;
        run();
        c.status.state = XR_SESSION_STATE_FOCUSED;
        run();
        require(resets == 2, "focus flap");
        w.paused = true;
        ++c.status.entry;
        run();
        require(resets == 2, "paused");
        w.paused = false;
        w.attempt = w.entry;
        ++c.status.entry;
        w.sim.build = "changed";
        run();
        require(resets == 2, "different build");
        w.sim.build = saved.sim;
        run();
        require(resets == 3 && w.lastApplied, "automatic restore");
        w.attempt = {};
        w.appliedThisEntry = false;
        run();
        require(resets == 3, "layer remembers consumed entry on UI restart");
        w.begin(Purpose::Restore);
        run();
        require(resets == 4 && w.lastApplied, "deliberate restore");
        tracking = false;
        w.begin(Purpose::Restore);
        run();
        require(w.paused && !w.lastApplied && resets == 4, "inferred tracking blocks reset");
        tracking = true;
        w.needsRecovery = false;
        w.paused = false;
        acknowledge = false;
        w.begin(Purpose::Restore);
        run();
        require(!w.lastApplied && w.step == Step::Observe, "delivery does not imply success");
        c.deadline = 0;
        run();
        require(w.step == Step::Idle && w.paused && !w.lastApplied, "unacknowledged reset timed out");
        acknowledge = true;
        Command invalid = w.command(Op::Apply);
        invalid.bytes = 16;
        Status rejection{};
        require(exchange(invalid, rejection) && rejection.reply == Result::Stale, "malformed IPC refused");
        auto old = w.command(Op::Apply);
        --old.session;
        require(exchange(old, rejection) && rejection.reply == Result::Stale, "stale session refused");
        w.needsRecovery = false;
        w.paused = false;
        w.begin(Purpose::Restore);
        pump();
        ++c.status.session;
        pump();
        require(w.step == Step::Idle && w.paused, "session loss during command");
        run();
        auto room = w.xr;
        const auto savedProfile = readFile(w.profileFile(), 65536);
        const auto beforeRecovery = resets;
        w.needsRecovery = false;
        w.paused = false;
        w.sessionAnchor = w.profile.k;
        w.attempt = w.entry;
        room.origin.orientation = yaw(rad(90));
        room.originKnown = room.recovery = 1;
        ++room.originSerial;
        w.consume(room);
        require(w.needsRecovery && w.stageCandidate &&
                angle(w.sessionAnchor.orientation, rebased(room.origin, w.profile.k).orientation) < .0001f,
                "an observed ninety-degree room change supplies a recovery candidate");
        w.resumeCandidate = true;
        room.originKnown = 0;
        ++room.originSerial;
        w.consume(room);
        require(w.needsRecovery && !w.stageCandidate && !w.resumeCandidate,
                "an unknown room change invalidates the unapproved recovery reference");
        ++room.instance;
        room.originSerial = room.recovery = 0;
        w.consume(room);
        room.originKnown = room.recovery = 1;
        ++room.originSerial;
        w.consume(room);
        require(w.needsRecovery && !w.stageCandidate && w.step == Step::Idle && resets == beforeRecovery,
                "a later change measured in the new room cannot reconstruct an offline recenter");
        require(readFile(w.profileFile(), 65536) == savedProfile, "room recovery preserves the verified file");
        // A fixed controller stays put in the cockpit as the pilot moves. Recreate the room
        // coordinates between entries and load the saved calibration from disk.
        c.status.recovery = 0;
        c.status.originSerial = 0;
        c.status.instance = room.instance + 1;
        w.attempt = token(c.status);
        w.needsRecovery = w.paused = false;
        w.profile = saved;
        pump();
        w.begin(Purpose::Restore);
        run();
        c.api.GetCurrentInteractionProfile = interaction;
        c.mount.hand = 21; c.mount.profiles[0].path = 22; c.mount.grip = 23; c.mount.aim = 24;
        c.mount.created(c.api,(XrActionSet)28,(XrAction)26,XR_ACTION_TYPE_POSE_INPUT);
        XrActionSuggestedBinding pair[] = {{(XrAction)26, 23}, {(XrAction)26, 27}};
        XrInteractionProfileSuggestedBinding info{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        info.interactionProfile = 22;
        info.countSuggestedBindings = 2;
        info.suggestedBindings = pair;
        c.mount.suggested(c.api,info);
        XrActionSpaceCreateInfo action{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        action.action = (XrAction)26; action.poseInActionSpace = controllerOffset;
        c.mount.add((XrSpace)25, action);
        MountPose kind{};
        Pose measured{};
        require(!c.mount.locate(c.api,c.session,c.stage,c.clock,kind,measured), "ambiguous two-handed space rejected");
        c.mount.remove((XrSpace)25);
        action.subactionPath = 21;
        c.mount.add((XrSpace)25, action);
        controllerPose = {yaw(rad(-21)), {.26f,.82f,-.77f}};
        const auto registered = controllerPose;
        require(w.canSaveMount(), "verified alignment is active for mount enrollment");
        w.saveMount();
        run();
        w.profile = Profile::load(w.profileFile());
        require(w.profile.mount && length(add(w.profile.mount->controller.position,scale(registered.position,-1))) < .00001f,
                "fixed right grip saved with simulator action-space offset removed");
        const Pose roomTurn{yaw(rad(90)),{-.3f,.02f,.81f}};
        controllerPose = compose(roomTurn, registered);
        const auto mountFile = readFile(w.profileFile(),65536);
        const int initialResets = resets;
        headAtReset = {yaw(rad(-34)),{.55f,1.28f,-.44f}};
        ++c.status.instance; c.status.entry = 1; c.status.sequence = 0;
        w.needsRecovery = true;
        run(); run();
        const auto expected = compose(roomTurn, saved.k);
        require(resets == initialResets + 1 && w.lastApplied && !w.needsRecovery &&
                angle(expected.orientation,w.k.orientation) < .00001f &&
                length(add(expected.position,scale(w.k.position,-1))) < .00001f,
                "fresh instance after ninety-degree recenter restores from mount while pilot looks elsewhere");
        require(readFile(w.profileFile(),65536) == mountFile, "automatic restore does not accumulate drift in saved mount");
        w.rememberSpace();
        run(); run();
        require(resets == initialResets + 2 && w.lastApplied, "physical MSFS Space notification schedules one anchored restore");
        w.ownResetSettlesUntil = 0;
        ++c.status.localOriginSerial;
        run(); run(); run();
        require(resets == initialResets + 3 && w.lastApplied, "observed local recenter is handled once");
        ++c.status.entry; controllerTracked = false;
        pump(); pump(); c.deadline = 0; run();
        require(resets == initialResets + 3 && w.needsRecovery && w.step == Step::Idle && w.mountRetryAt,
                "sleeping controller defers automatic measurement without writing a reset");
        controllerTracked = true;
        w.mountRetryAt = GetTickCount64();
        run(); run();
        require(w.lastApplied && resets == initialResets + 4, "automatic acquisition after controller wakes");
        controllerPose.orientation = product({std::sin(rad(4)),0,0,std::cos(rad(4))},controllerPose.orientation);
        w.begin(Purpose::Restore); run(); run();
        require(!w.lastApplied && resets == initialResets + 4 && w.needsRecovery, "incorrect controller tilt refuses reset");
        w.measuredRoomTarget = expected;
        w.begin(Purpose::RoomRestore); run();
        require(w.lastApplied && resets == initialResets + 5 && angle(w.k.orientation,expected.orientation) < .00001f,
                "measured origin can restore this entry without a manual recenter");
        w.profile = saved;
        w.begin(Purpose::Setup);
        run();
        w.checkMount(); // A diagnostic cannot interrupt an active calibration.
        require(w.tuning && w.step == Step::Idle, "fine tuning remains active");
        w.saveMount();
        run();
        require(w.tuningMount && !w.profile.mount, "registration during fine tuning stays in the candidate");
        w.saveCandidate();
        require(w.testing && w.candidate.mount, "candidate carries controller calibration into verification");
        for (int i = 0; i < 2; ++i) {
            ++c.status.instance;
            c.status.entry = 1; c.status.sequence = 0;
            controllerPose = compose(roomTurn,controllerPose);
            run(); run();
            require(w.waitingConfirm, "mounted candidate applied before pilot confirmation");
            w.verify();
        }
        require(!w.testing && Profile::load(w.profileFile()).mount.has_value(),
                "two confirmations commit controller reference and physically verified calibration");
        c.status.tipAvailable = 1;
        c.api.CreateHandTrackerEXT = createHand;
        c.api.DestroyHandTrackerEXT = destroyHand;
        c.api.LocateHandJointsEXT = readHand;
        c.viewFlags = trackingBits;
        c.viewTick = GetTickCount64();
        pump();
        auto sample = [&](Vec position, bool lift = true) {
            fingertip = position;
            const int readsBefore = jointReads;
            if (!w.unmatchedRetouches.empty() && lift) fingertip.y += .04f;
            c.viewTick = GetTickCount64();
            pump();
            require(trackers == 1 && tipCapture(c.task), "one capture tracker opened");
            const bool repeat = c.task == Op::ResampleTip;
            const uint64_t start = GetTickCount64() - tipHoldMs;
            c.requestedMarker = start;
            fingertip = position;
            c.sampleTip(c.clock, start - 1);
            if (!repeat) require(jointReads == readsBefore, "placement interval excludes all early joint reads");
            for (unsigned ms = 0; ms <= tipHoldMs && c.busy; ms += 10) {
                require(trackers == 1, "collect for the entire half-second");
                c.clock += 10000000;
                c.sampleTip(c.clock, start + ms);
                if (ms < tipHoldMs) require(c.status.result != Result::Sampled, "no early fingertip acceptance");
            }
            require(trackers == 0, "capture releases tracker before the next point");
            pump();
        };
        // Work through enrollment, invalid samples, two independent entries and a cold profile load.
        w.haveProfile = false; w.profile = {}; w.needsRecovery = false;
        w.begin(Purpose::Setup); run();
        const Pose enrolledSeat = w.k;
        const int beforeTouch = resets;
        const Points buttons{{{-.4f,1.3f,-.1f},{.36f,1.3f,-.1f},{0,1.04f,-.36f}}};
        const auto startTest = GetTickCount64();
        w.startPoints(PointMode::Test);
        require(w.pointDue >= startTest + 5000 && w.pointDue <= GetTickCount64() + 5000,
                "fingertip capture is scheduled five seconds after starting");
        optical = false; sample(buttons[0]); optical = true;
        require(w.pointRetry && resets==beforeTouch && c.status.tipIssue == TipIssue::NoOpticalHand, "reject controller-derived hand");
        w.retryPoint(); tipTracked=false; sample(buttons[0]); tipTracked=true;
        require(w.pointRetry && c.status.tipIssue == TipIssue::Untracked, "reject inferred location");
        w.retryPoint(); tipMoving=true; sample(buttons[0]); tipMoving=false;
        require(w.pointRetry && c.status.tipIssue == TipIssue::Moving, "moving fingertip rejected");
        w.retryPoint();
        const auto placementEnd = w.pointDue;
        const int initialReads = jointReads;
        uint64_t firstReadAt{};
        while (w.pointMode == PointMode::Test && !w.pointRetry && GetTickCount64() < placementEnd + 1800) {
            const auto now = GetTickCount64();
            c.viewTick = now;
            c.clock = XrTime(now) * 1000000 - 11000000;
            pump();
            if (!firstReadAt && jointReads > initialReads) firstReadAt = GetTickCount64();
            if (GetTickCount64() < placementEnd) require(jointReads==initialReads, "no sampling during five seconds of placement");
            Sleep(8);
        }
        require(firstReadAt >= placementEnd && c.status.sampleTick >= placementEnd + tipHoldMs,
                "real-time capture begins after placement and ends after the half-second hold");
        require(w.pointMode==PointMode::None && resets==beforeTouch && w.tuning, "read-only test retains aligned view");
        w.startPoints(PointMode::Enroll);
        for (auto button:buttons) sample(button);
        require(!w.testing && w.confirmingTouches && w.pointIndex==0 && !w.tuningPoints, "one round cannot enroll");
        // A just-outside pair must fail; a third touch can confirm the second instead of the first.
        Vec miss = add(buttons[0],{.0052f,0,0});
        sample(miss);
        require(!w.testing && !w.pointRetry && w.pointIndex==0 && w.unmatchedRetouches.size()==1, "repeat only disagreeing guide");
        sample(miss,false);
        require(w.pointRetry && w.pointIndex==0 && c.status.tipIssue==TipIssue::StillSeated,"holding one touch twice cannot qualify");
        w.retryPoint(); sample(add(miss,{.001f,0,0}));
        const auto averagedFirst = add(miss,{.0005f,0,0});
        require(w.pointIndex==1 && length(difference(w.touches[0],averagedFirst))<.00001f,"average the agreeing independent pair");
        sample(add(buttons[1],{0,.008f,0}));
        require(w.pointIndex==1 && w.unmatchedRetouches.size()==1, "an accepted guide survives another guide's mismatch");
        sample(buttons[1]);
        sample(add(buttons[2],{.005f,0,0}));
        require(w.testing && w.candidate.points && !w.haveProfile && resets==beforeTouch, "qualify all guides before verification without a reset");
        const Points qualified = w.candidate.points->positions;
        require(qualified[2].x == .0025f, "exactly 5 mm qualifies and contributes its midpoint");
        for (int i=0;i<3;++i) {
            ++c.status.instance; c.status.entry=1; c.status.sequence=0;
            c.viewTick=GetTickCount64(); run();
            require(resets==beforeTouch+i && w.canStartPoints(PointMode::Restore), "each entry waits for all three touches");
            const Pose touchRoom{yaw(rad(90.f*(i+1))),{.5f,.12f,-.4f}};
            auto moved = [&](Vec v){ return add(touchRoom.position,rotate(touchRoom.orientation,v)); };
            w.startPoints(PointMode::Restore);
            if (i==0) {
                sample(moved(buttons[0])); sample(moved(buttons[1])); sample(moved(add(buttons[2],{0,.07f,0})));
                require(!w.pointTargetReady && resets==beforeTouch, "different triangle cannot reset the view");
                w.startPoints(PointMode::Restore); sample(moved(buttons[0]));
                ++c.status.originSerial; pump(); pump();
                require(w.pointMode==PointMode::None && !w.pointTargetReady && resets==beforeTouch,
                        "origin change invalidates partial sequence");
                w.startPoints(PointMode::Restore);
            }
            for (auto button:qualified) sample(moved(button));
            run(); run();
            auto target = compose(touchRoom,enrolledSeat);
            require(w.lastApplied && resets == beforeTouch+i+1 && length(difference(target.position,w.k.position)) < .00002f &&
                angle(target.orientation,w.k.orientation) < .00002f, "three points align shifted cockpit once");
            if (i<2) {
                require(w.waitingConfirm, "verification after application only"); w.verify();
                if (i==1) { w.profile=Profile::load(w.profileFile()); require(w.profile.points.has_value(),"button profile committed"); }
            }
        }
        auto reads = jointReads; run(); require(!trackers && jointReads==reads, "zero hand work while flying");
        std::cout << checks
                  << " workflow and real local IPC checks passed; simulator and XR downstream are test doubles.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << " after " << checks << " checks.\n";
        return 1;
    }
}
