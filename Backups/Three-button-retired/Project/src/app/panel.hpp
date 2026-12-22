#pragma once
#include "workflow.hpp"
namespace alignvr {
inline std::string setupHint(const Workflow& w, bool trackedNow) {
    if (!w.sim.conn) return "Waiting for the MSFS connection.";
    if (w.sim.exception) return utf8(w.sim.error);
    if (!w.xr.pid) return "Enter MSFS VR with the companion running. If already in VR, check that its OpenXR layer is enabled and restart MSFS after enabling it.";
    if (w.xr.unsupported) return "OpenXR reported an unsupported configuration. Check the companion diagnostics.";
    if (w.xr.spaces != 3) return "Waiting for STAGE and VIEW. Check VDXR and Stage tracking in Virtual Desktop.";
    if (!w.live()) return "Return focus to MSFS VR and keep the headset awake.";
    if (!trackedNow) return "Waiting for the headset to report tracked position and orientation.";
    if (w.step != Step::Idle) return "An alignment operation is already in progress.";
    if (w.candidateActive) return "A calibration is already open. Return to Fine tune or finish the entry checks.";
    if (!w.sim.received || GetTickCount64() - w.sim.received >= 2200) return "Waiting for fresh aircraft and camera data.";
    if (w.sim.model().empty()) return "Load the PMDG 737-800.";
    if (!w.sim.running || w.sim.paused || !w.sim.dialogKnown || w.sim.dialog) return "Resume the flight and close simulator menus.";
    if (!w.sim.camera.onGround || !std::isfinite(w.sim.camera.knots) || std::abs(w.sim.camera.knots) >= 1.)
        return "Park the aircraft and hold it stationary.";
    return "Select the ordinary captain pilot view.";
}
inline Json panelState(const Workflow& w) {
    const bool idle = w.step == Step::Idle;
    const bool trackedNow = w.xr.viewTick && GetTickCount64() - w.xr.viewTick < 1000 && tracked(w.xr.viewFlags);
    const bool cockpit = w.live() && w.sim.eligible() && trackedNow;
    const bool ready = cockpit && w.sim.eligible(w.approvedCamera);
    const bool matching = w.haveProfile && w.compatible(w.profile);
    const bool free = idle && !w.candidateActive;
    const bool edit = ready && w.tuning && idle;
    std::vector<std::string> actions;
    auto allow = [&](bool ok, const char* name) { if (ok) actions.emplace_back(name); };
    allow(cockpit && free && (!w.resumeCandidate || ready), "start");
    allow(cockpit && free && matching && !w.resumeCandidate, "fine");
    allow(cockpit && free && matching && !w.profile.points && w.sim.eligible(w.profile.camera) &&
          (w.profile.mount || (!w.needsRecovery && !w.profile.recovery)), "restore");
    allow(cockpit && w.canSaveMount(), "saveMount");
    allow(ready && free, "checkMount");
    allow(ready && free && matching && w.measuredRoomTarget && !w.pointTargetReady && !w.profile.manual && !w.profile.synthetic, "applyRoom");
    allow(free && w.haveProfile && w.profile.mount && !w.resumeCandidate, "removeMount");
    allow(ready && idle && w.candidateActive && !w.testing && (!w.tuning || !w.lastApplied), "retry");
    for (auto name : {"left","right","down","up","forward","back","yawLeft","yawRight","step","reset"})
        allow(edit, name);
    allow(edit && !w.undo.empty(), "undo");
    allow(edit && w.tuning && w.lastApplied && (w.manual || w.synthetic || w.tuningMount), "save");
    allow(edit && w.canPreviewRecovery, "previewRecovery");
    allow(ready && w.step == Step::ManualWait, "manualConfirm");
    allow(ready && idle && w.testing && w.waitingConfirm, "verify");
    allow(ready && idle && w.testing && !w.waitingConfirm && w.entry != w.calibrationEntry &&
          w.entry != w.confirmedEntry && w.compatible(w.candidate) && !w.candidate.points, "retryVerify");
    allow(w.candidateActive || w.resumeCandidate, "cancel");
    allow(w.haveProfile || w.testing, "pause");
    allow(free && matching && !w.profile.manual && !w.profile.synthetic, "auto");
    allow(free && !w.resumeCandidate && !w.profile.mount, "manual");
    allow(free && ready && matching && !w.profile.points && w.stageCandidate && !w.resumeCandidate, "origin");
    allow(w.live() && idle && !w.xr.traceRunning, "trace");
    allow(w.live() && idle && !w.xr.traceRunning && w.xr.traceCount, "export");
    allow(w.canStartPoints(PointMode::Enroll), "recordPoints");
    allow(w.canStartPoints(PointMode::Restore), "usePoints");
    allow(w.canStartPoints(PointMode::Test), "testFinger");
    if (w.pointMode != PointMode::None) {
        actions = {"cancelPoints"};
        if (w.pointRetry && w.samePointContext()) actions.emplace_back("retryPoint");
    }
    const char* status = !w.xr.pid ? "Waiting for the OpenXR layer" :
        w.sim.exception ? "Simulator connection error" : w.xr.unsupported ? "Unsupported OpenXR configuration" : w.xr.spaces != 3 ? "Waiting for STAGE and VIEW" :
        !w.live() ? "Waiting for focused VR" : !trackedNow ? "Waiting for tracked headset" :
        !w.sim.eligible() ? "Park the PMDG 737-800 in the captain pilot view" :
        w.pointMode != PointMode::None ? "Measuring right index fingertip" :
        w.step == Step::MountSave || w.step == Step::MountRestore || w.step == Step::MountTest ? "Measuring fixed right controller" :
        w.step == Step::ManualWait ? "Waiting for your recenter" : !idle ? "Alignment in progress" :
        w.waitingConfirm ? "Check this VR entry" : w.testing ? "Waiting for another VR entry" :
        w.tuning ? "Fine-tuning the viewpoint" : w.resumeCandidate ? "Recovery baseline ready" :
        w.needsRecovery ? "Room recovery required" : w.lastApplied ? "Alignment applied" : "Ready";
    std::wstring note = w.sim.exception ? w.sim.error : w.note;
    if (w.xr.unsupported && w.xr.unknownExtension[0]) note = L"Unsupported extension " + wide(w.xr.unknownExtension);
    if (note == L"Open Setup wizard to begin.") note = L"Use Set up alignment when tracking and the captain view are ready.";
    const auto canStart = std::find(actions.begin(), actions.end(), "start") != actions.end();
    const auto delta = compose(inverse(w.startK), w.k);
    Json state = {{"status", status}, {"setupHint", canStart ? "" : setupHint(w, trackedNow)}, {"actions", actions}, {"note", utf8(note).substr(0, 650)},
        {"aircraft", w.sim.camera.title}, {"camera", w.sim.camera.index}, {"runtime", w.xr.runtime},
        {"spaceObserved", w.hasSpaceSample()}, {"entry", w.xr.entry}, {"checks", w.checks}, {"step", w.stepSize}, {"tuning", w.tuning},
        {"testing", w.testing}, {"paused", w.paused}, {"manual", w.manual}, {"recovery", w.needsRecovery},
        {"resume", w.resumeCandidate}, {"profile", w.haveProfile}, {"auto", matching && w.profile.autoAlign},
        {"mounted", w.tuning ? bool(w.tuningMount) : w.testing ? bool(w.candidate.mount) : bool(w.profile.mount)},
        {"pointMode", unsigned(w.pointMode)}, {"pointIndex", w.pointIndex}, {"pointRetry",w.pointRetry},
        {"pointRound", w.pointMode == PointMode::Enroll ? (w.confirmingTouches ? 2 : 1) : 0},
        {"reseat", !w.unmatchedRetouches.empty()}, {"placementMs", w.placementRemainingMs()}, {"seconds",w.pointSeconds()},
        {"hasPoints",w.testing ? bool(w.candidate.points) : bool(w.profile.points)}, {"trace", bool(w.xr.traceRunning)}, {"tracked", trackedNow},
        {"large", length(delta.position) > .25f || angle(delta.orientation, identity.orientation) > rad(15)},
        {"offset", {-delta.position.x * 1000, -delta.position.y * 1000, delta.position.z * 1000,
            -std::atan2(2.f * (delta.orientation.w * delta.orientation.y + delta.orientation.x * delta.orientation.z),
                      1.f - 2.f * (delta.orientation.y * delta.orientation.y + delta.orientation.z * delta.orientation.z)) * 180.f / 3.14159265f}}};
    return state;
}

// Each click consumes a short-lived ticket bound to the actual workflow/camera/VR context.
// Status reads can be repeated. A delayed or duplicated action cannot move the viewpoint twice.
struct PanelSession {
    std::string context, ticket;
    uint64_t until{}, serial{}, revision{};
    void refresh(const std::string& key, uint64_t now) {
        if (key != context || ticket.empty() || now >= until) {
            if (key != context) ++revision;
            context = key;
            LARGE_INTEGER counter;
            QueryPerformanceCounter(&counter);
            ticket = std::to_string(counter.QuadPart) + "-" + std::to_string(++serial);
            until = now + 5500;
        }
    }
    template<class Apply> Json receive(std::string_view bytes, Workflow& w, Apply apply) {
        auto request = Json::parse(bytes, nullptr, false);
        if (!request.is_object() || request.value("v", 0) != 1 || !request.contains("id") ||
            !request["id"].is_string() || request["id"].get_ref<const std::string&>().size() > 48)
            return nullptr;
        auto state = panelState(w);
        auto key = [&]() {
            return Json::array({w.xr.pid, w.xr.instance, w.xr.session, w.xr.entry, w.xr.originSerial,
                w.sim.camera.index, w.sim.camera.title, state["actions"], w.hasSpaceSample() ? w.spaceMarker : 0, w.checks, w.stepSize,
                w.paused, w.manual, w.resumeCandidate, state["large"], state["auto"], state["pointIndex"], state["pointMode"], state["pointRound"], w.pointDue,
                poseJson(w.k)}).dump(-1, ' ', false, Json::error_handler_t::replace);
        };
        const auto now = GetTickCount64();
        refresh(key(), now);
        auto action = request.value("action", std::string{});
        std::string feedback;
        if (action != "status") {
            const auto& actions = state.at("actions");
            if (request.value("ticket", std::string{}) != ticket || std::find(actions.begin(), actions.end(), action) == actions.end())
                feedback = "The flight or controls changed. Check the current status and try again.";
            else {
                ticket.clear();
                try { apply(action); } catch (const std::exception& e) { feedback = e.what(); }
                state = panelState(w);
                refresh(key(), now);
            }
        }
        state["context"] = revision;
        state["ticket"] = ticket;
        state["id"] = request["id"];
        state["v"] = 1;
        state["feedback"] = feedback;
        return state;
    }
};
} // namespace alignvr
