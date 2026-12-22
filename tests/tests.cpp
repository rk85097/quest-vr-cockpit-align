#include "../src/layer/layer.cpp"
#include "../src/app/storage.hpp"
#include "../src/app/space_input.hpp"
#include <iostream>
#include <random>
using namespace alignvr;
namespace {
int checks{};
void require(bool b, const char* why) {
    ++checks;
    if (!b)
        throw std::runtime_error(why);
}
bool samePose(Pose a, Pose b) {
    return length(add(a.position, scale(b.position, -1))) < .00002f &&
           angle(a.orientation, b.orientation) < .00002f;
}
Pose xyz(float x, float y = 0, float z = 0, float heading = 0) {
    return {yaw(heading), {x, y, z}};
}
void math() {
    auto r = xyz(.2f), k = xyz(.5f);
    require(samePose(correction(r, k), xyz(-.3f)), "fallback sign");
    require(samePose(compose(correction(r, k), k), r), "calibrated eyepoint");
    require(samePose(rebasePhysicalAnchor(xyz(.4f), xyz(.6f), xyz(.8f)), xyz(1)), "fixture sign");
    require(samePose(rebased(xyz(.3f), xyz(.8f)), xyz(.5f)), "origin change sign");
    std::mt19937 rng(4512);
    std::uniform_real_distribution<float> f(-1, 1);
    auto pose = [&]() { return Pose{unit({f(rng), f(rng), f(rng), f(rng)}), {f(rng), f(rng), f(rng)}}; };
    for (int i = 0; i < 2000; i++) {
        auto a = pose(), b = pose(), c = pose(), natural = pose(), offset = pose();
        require(samePose(compose(a, inverse(a)), identity), "rigid inverse");
        require(samePose(compose(a, compose(b, c)), compose(compose(a, b), c)), "noncommutative composition");
        require(samePose(compose(inverse(a), compose(correction(a, b), c)), compose(inverse(b), c)),
                "baseline relationship");
        auto paired = compose(natural, pairedOffset(natural, a, offset));
        auto head = compose(inverse(paired), c);
        require(samePose(compose(paired, head), c), "physical compositor pose");
        require(samePose(head, compose(inverse(compose(natural, offset)), compose(a, c))),
                "local nonidentity pair");
        auto q = a.orientation;
        require(angle(q, {-q.x, -q.y, -q.z, -q.w}) < .00001f, "quaternion double cover");
    }
    Points buttons{{{-.3f,1.5f,.1f},{.4f,1.4f,.05f},{0,1.1f,.2f}}};
    const Pose moved = xyz(.6f,-.1f,.22f,rad(-130));
    Points current = buttons;
    for (auto& v:current) v=add(moved.position,rotate(moved.orientation,v));
    require(fitButtons(buttons,current) && samePose(*fitButtons(buttons,current),moved), "translated and rotated triangle");
    std::swap(current[1],current[2]);
    require(!fitButtons(buttons,current), "wrong order rejected");
    auto line = buttons; line[2]=scale(add(line[0],line[1]),.5f);
    require(!goodPoints(line), "collinear buttons rejected");
    auto vertical = identity;
    vertical.orientation = {.70710678f, 0, 0, .70710678f};
    require(!upright(vertical), "vertical heading");
    auto origin = xyz(2, 1, 3, rad(90));
    for (int sign : {-1, 1})
        for (int axis = 0; axis < 3; axis++) {
            Vec v{};
            if (axis == 0)
                v.x = .01f * sign;
            if (axis == 1)
                v.y = .01f * sign;
            if (axis == 2)
                v.z = .01f * sign;
            auto n = nudge(origin, origin, v, 0);
            require(n && length(add(compose(inverse(*n), origin).position, scale(v, -1))) < .00001f,
                    "movement sign");
        }
    auto n = nudge(origin, origin, {}, rad(1));
    require(n && length(add(n->position, scale(origin.position, -1))) == 0, "yaw pivot");
    require(!nudge(origin, origin, {2, 0, 0}, 0), "range");
    std::array<Pose, 20> fixture;
    fixture.fill(origin);
    auto q = origin.orientation;
    fixture[3].orientation = {-q.x, -q.y, -q.z, -q.w};
    require(samePose(poseAverage(fixture)->mean, origin), "sign-consistent averaging");
    fixture[4].position.x += .1f;
    require(poseAverage(fixture)->radius > .003f, "moving fixture");
}
std::map<XrSpace, Pose> physical;
uintptr_t nextHandle = 100;
XrSpace make(Pose p) {
    auto h = reinterpret_cast<XrSpace>(++nextHandle);
    physical.emplace(h, p);
    return h;
}
XrResult XRAPI_CALL locate(XrSpace a, XrSpace b, XrTime, XrSpaceLocation* out) {
    if (!physical.contains(a) || !physical.contains(b))
        return XR_ERROR_HANDLE_INVALID;
    out->pose = compose(inverse(physical.at(b)), physical.at(a));
    out->locationFlags = trackingBits;
    if (out->next) {
        auto v = (XrSpaceVelocity*)out->next;
        v->velocityFlags = 3;
        v->linearVelocity = {1, 2, 3};
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL reference(XrSession, const XrReferenceSpaceCreateInfo* info, XrSpace* out) {
    *out = make(info->poseInReferenceSpace);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL destroy(XrSpace h) {
    return physical.erase(h) ? XR_SUCCESS : XR_ERROR_HANDLE_INVALID;
}
XrSpace head;
Pose lastSubmitted{};
unsigned endCalls{};
XrResult XRAPI_CALL views(XrSession, const XrViewLocateInfo* info, XrViewState* state, uint32_t cap,
                          uint32_t* count, XrView* out) {
    *count = 2;
    state->viewStateFlags = trackingBits;
    if (cap < 2)
        return XR_ERROR_SIZE_INSUFFICIENT;
    auto h = compose(inverse(physical.at(info->space)), physical.at(head));
    for (int i = 0; i < 2; i++) {
        out[i].pose = compose(h, xyz(i ? .032f : -.032f));
        out[i].fov = {-.8f, .9f, .7f, -.6f};
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL endF(XrSession, const XrFrameEndInfo* info) {
    ++endCalls;
    auto p = (const XrCompositionLayerProjection*)info->layers[0];
    lastSubmitted = compose(physical.at(p->space), p->views[0].pose);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL batch(XrSession, const XrSpacesLocateInfo* info, XrSpaceLocations* out) {
    for (unsigned j = 0; j < info->spaceCount; j++) {
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        auto r = locate(info->spaces[j], info->baseSpace, info->time, &loc);
        if (XR_FAILED(r))
            return r;
        out->locations[j] = {loc.locationFlags, loc.pose};
    }
    return XR_SUCCESS;
}
XrSpace handBase;
XrResult XRAPI_CALL hands(XrHandTrackerEXT, const XrHandJointsLocateInfoEXT* i, XrHandJointLocationsEXT*) {
    handBase = i->baseSpace;
    return XR_SUCCESS;
}
void runtime() {
    Controller c;
    active = &c;
    auto s = (XrSession)7;
    c.session = s;
    c.api.CreateReferenceSpace = reference;
    c.api.DestroySpace = destroy;
    c.api.LocateSpace = locate;
    c.api.LocateViews = views;
    c.api.EndFrame = endF;
    c.api.LocateSpaces = c.api.LocateSpacesKHR = batch;
    c.api.LocateHandJointsEXT = hands;
    c.mapping.session = s;
    c.mapping.stage = c.stage = make(identity);
    c.view = head = make(xyz(.4f, 1.6f, -.2f, .4f));
    auto local = make(xyz(.8f, -.3f, .7f, .8f)), world = make(xyz(-.2f, .5f, .4f, -.2f));
    auto hand = make(xyz(.35f, 1.2f, -.3f));
    require(c.mapping.add(local, 1) && c.mapping.add(world, 1), "registry capacity");
    auto F = xyz(-.3f, .7f, .1f, .3f);
    require(c.mapping.publish(&F, 20, 0), "first mapping");
    for (auto a : {local, world, head, hand})
        for (auto b : {local, world, head, hand}) {
            XrSpaceVelocity v{XR_TYPE_SPACE_VELOCITY};
            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION, &v};
            require(locateSpace(a, b, 21, &loc) == XR_SUCCESS, "dispatch result");
            auto phys = [&](XrSpace h) {
                return (h == local || h == world) ? compose(inverse(F), physical[h]) : physical[h];
            };
            require(samePose(loc.pose, compose(inverse(phys(b)), phys(a))), "both space arguments");
            require(loc.locationFlags == trackingBits && v.velocityFlags == 3 && v.linearVelocity.z == 3,
                    "preserve native flags and velocity");
        }
    XrViewLocateInfo vi{XR_TYPE_VIEW_LOCATE_INFO};
    vi.space = local;
    vi.displayTime = 21;
    XrViewState vs{XR_TYPE_VIEW_STATE};
    XrView eyes[2]{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    uint32_t n{};
    require(locateViews(s, &vi, &vs, 2, &n, eyes) == XR_SUCCESS && n == 2 && vi.space == local &&
                eyes[1].fov.angleRight == .9f,
            "stereo/FOV");
    require(std::abs(length(add(eyes[1].pose.position, scale(eyes[0].pose.position, -1))) - .064f) < .00001f,
            "IPD");
    XrCompositionLayerDepthInfoKHR depth{XR_TYPE_COMPOSITION_LAYER_DEPTH_INFO_KHR};
    XrCompositionLayerProjectionView pv{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW, &depth};
    pv.pose = eyes[0].pose;
    XrCompositionLayerProjection p{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    p.space = local;
    p.views = &pv;
    p.viewCount = 1;
    XrCompositionLayerQuad q{XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.space = head;
    XrCompositionLayerCylinderKHR cy{XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR};
    cy.space = world;
    const XrCompositionLayerBaseHeader* layers[] = {
        (XrCompositionLayerBaseHeader*)&p, (XrCompositionLayerBaseHeader*)&q, (XrCompositionLayerBaseHeader*)&cy};
    XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
    ei.displayTime = 21;
    ei.layers = layers;
    ei.layerCount = 3;
    auto newer = xyz(.5f, 1, .2f);
    require(c.mapping.publish(&newer, 30, 21), "overlapping generation");
    c.begun = 21;
    c.waited = 30;
    threadFrame = {&c, 21};
    require(frameForQuery(c, 32) == 21, "old rendering thread uses pinned generation for non-display query time");
    threadFrame = {};
    require(frameForQuery(c, 32) == 0, "ambiguous worker time fails closed");
    c.begun = 0;
    require(!c.mapping.publish(&F, 35, 21), "older frame kept alive");
    require(endFrame(s, &ei) == XR_SUCCESS && samePose(lastSubmitted, compose(physical[head], xyz(-.032f))),
            "reprojection physical eye");
    require(p.space == local && q.space == head && pv.next == &depth && cy.space == world,
            "const submission preserved");
    {
        Mapping::Read read(c.mapping, 21);
        Submission copy;
        require(copy.build(ei, read) && copy.layers[1]->space == head && copy.layers[2]->space != world,
                "world cylinder and tracked quad");
        XrHandJointsLocateInfoEXT hi{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
        hi.time = 21;
        hi.baseSpace = local;
        locateHands(nullptr, &hi, nullptr);
        require(handBase == read(local) && hi.baseSpace == local, "hands");
        XrSpace targets[] = {head, world};
        XrSpacesLocateInfo many{XR_TYPE_SPACES_LOCATE_INFO};
        many.spaceCount = 2;
        many.spaces = targets;
        many.baseSpace = local;
        many.time = 21;
        XrSpaceLocationData data[2]{};
        XrSpaceLocations locations{XR_TYPE_SPACE_LOCATIONS};
        locations.locationCount = 2;
        locations.locations = data;
        require(locateMany<false>(s, &many, &locations) == XR_SUCCESS &&
                    locateMany<true>(s, &many, &locations) == XR_SUCCESS &&
                    samePose(data[1].pose, compose(inverse(physical[local]), physical[world])),
                "batch locate");
    }
    auto before = endCalls;
    q.type = XR_TYPE_UNKNOWN;
    require(endFrame(s, &ei) == XR_ERROR_LAYER_INVALID && endCalls == before, "unknown composition fails closed");
    q.type = XR_TYPE_COMPOSITION_LAYER_QUAD;
    c.mapping.reset();
    require(destroySpace(hand) == XR_SUCCESS, "destroy space");
    XrSpaceLocation out{XR_TYPE_SPACE_LOCATION};
    require(locateSpace(hand, local, 42, &out) == XR_ERROR_HANDLE_INVALID,
            "stale handles propagate downstream error");
    c.status.pid = GetCurrentProcessId();
    c.status.instance = 2;
    c.status.session = 3;
    c.status.entry = 4;
    c.status.state = XR_SESSION_STATE_FOCUSED;
    c.status.spaces = 3;
    c.bad = false;
    Command cmd;
    cmd.op = Op::Probe;
    cmd.pid = c.status.pid;
    cmd.instance = 2;
    cmd.session = 3;
    cmd.entry = 4;
    cmd.id = 10;
    cmd.expires = GetTickCount64() + 2000;
    Status reply;
    c.reply(cmd, reply);
    require(reply.reply == Result::Pending, "valid IPC");
    c.frame(500, true);
    c.validSince = GetTickCount64() - 500;
    c.frame(501, true);
    require(c.status.result == Result::Sampled, "tracking debounce");
    c.reply(cmd, reply);
    require(reply.reply == Result::Stale, "duplicate rejected");
    cmd.id++;
    cmd.session = 0;
    c.reply(cmd, reply);
    require(reply.reply == Result::Stale, "wrong session rejected");
    cmd.session = 3;
    cmd.op = Op::ArmSynthetic;
    cmd.id++;
    c.reply(cmd, reply);
    c.frame(600, true);
    c.validSince = GetTickCount64() - 500;
    c.frame(601, true);
    require(c.transient && c.status.result == Result::Ready, "transient armed");
    c.deadline = 0;
    c.frame(602, true);
    require(!c.transient && !c.status.active && c.status.result == Result::Timeout, "independent timeout");
    cmd.id++;
    cmd.op = Op::ArmBaseline;
    c.reply(cmd, reply);
    c.frame(650, true);
    c.validSince = GetTickCount64() - 500;
    c.frame(660, true);
    require(c.status.result == Result::Ready, "baseline arms");
    cmd.id++;
    cmd.op = Op::Trigger;
    c.reply(cmd, reply);
    c.frame(670, true);
    require(c.status.result == Result::Pending, "timer is not reset evidence");
    c.onQuery(670);
    c.onReference(XR_REFERENCE_SPACE_TYPE_LOCAL);
    c.frame(680, true);
    require(c.status.result == Result::Observed && c.status.signature == XR_REFERENCE_SPACE_TYPE_LOCAL,
            "bounded candidate signature");
    XrEventDataReferenceSpaceChangePending e{XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING};
    e.changeTime = 1000;
    e.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
    e.poseValid = true;
    e.poseInPreviousSpace = xyz(.3f);
    c.originEvent(e);
    c.frame(999, true);
    require(c.status.originSerial == 0, "pending origin time");
    c.frame(1000, true);
    require(c.status.originSerial == 1 && samePose(c.status.origin, e.poseInPreviousSpace), "stage transition");
    e.poseValid = false;
    e.changeTime++;
    c.originEvent(e);
    c.frame(1001, true);
    require(c.status.recovery, "unknown origin recovery");
    c.mapping.reset();
    active = nullptr;
}
unsigned downstreamDestroys{};
XrResult XRAPI_CALL downstreamDestroy(XrInstance) {
    ++downstreamDestroys;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL downstreamGipa(XrInstance, const char* name, PFN_xrVoidFunction* out) {
    if (!strcmp(name, "xrDestroyInstance"))
        *out = (PFN_xrVoidFunction)downstreamDestroy;
    else if (!strcmp(name, "xrLocateSpace"))
        *out = (PFN_xrVoidFunction)locate;
    else {
        *out = nullptr;
        return XR_ERROR_FUNCTION_UNSUPPORTED;
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL downstreamCreate(const XrInstanceCreateInfo*, const XrApiLayerCreateInfo* ci, XrInstance* i) {
    if (ci->nextInfo)
        return XR_ERROR_INITIALIZATION_FAILED;
    static uintptr_t n = 200;
    *i = (XrInstance)++n;
    return XR_SUCCESS;
}
void negotiation() {
    XrNegotiateLoaderInfo l{XR_LOADER_INTERFACE_STRUCT_LOADER_INFO,
                            XR_LOADER_INFO_STRUCT_VERSION,
                            sizeof(l),
                            1,
                            1,
                            XR_MAKE_VERSION(1, 0, 0),
                            XR_CURRENT_API_VERSION};
    XrNegotiateApiLayerRequest request{XR_LOADER_INTERFACE_STRUCT_API_LAYER_REQUEST,
                                       XR_API_LAYER_INFO_STRUCT_VERSION, sizeof(request)};
    require(xrNegotiateLoaderApiLayerInterface(&l, "other", &request) == XR_ERROR_INITIALIZATION_FAILED,
            "wrong layer name");
    require(xrNegotiateLoaderApiLayerInterface(&l, layerName, &request) == XR_SUCCESS, "loader negotiation");
    XrApiLayerNextInfo next{XR_LOADER_INTERFACE_STRUCT_API_LAYER_NEXT_INFO, XR_API_LAYER_NEXT_INFO_STRUCT_VERSION,
                            sizeof(next)};
    strcpy_s(next.layerName, layerName);
    next.nextGetInstanceProcAddr = downstreamGipa;
    next.nextCreateApiLayerInstance = downstreamCreate;
    XrApiLayerCreateInfo ci{XR_LOADER_INTERFACE_STRUCT_API_LAYER_CREATE_INFO,
                            XR_API_LAYER_CREATE_INFO_STRUCT_VERSION, sizeof(ci)};
    ci.nextInfo = &next;
    XrInstanceCreateInfo ii{XR_TYPE_INSTANCE_CREATE_INFO};
    XrInstance a{}, b{};
    require(request.createApiLayerInstance(&ii, &ci, &a) == XR_SUCCESS &&
                request.createApiLayerInstance(&ii, &ci, &b) == XR_SUCCESS && a != b,
            "multiple transparent instances");
    PFN_xrVoidFunction fn{};
    require(request.getInstanceProcAddr(a, "xrLocateSpace", &fn) == XR_SUCCESS && fn == (PFN_xrVoidFunction)locate,
            "non-MSFS direct passthrough");
    require(request.getInstanceProcAddr(a, "unavailable", &fn) == XR_ERROR_FUNCTION_UNSUPPORTED && !fn,
            "unknown function downstream error");
    require(destroyInstance(a) == XR_SUCCESS && destroyInstance(b) == XR_SUCCESS && downstreamDestroys == 2,
            "independent destruction");
    require(getProc(a, "xrLocateSpace", &fn) == XR_ERROR_HANDLE_INVALID, "destroyed instance not routed");
}
void spacePresses() {
    SpacePresses presses;
    RAWINPUT key{};
    key.header.dwType = RIM_TYPEKEYBOARD;
    key.data.keyboard.VKey = VK_SPACE;
    for (int tap = 0; tap < 100; ++tap) {
        key.data.keyboard.Flags = RI_KEY_MAKE;
        require(presses.take(key), "each physical tap starts once");
        require(!presses.take(key), "typematic repeat ignored");
        key.data.keyboard.Flags = RI_KEY_BREAK;
        require(!presses.take(key), "release rearms without starting");
    }
    key.data.keyboard.Flags = RI_KEY_MAKE;
    key.data.keyboard.VKey = VK_RETURN;
    require(!presses.take(key) && presses.held.empty(), "other keys ignored");
    key.data.keyboard.VKey = VK_SPACE;
    require(presses.take(key), "first keyboard");
    key.header.hDevice = reinterpret_cast<HANDLE>(2);
    require(presses.take(key), "second keyboard independent");
    SpaceSettling settle{100};
    require(!settle.ready(100, true, false), "wait for recenter");
    require(!settle.ready(950, false, false), "stale frame stays pending");
    require(!settle.ready(1100, true, false), "first fresh frame starts stability window");
    require(!settle.ready(1400, true, true), "origin change restarts stability window");
    require(settle.ready(1700, true, false), "recover without another press");
}
void performance() {
    Controller c;
    active = &c;
    c.api.LocateSpace = locate;
    c.api.LocateViews = views;
    c.api.EndFrame = endF;
    c.api.CreateReferenceSpace = reference;
    c.api.DestroySpace = destroy;
    auto s = (XrSession)8;
    c.mapping.stage = make(identity);
    c.mapping.session = s;
    head = make(xyz(.15f, 1.65f));
    auto base = make(xyz(.5f));
    c.mapping.add(base, 1);
    XrViewState state{XR_TYPE_VIEW_STATE};
    XrViewLocateInfo vi{XR_TYPE_VIEW_LOCATE_INFO};
    vi.space = base;
    vi.displayTime = 7;
    XrView eyes[2]{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    XrCompositionLayerProjectionView eye{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
    XrCompositionLayerProjection projection{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    projection.space = base;
    projection.views = &eye;
    projection.viewCount = 1;
    auto layer = (const XrCompositionLayerBaseHeader*)&projection;
    XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
    ei.displayTime = 7;
    ei.layers = &layer;
    ei.layerCount = 1;
    XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
    uint32_t n{};
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    auto sample = [&](bool wrapped) {
        LARGE_INTEGER a, b;
        QueryPerformanceCounter(&a);
        for (int j = 0; j < 64; j++) {
            if (wrapped) {
                locateSpace(head, base, 7, &loc);
                locateViews(s, &vi, &state, 2, &n, eyes);
                eye.pose = eyes[0].pose;
                endFrame(s, &ei);
            } else {
                locate(head, base, 7, &loc);
                views(s, &vi, &state, 2, &n, eyes);
                eye.pose = eyes[0].pose;
                endF(s, &ei);
            }
        }
        QueryPerformanceCounter(&b);
        return double(b.QuadPart - a.QuadPart) * 1000 / (64. * freq.QuadPart);
    };
    for (int mode = 0; mode < 2; mode++) {
        if (mode) {
            auto f = xyz(.3f, .1f, 0, .2f);
            c.mapping.publish(&f, 5, 0);
        }
        std::vector<double> delta;
        for (int j = 0; j < 1100; j++) {
            double a, b;
            if (j % 2) {
                a = sample(false);
                b = sample(true);
            } else {
                b = sample(true);
                a = sample(false);
            }
            if (j >= 100)
                delta.push_back(b - a);
        }
        std::sort(delta.begin(), delta.end());
        std::cout << (mode ? "Paired" : "Transparent") << " fake-frame incremental ms, median " << delta[500]
                  << ", p95 " << delta[950] << ", p99 " << delta[990] << " (1000 paired batches x 64).\n";
    }
    c.mapping.reset();
    active = nullptr;
}
void storage() {
    auto root = fs::current_path() / L"config-test";
    fs::create_directories(root);
    Profile p;
    p.k = xyz(.5f);
    p.verified = true;
    p.sim = "1";
    p.runtime = 12;
    p.signature = 2;
    p.camera = 2;
    p.app = "sim";
    p.aircraft = "PMDG 737-800";
    p.exeBuild = "1";
    p.verifiedUtc = "test";
    auto path = root / L"profile.json";
    p.save(path);
    p.k = xyz(.8f);
    p.save(path);
    require(samePose(Profile::load(path).k, p.k), "atomic profile round trip");
    require(samePose(Profile::load(path.wstring() + L".bak").k, xyz(.5f)), "LKG backup");
    atomicWrite(root / L"profile.interrupted.tmp", "{");
    require(samePose(Profile::load(path).k, p.k), "unfinished write isolated");
    for (auto j : {Json(nullptr), Json{{"schemaVersion", 8}}, [&] {
                       auto j = p.json();
                       j["referenceHead"]["quaternion"] = {0, 0, 0, 0};
                       return j;
                   }()}) {
        bool bad = false;
        try {
            Profile::parse(j);
        } catch (...) {
            bad = true;
        }
        require(bad, "invalid profile rejected");
    }
    p.save(root / L"export.json");
    require(samePose(Profile::load(root / L"export.json").k, p.k), "export/import");
    bool missing = false;
    try {
        Profile::load(root / L"absent.json");
    } catch (...) {
        missing = true;
    }
    require(missing, "missing file fails closed");
    UserSecurity sec;
    BOOL present, def;
    PACL acl{};
    require(GetSecurityDescriptorDacl(sec.sd, &present, &acl, &def) && present && acl && acl->AceCount == 1,
            "user-only IPC ACL");
    Command cmd;
    Status s;
    cmd.id = 42;
    cmd.expires = 110;
    require(addressed(cmd, s, 100, 41), "bounded command");
    cmd.bytes++;
    require(!addressed(cmd, s, 100, 41), "wrong length");
    cmd.bytes--;
    cmd.expires = 50;
    require(!addressed(cmd, s, 100, 41), "expired command");
}
} // namespace
int main() {
    try {
        math();
        negotiation();
        runtime();
        spacePresses();
        storage();
        performance();
        std::cout << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << " after " << checks << " checks\n";
        return 1;
    }
}
