#include "control.hpp"
#include <openxr/openxr_loader_negotiation.h>
#include <map>
#include <memory>

using namespace alignvr;
namespace {
struct Instance {
    PFN_xrGetInstanceProcAddr next{};
    PFN_xrDestroyInstance destroy{};
    bool selected{};
};
std::mutex instancesLock;
std::map<XrInstance, Instance> instances;
std::atomic<Controller*> active{};
struct ThreadFrame {
    Controller* owner{};
    XrTime time{};
};
thread_local ThreadFrame threadFrame;
XrTime frameForQuery(Controller& c, XrTime t) {
    if (!c.mapping.routed.load(std::memory_order_relaxed))
        return t;
    auto begun = c.begun.load(), waited = c.waited.load();
    if (t == begun || t == waited || !begun || begun == waited)
        return t;
    if (threadFrame.owner == &c && (threadFrame.time == begun || threadFrame.time == waited))
        return threadFrame.time;
    // A worker with no frame association can use either time only if both frames see the same mapping.
    auto pair = c.mapping.generation.load();
    int current = pair & 255;
    auto boundary = c.mapping.banks[current].since.load();
    return Mapping::previous(pair) >= 0 && begun < boundary && waited >= boundary ? 0 : t;
}
bool targetProcess() {
    wchar_t path[32768]{};
    DWORD size = sizeof(path);
    if (RegGetValueW(HKEY_CURRENT_USER, registryKey, L"Simulator", RRF_RT_REG_SZ, nullptr, path, &size) !=
        ERROR_SUCCESS)
        return false;
    auto self = module();
    return !_wcsicmp(self.filename().c_str(), L"FlightSimulator2024.exe") && !_wcsicmp(self.c_str(), path);
}
bool knownExtension(std::string_view e) {
    constexpr std::string_view allowed[] = {"XR_KHR_D3D11_enable",
                                            "XR_KHR_D3D12_enable",
                                            "XR_KHR_win32_convert_performance_counter_time",
                                            "XR_KHR_visibility_mask",
                                            "XR_KHR_composition_layer_depth",
                                            "XR_KHR_composition_layer_cylinder",
                                            "XR_KHR_composition_layer_cube",
                                            "XR_KHR_composition_layer_equirect",
                                            "XR_KHR_composition_layer_equirect2",
                                            "XR_KHR_locate_spaces",
                                            "XR_EXT_hand_tracking",
                                            "XR_EXT_hand_joints_motion_range",
                                            "XR_EXT_hand_tracking_data_source",
                                            "XR_FB_hand_tracking_aim",
                                            "XR_EXT_debug_utils",
                                            "XR_EXT_eye_gaze_interaction",
                                            "XR_EXT_palm_pose",
                                            "XR_EXT_local_floor",
                                            "XR_EXT_hp_mixed_reality_controller",
                                            "XR_KHR_binding_modification",
                                            "XR_EXT_dpad_binding",
                                            "XR_KHR_win32_convert_performance_counter_time",
                                            "XR_EXT_view_configuration_depth_range",
                                            "XR_KHR_vulkan_enable",
                                            "XR_KHR_vulkan_enable2",
                                            "XR_KHR_opengl_enable",
                                            "XR_EXT_win32_appcontainer_compatible",
                                            "XR_KHR_maintenance1",
                                            "XR_EXT_samsung_odyssey_controller",
                                            "XR_KHR_interaction_profile_dpad_binding",
                                            "XR_FB_display_refresh_rate",
                                            "XR_EXT_performance_settings",
                                            "XR_META_touch_controller_plus",
                                            "XR_META_touch_controller_pro",
                                            "XR_EXT_hand_interaction",
                                            "XR_KHR_swapchain_usage_input_attachment_bit"};
    return std::find(std::begin(allowed), std::end(allowed), e) != std::end(allowed);
}
XrResult XRAPI_CALL destroyInstance(XrInstance i) {
    Instance data;
    Controller* removed = nullptr;
    {
        std::lock_guard lock(instancesLock);
        auto it = instances.find(i);
        if (it == instances.end())
            return XR_ERROR_HANDLE_INVALID;
        data = it->second;
        if (data.selected)
            removed = active.exchange(nullptr);
        instances.erase(it);
    }
    if (removed) {
        removed->shutdown();
        delete removed;
    }
    return data.destroy(i);
}
XrResult XRAPI_CALL createSession(XrInstance i, const XrSessionCreateInfo* info, XrSession* out) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto r = c.api.CreateSession(i, info, out);
    if (XR_SUCCEEDED(r)) {
        std::lock_guard lock(c.control);
        if (c.session) {
            c.bad = true;
            c.work = true;
            c.status.recovery = 1;
            return r;
        }
        c.resetSession(*out);
        if (c.api.CreateHandTrackerEXT && c.api.DestroyHandTrackerEXT && c.api.LocateHandJointsEXT && c.api.GetSystemProperties) {
            XrSystemHandTrackingPropertiesEXT hand{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT};
            XrSystemProperties system{XR_TYPE_SYSTEM_PROPERTIES, &hand};
            c.status.tipAvailable = XR_SUCCEEDED(c.api.GetSystemProperties(i, info->systemId, &system)) && hand.supportsHandTracking;
        }
        XrReferenceSpaceCreateInfo ci{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        ci.poseInReferenceSpace = identity;
        uint32_t n{};
        XrReferenceSpaceType types[32]{};
        if (XR_SUCCEEDED(c.api.EnumerateReferenceSpaces(*out, 32, &n, types))) {
            for (auto type : {XR_REFERENCE_SPACE_TYPE_STAGE, XR_REFERENCE_SPACE_TYPE_VIEW}) {
                if (std::find(types, types + n, type) == types + n)
                    continue;
                ci.referenceSpaceType = type;
                c.api.CreateReferenceSpace(*out, &ci, type == XR_REFERENCE_SPACE_TYPE_STAGE ? &c.stage : &c.view);
            }
        }
        c.mapping.stage = c.stage;
        c.status.spaces = (c.stage ? 1 : 0) | (c.view ? 2 : 0);
    }
    return r;
}
XrResult XRAPI_CALL destroySession(XrSession s) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    if (c.session == s) {
        std::lock_guard lock(c.control);
        c.mapping.reset();
        if (c.stage)
            c.api.DestroySpace(c.stage);
        if (c.view)
            c.api.DestroySpace(c.view);
        c.resetSession(nullptr);
    }
    return c.api.DestroySession(s);
}
XrResult XRAPI_CALL beginSession(XrSession s, const XrSessionBeginInfo* info) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto r = c.api.BeginSession(s, info);
    if (XR_SUCCEEDED(r) && s == c.session) {
        std::lock_guard lock(c.control);
        c.status.rememberedId = 0;
        ++c.status.entry;
        c.status.result = Result::None;
    }
    return r;
}
XrResult XRAPI_CALL endSession(XrSession s) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto r = c.api.EndSession(s);
    if (XR_SUCCEEDED(r) && s == c.session) {
        std::lock_guard lock(c.control);
        c.pending = false;
        c.finish(Result::Cancelled);
        c.mapping.publish(nullptr, c.clock.load() + 1, 0);
        c.status.rememberedId = 0;
        c.status.active = 0;
        c.transient = false;
        c.lastFrame = 0;
    }
    return r;
}
XrResult XRAPI_CALL pollEvent(XrInstance i, XrEventDataBuffer* event) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto r = c.api.PollEvent(i, event);
    if (r == XR_SUCCESS && event->type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
        auto& e = *reinterpret_cast<const XrEventDataSessionStateChanged*>(event);
        if (c.session == e.session) {
            std::lock_guard lock(c.control);
            if (e.state != XR_SESSION_STATE_FOCUSED) c.status.rememberedId = 0;
            c.status.state = e.state;
            c.trace.log(Event::State, e.time, e.state);
        }
    }
    if (r == XR_SUCCESS && event->type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
        auto& e = *reinterpret_cast<const XrEventDataReferenceSpaceChangePending*>(event);
        if (c.session == e.session && e.referenceSpaceType != XR_REFERENCE_SPACE_TYPE_VIEW)
            c.originEvent(e);
    }
    return r;
}
XrResult XRAPI_CALL createReference(XrSession s, const XrReferenceSpaceCreateInfo* info, XrSpace* out) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto r = c.api.CreateReferenceSpace(s, info, out);
    if (XR_SUCCEEDED(r) && s == c.session) {
        c.trace.log(Event::Reference, c.clock, info->referenceSpaceType, uint64_t(*out), 0, 0,
                    info->poseInReferenceSpace);
        if (info->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_VIEW) {
            bool stored = false;
            for (auto& v : c.publicViews) {
                XrSpace empty{};
                if (v.compare_exchange_strong(empty, *out)) {
                    stored = true;
                    break;
                }
            }
            if (!stored) {
                c.bad = true;
                c.work = true;
            }
        } else {
            if (info->next ||
                (info->referenceSpaceType != XR_REFERENCE_SPACE_TYPE_STAGE &&
                 info->referenceSpaceType != XR_REFERENCE_SPACE_TYPE_LOCAL &&
                 info->referenceSpaceType != XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR) ||
                !c.mapping.add(*out, c.clock)) {
                c.bad = true;
                c.work = true;
            }
            c.onReference(info->referenceSpaceType);
        }
    }
    return r;
}
XrResult XRAPI_CALL createInputAction(XrActionSet set, const XrActionCreateInfo* info, XrAction* out) {
    auto c = active.load();
    if (!c) return XR_ERROR_HANDLE_INVALID;
    auto r = c->api.CreateAction(set, info, out);
    if (r == XR_SUCCESS) {
        std::lock_guard lock(c->control);
        c->mount.created(c->api,set,*out,info->actionType);
    }
    return r;
}
XrResult XRAPI_CALL destroyInputAction(XrAction action) {
    auto c = active.load(); if (!c) return XR_ERROR_HANDLE_INVALID;
    { std::lock_guard lock(c->control); c->mount.forget(c->api,action); }
    return c->api.DestroyAction(action);
}
XrResult XRAPI_CALL destroyInputSet(XrActionSet set) {
    auto c = active.load(); if (!c) return XR_ERROR_HANDLE_INVALID;
    { std::lock_guard lock(c->control);
      for (auto& a : c->mount.actions) if (a.set == set) c->mount.forget(c->api,a.action); }
    return c->api.DestroyActionSet(set);
}
XrResult XRAPI_CALL suggestBindings(XrInstance i, const XrInteractionProfileSuggestedBinding* info) {
    auto c = active.load();
    if (!c) return XR_ERROR_HANDLE_INVALID;
    auto r = c->api.SuggestInteractionProfileBindings(i, info);
    if (r == XR_SUCCESS) {
        std::lock_guard lock(c->control);
        c->mount.suggested(c->api,*info);
    }
    return r;
}
XrResult XRAPI_CALL createAction(XrSession s, const XrActionSpaceCreateInfo* info, XrSpace* out) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto r = c.api.CreateActionSpace(s, info, out);
    if (XR_SUCCEEDED(r) && s == c.session) {
        std::lock_guard lock(c.control);
        c.mount.add(*out, *info);
        c.trace.log(Event::Action, c.clock, 0, uint64_t(*out), 0, 0, info->poseInActionSpace);
    }
    return r;
}
XrResult XRAPI_CALL destroySpace(XrSpace s) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    {
        std::lock_guard lock(c.control);
        c.mount.remove(s);
    }
    auto r = c.api.DestroySpace(s);
    if (XR_SUCCEEDED(r)) {
        c.mapping.remove(s);
        for (auto& h : c.publicViews) {
            XrSpace old = s;
            h.compare_exchange_strong(old, nullptr);
        }
    }
    return r;
}
XrResult XRAPI_CALL waitFrame(XrSession s, const XrFrameWaitInfo* info, XrFrameState* state) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    CpuProbe probe(c.trace, Event::Wait, 0);
    auto r = probe.invoke([&] { return c.api.WaitFrame(s, info, state); });
    if (r == XR_SUCCESS)
        probe.time = state->predictedDisplayTime;
    if (r == XR_SUCCESS && s == c.session) {
        c.frame(state->predictedDisplayTime, state->shouldRender != 0);
        threadFrame = {&c, state->predictedDisplayTime};
        c.trace.log(Event::Wait, state->predictedDisplayTime, state->shouldRender);
    }
    return r;
}
XrResult XRAPI_CALL beginFrame(XrSession s, const XrFrameBeginInfo* info) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto time = c.waited.load();
    auto r = c.api.BeginFrame(s, info);
    if (XR_SUCCEEDED(r) && s == c.session) {
        c.begun = time;
        threadFrame = {&c, time};
        c.trace.log(Event::Begin, c.begun);
    }
    return r;
}
XrResult XRAPI_CALL endFrame(XrSession s, const XrFrameEndInfo* info) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    CpuProbe probe(c.trace, Event::End, info->displayTime);
    auto rendering = c.begun.load();
    Mapping::Read map(c.mapping, rendering ? rendering : info->displayTime);
    for (unsigned i = 0; c.trace.until && i < info->layerCount; i++) {
        auto h = info->layers[i];
        if (h)
            c.trace.log(Event::Submission, info->displayTime, h->type, uint64_t(h->space),
                        uint64_t(map(h->space)));
    }
    XrResult r;
    if (map.crossedOrigin(info->displayTime))
        r = XR_ERROR_TIME_INVALID;
    else if (map.active()) {
        Submission output;
        if (info->next || !output.build(*info, map)) {
            c.bad = true;
            c.work = true;
            r = XR_ERROR_LAYER_INVALID;
        } else
            r = probe.invoke([&] { return c.api.EndFrame(s, &output.info); });
    } else
        r = probe.invoke([&] { return c.api.EndFrame(s, info); });
    if (XR_SUCCEEDED(r))
        c.mapping.submitted = rendering ? rendering : info->displayTime;
    if (threadFrame.owner == &c && threadFrame.time == rendering)
        threadFrame = {};
    c.begun.compare_exchange_strong(rendering, 0);
    c.trace.log(Event::End, info->displayTime, r);
    return r;
}
XrResult XRAPI_CALL locateSpace(XrSpace space, XrSpace base, XrTime t, XrSpaceLocation* loc) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    CpuProbe probe(c.trace, Event::Locate, t);
    auto frame = frameForQuery(c, t);
    if (!frame && t) {
        c.bad = true;
        c.work = true;
        return XR_ERROR_TIME_INVALID;
    }
    Mapping::Read map(c.mapping, frame);
    if (map.crossedOrigin(t))
        return XR_ERROR_TIME_INVALID;
    auto a = map(space), b = map(base);
    auto r = probe.invoke([&] { return c.api.LocateSpace(a, b, t, loc); });
    if (XR_SUCCEEDED(r)) {
        if (c.armed && tracked(loc->locationFlags)) {
            for (auto& h : c.publicViews)
                if (h.load() == space) {
                    c.onQuery(t);
                    break;
                }
        }
        if (c.trace.until)
            c.trace.log(Event::Locate, t, 0, uint64_t(space), uint64_t(base), loc->locationFlags,
                        (loc->locationFlags & 3) == 3 ? loc->pose : identity);
    }
    return r;
}
XrResult XRAPI_CALL locateViews(XrSession s, const XrViewLocateInfo* info, XrViewState* state, uint32_t cap,
                                uint32_t* count, XrView* views) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    CpuProbe probe(c.trace, Event::Views, info->displayTime);
    auto frame = frameForQuery(c, info->displayTime);
    if (!frame && info->displayTime) {
        c.bad = true;
        c.work = true;
        return XR_ERROR_TIME_INVALID;
    }
    Mapping::Read map(c.mapping, frame);
    if (map.crossedOrigin(info->displayTime))
        return XR_ERROR_TIME_INVALID;
    auto cp = *info;
    cp.space = map(cp.space);
    auto r = probe.invoke([&] { return c.api.LocateViews(s, &cp, state, cap, count, views); });
    if (XR_SUCCEEDED(r)) {
        if (cap && *count) {
            c.viewFlags = state->viewStateFlags;
            c.viewTick = c.lastFrame.load();
            if (tracked(state->viewStateFlags))
                c.onQuery(info->displayTime);
        }
        if (c.trace.until && cap && *count)
            c.trace.log(Event::Views, info->displayTime, *count, uint64_t(info->space), uint64_t(cp.space),
                        state->viewStateFlags, views[0].pose);
        if (map.active() && !tracked(state->viewStateFlags)) {
            std::unique_lock lock(c.control, std::try_to_lock);
            if (lock)
                c.status.recovery = 1;
        }
    }
    return r;
}
template <bool alias>
XrResult XRAPI_CALL locateMany(XrSession s, const XrSpacesLocateInfo* info, XrSpaceLocations* locations) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto fn = alias ? c.api.LocateSpacesKHR : c.api.LocateSpaces;
    c.trace.log(Event::Batch, info->time, info->spaceCount, uint64_t(info->baseSpace));
    auto frame = frameForQuery(c, info->time);
    if (!frame && info->time) {
        c.bad = true;
        c.work = true;
        return XR_ERROR_TIME_INVALID;
    }
    Mapping::Read map(c.mapping, frame);
    if (map.crossedOrigin(info->time))
        return XR_ERROR_TIME_INVALID;
    if (!map.active())
        return fn(s, info, locations);
    std::array<XrSpace, 128> handles;
    if (info->spaceCount > handles.size()) {
        c.bad = true;
        c.work = true;
        return XR_ERROR_LIMIT_REACHED;
    }
    auto cp = *info;
    cp.baseSpace = map(cp.baseSpace);
    cp.spaces = handles.data();
    for (unsigned j = 0; j < cp.spaceCount; j++)
        handles[j] = map(info->spaces[j]);
    return fn(s, &cp, locations);
}
XrResult XRAPI_CALL locateHands(XrHandTrackerEXT hand, const XrHandJointsLocateInfoEXT* info,
                                XrHandJointLocationsEXT* out) {
    auto owner = active.load();
    if (!owner)
        return XR_ERROR_HANDLE_INVALID;
    auto& c = *owner;
    auto frame = frameForQuery(c, info->time);
    if (!frame && info->time) {
        c.bad = true;
        c.work = true;
        return XR_ERROR_TIME_INVALID;
    }
    Mapping::Read map(c.mapping, frame);
    if (map.crossedOrigin(info->time))
        return XR_ERROR_TIME_INVALID;
    auto cp = *info;
    cp.baseSpace = map(cp.baseSpace);
    c.trace.log(Event::Hand, info->time, 0, uint64_t(info->baseSpace), uint64_t(cp.baseSpace));
    return c.api.LocateHandJointsEXT(hand, &cp, out);
}
XrResult XRAPI_CALL getProc(XrInstance i, const char* name, PFN_xrVoidFunction* out) {
    if (!name || !out)
        return XR_ERROR_VALIDATION_FAILURE;
    if (!strcmp(name, "xrGetInstanceProcAddr")) {
        *out = reinterpret_cast<PFN_xrVoidFunction>(getProc);
        return XR_SUCCESS;
    }
    Instance inst;
    {
        std::lock_guard lock(instancesLock);
        auto it = instances.find(i);
        if (it == instances.end()) {
            *out = nullptr;
            return XR_ERROR_HANDLE_INVALID;
        }
        inst = it->second;
    }
    auto r = inst.next(i, name, out);
    if (XR_FAILED(r) || !*out)
        return r;
#define HOOK(n, fn)                                                                                               \
    if (!strcmp(name, "xr" #n)) {                                                                                 \
        *out = reinterpret_cast<PFN_xrVoidFunction>(fn);                                                          \
        return r;                                                                                                 \
    }
    HOOK(DestroyInstance, destroyInstance)
    if (inst.selected) {
        HOOK(CreateAction, createInputAction)
        HOOK(DestroyAction, destroyInputAction)
        HOOK(DestroyActionSet, destroyInputSet)
        HOOK(SuggestInteractionProfileBindings, suggestBindings)
        HOOK(CreateSession, createSession)
        HOOK(DestroySession, destroySession)
        HOOK(BeginSession, beginSession)
        HOOK(EndSession, endSession)
        HOOK(PollEvent, pollEvent) HOOK(WaitFrame, waitFrame) HOOK(BeginFrame, beginFrame) HOOK(EndFrame, endFrame)
            HOOK(CreateReferenceSpace, createReference) HOOK(CreateActionSpace, createAction)
                HOOK(DestroySpace, destroySpace) HOOK(LocateSpace, locateSpace) HOOK(LocateViews, locateViews)
                    HOOK(LocateSpaces, locateMany<false>) HOOK(LocateSpacesKHR, locateMany<true>)
                        HOOK(LocateHandJointsEXT, locateHands)
    }
    return r;
#undef HOOK
}
XrResult XRAPI_CALL create(const XrInstanceCreateInfo* info, const XrApiLayerCreateInfo* ci, XrInstance* out) {
    if (!info || !ci || !out || ci->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_CREATE_INFO ||
        ci->structVersion != XR_API_LAYER_CREATE_INFO_STRUCT_VERSION || ci->structSize < sizeof(*ci) ||
        !ci->nextInfo || ci->nextInfo->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_NEXT_INFO ||
        ci->nextInfo->structVersion != XR_API_LAYER_NEXT_INFO_STRUCT_VERSION ||
        ci->nextInfo->structSize < sizeof(XrApiLayerNextInfo) || strcmp(ci->nextInfo->layerName, layerName) ||
        !ci->nextInfo->nextGetInstanceProcAddr || !ci->nextInfo->nextCreateApiLayerInstance)
        return XR_ERROR_INITIALIZATION_FAILED;
    auto next = ci->nextInfo;
    auto chain = *ci;
    chain.nextInfo = next->next;
    bool selected = false;
    try { selected = targetProcess(); } catch (...) { /* Other applications pass through. */ }
    auto requested = *info;
    std::array<const char*, 128> extensions{};
    bool opticalExtensions = false;
    if (selected && info->enabledExtensionCount <= extensions.size() - 2) {
        for (unsigned i = 0; i < info->enabledExtensionCount; ++i)
            extensions[i] = info->enabledExtensionNames[i];
        for (auto name : {XR_EXT_HAND_TRACKING_EXTENSION_NAME, XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME}) {
            auto end = extensions.begin() + requested.enabledExtensionCount;
            if (std::none_of(extensions.begin(), end, [&](const char* item) { return !strcmp(item, name); }))
                extensions[requested.enabledExtensionCount++] = name;
        }
        requested.enabledExtensionNames = extensions.data();
        opticalExtensions = true;
    }
    auto r = next->nextCreateApiLayerInstance(&requested, &chain, out);
    if (XR_FAILED(r) && requested.enabledExtensionCount != info->enabledExtensionCount) {
        opticalExtensions = false;
        r = next->nextCreateApiLayerInstance(info, &chain, out);
    }
    if (XR_FAILED(r))
        return r;
    Instance inst{next->nextGetInstanceProcAddr};
    inst.next(*out, "xrDestroyInstance", reinterpret_cast<PFN_xrVoidFunction*>(&inst.destroy));
    try {
        std::lock_guard lock(instancesLock);
        if (selected) {
            auto c = std::make_unique<Controller>();
#define LOAD(n) inst.next(*out, "xr" #n, reinterpret_cast<PFN_xrVoidFunction*>(&c->api.n))
            LOAD(GetInstanceProperties);
            XrInstanceProperties props{XR_TYPE_INSTANCE_PROPERTIES};
            if (c->api.GetInstanceProperties && XR_SUCCEEDED(c->api.GetInstanceProperties(*out, &props)) &&
                (!_stricmp(props.runtimeName, "VirtualDesktopXR") ||
                 !_stricmp(props.runtimeName, "VirtualDesktopOpenXR"))) {
                if (active.load()) {
                    active.load()->bad = true;
                    active.load()->work = true;
                } else if (auto instanceId = allocateInstanceId()) {
                    LOAD(CreateSession);
                    LOAD(DestroySession);
                    LOAD(BeginSession);
                    LOAD(EndSession);
                    LOAD(PollEvent);
                    LOAD(WaitFrame);
                    LOAD(BeginFrame);
                    LOAD(EndFrame);
                    LOAD(CreateReferenceSpace);
                    LOAD(CreateActionSpace);
                    LOAD(CreateAction);
                    LOAD(DestroyAction);
                    LOAD(DestroyActionSet);
                    LOAD(StringToPath);
                    LOAD(SuggestInteractionProfileBindings);
                    LOAD(GetCurrentInteractionProfile);
                    c->mount.paths(c->api, *out);
                    LOAD(DestroySpace);
                    LOAD(LocateSpace);
                    LOAD(LocateViews);
                    LOAD(LocateSpaces);
                    LOAD(LocateSpacesKHR);
                    LOAD(LocateHandJointsEXT);
                    if (opticalExtensions) {
                        LOAD(CreateHandTrackerEXT);
                        LOAD(DestroyHandTrackerEXT);
                        LOAD(GetSystemProperties);
                    }
                    LOAD(EnumerateReferenceSpaces);
                    c->status.pid = GetCurrentProcessId();
                    c->status.instance = instanceId;
                    c->status.runtimeVersion = props.runtimeVersion;
                    strcpy_s(c->status.runtime, props.runtimeName);
                    strncpy_s(c->status.app, info->applicationInfo.applicationName, _TRUNCATE);
                    auto append = [](auto& dst, const char* name) {
                        if (dst[0])
                            strncat_s(dst, " ", _TRUNCATE);
                        strncat_s(dst, name, _TRUNCATE);
                    };
                    for (auto item = next; item; item = item->next)
                        append(c->status.downstreamLayers, item->layerName);
                    for (unsigned j = 0; j < info->enabledExtensionCount; j++) {
                        append(c->status.extensions, info->enabledExtensionNames[j]);
                        if (!knownExtension(info->enabledExtensionNames[j]) && !c->extensionIssue) {
                            c->extensionIssue = true;
                            strncpy_s(c->status.unknownExtension, info->enabledExtensionNames[j], _TRUNCATE);
                        }
                    }
                    instances.emplace(*out, Instance{inst.next, inst.destroy, true});
                    try {
                        c->server = std::thread(&Controller::serve, c.get());
                    } catch (...) {
                        instances.erase(*out);
                        throw;
                    }
                    active = c.release();
                    return r;
                }
            }
#undef LOAD
        }
        instances.emplace(*out, inst);
        return r;
    } catch (...) {
        if (inst.destroy)
            inst.destroy(*out);
        *out = XR_NULL_HANDLE;
        return XR_ERROR_INITIALIZATION_FAILED;
    }
}
} // namespace
extern "C" __declspec(dllexport) XrResult XRAPI_CALL xrNegotiateLoaderApiLayerInterface(
    const XrNegotiateLoaderInfo* l, const char* name, XrNegotiateApiLayerRequest* req) {
    if (!l || !req || !name || strcmp(name, layerName) ||
        l->structType != XR_LOADER_INTERFACE_STRUCT_LOADER_INFO ||
        l->structVersion != XR_LOADER_INFO_STRUCT_VERSION || l->structSize != sizeof(*l) ||
        req->structType != XR_LOADER_INTERFACE_STRUCT_API_LAYER_REQUEST ||
        req->structVersion != XR_API_LAYER_INFO_STRUCT_VERSION || req->structSize != sizeof(*req) ||
        l->minInterfaceVersion > 1 || l->maxInterfaceVersion < 1 || l->minApiVersion > XR_CURRENT_API_VERSION ||
        l->maxApiVersion < XR_MAKE_VERSION(1, 0, 0))
        return XR_ERROR_INITIALIZATION_FAILED;
    req->layerInterfaceVersion = 1;
    req->layerApiVersion = std::min(l->maxApiVersion, XR_CURRENT_API_VERSION);
    req->getInstanceProcAddr = getProc;
    req->createApiLayerInstance = create;
    return XR_SUCCESS;
}
