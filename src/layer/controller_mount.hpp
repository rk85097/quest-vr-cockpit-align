#pragma once
#include "routing.hpp"

namespace alignvr {
// A Touch controller can appear under a compatibility profile chosen by VDXR
// for the simulator. Always persist both the actual profile and the pose kind.
struct MountSpaces {
    struct Binding {
        XrAction action{};
        MountPose kind{};
        bool exclusiveRight{};
    };
    struct Space {
        XrSpace handle{};
        XrActionSpaceCreateInfo info{};
    };
    struct ProfileBindings {
        XrPath path{};
        std::array<Binding,32> bindings{};
    };
    struct PoseAction { XrAction action{}; XrActionSet set{}; };
    XrPath hand{}, grip{}, aim{}, gripComponent{}, aimComponent{};
    std::array<ProfileBindings,5> profiles{};
    std::array<PoseAction,96> actions{};
    std::array<Space,64> spaces{};
    std::array<Space,10> privateSpaces{};
    XrPath prepared{};
    MountIssue issue{};

    void paths(const Dispatch& api, XrInstance instance) {
        if (!api.StringToPath) return;
        api.StringToPath(instance,"/user/hand/right",&hand);
        api.StringToPath(instance,"/user/hand/right/input/grip/pose",&grip);
        api.StringToPath(instance,"/user/hand/right/input/aim/pose",&aim);
        api.StringToPath(instance,"/user/hand/right/input/grip",&gripComponent);
        api.StringToPath(instance,"/user/hand/right/input/aim",&aimComponent);
        constexpr const char* names[] = {"/interaction_profiles/oculus/touch_controller",
            "/interaction_profiles/microsoft/motion_controller","/interaction_profiles/valve/index_controller",
            "/interaction_profiles/htc/vive_controller","/interaction_profiles/khr/simple_controller"};
        for (size_t i=0; i<profiles.size(); ++i) api.StringToPath(instance,names[i],&profiles[i].path);
    }
    void forget(const Dispatch& api, XrAction action) {
        for (auto& p : profiles)
            for (auto& b : p.bindings) if (b.action == action) b = {};
        for (auto& s : spaces) if (s.info.action == action) s = {};
        for (auto& s : privateSpaces)
            if (s.handle && s.info.action == action) { api.DestroySpace(s.handle); s = {}; }
        for (auto& a : actions) if (a.action == action) a = {};
        prepared = XR_NULL_PATH;
    }
    void created(const Dispatch& api, XrActionSet set, XrAction action, XrActionType type) {
        forget(api,action);
        if (type == XR_ACTION_TYPE_POSE_INPUT)
            for (auto& a : actions) if (!a.action) { a = {action,set}; return; }
    }
    void suggested(const Dispatch& api, const XrInteractionProfileSuggestedBinding& info) {
        auto it = std::find_if(profiles.begin(),profiles.end(),[&](const auto& p){return p.path && p.path==info.interactionProfile;});
        if (it == profiles.end()) return;
        const size_t index = size_t(it-profiles.begin());
        it->bindings = {};
        for (size_t i=index*2; i<index*2+2; ++i) {
            auto& s = privateSpaces[i];
            if (s.handle) { api.DestroySpace(s.handle); s = {}; }
        }
        prepared = XR_NULL_PATH;
        size_t count = 0;
        auto part = [&](XrPath path) {
            if (path && (path == grip || path == gripComponent)) return 1;
            if (path && (path == aim || path == aimComponent)) return 2;
            return 0;
        };
        for (uint32_t i=0; i<info.countSuggestedBindings; ++i) {
            const auto& b = info.suggestedBindings[i];
            const int component = part(b.binding);
            if (!component || std::none_of(actions.begin(),actions.end(),[&](const auto& a){return a.action==b.action;})) continue;
            if (count == it->bindings.size()) { it->bindings = {}; return; }
            bool exclusive = true, ambiguous = false;
            for (uint32_t j=0; j<info.countSuggestedBindings; ++j) {
                const auto& other = info.suggestedBindings[j];
                if (other.action != b.action || other.binding == b.binding) continue;
                exclusive = false;
                if (part(other.binding) && part(other.binding) != component) ambiguous = true;
            }
            if (!ambiguous) it->bindings[count++] = {b.action,static_cast<MountPose>(2*index+component),exclusive};
        }
    }
    void add(XrSpace h, const XrActionSpaceCreateInfo& info) {
        if (info.next || !valid(info.poseInActionSpace) || (info.subactionPath && info.subactionPath != hand)) return;
        for (auto& item : spaces) if (!item.handle) { item = {h,info}; return; }
    }
    void remove(XrSpace h) {
        for (auto& item : spaces) if (item.handle == h) item = {};
    }
    void prepare(const Dispatch& api, XrSession session, const ProfileBindings& p) {
        if (!api.CreateActionSpace) return;
        for (const auto& b : p.bindings) {
            if (!b.action) continue;
            auto& space = privateSpaces[unsigned(b.kind)-1];
            if (space.handle) continue;
            XrActionSpaceCreateInfo info{XR_TYPE_ACTION_SPACE_CREATE_INFO};
            info.action = b.action;
            info.subactionPath = hand;
            info.poseInActionSpace = identity;
            XrSpace h{};
            auto result = api.CreateActionSpace(session,&info,&h);
            if (result == XR_ERROR_PATH_UNSUPPORTED && b.exclusiveRight) {
                info.subactionPath = XR_NULL_PATH;
                result = api.CreateActionSpace(session,&info,&h);
            }
            if (result == XR_SUCCESS) space = {h,info};
        }
    }
    bool locate(const Dispatch& api, XrSession session, XrSpace stage, XrTime time, MountPose& kind, Pose& raw) {
        XrInteractionProfileState current{XR_TYPE_INTERACTION_PROFILE_STATE};
        issue = MountIssue::NoController;
        if (!hand || !api.GetCurrentInteractionProfile || api.GetCurrentInteractionProfile(session,hand,&current) != XR_SUCCESS ||
            !current.interactionProfile) return false;
        issue = MountIssue::Profile;
        auto it = std::find_if(profiles.begin(),profiles.end(),[&](const auto& p){return p.path==current.interactionProfile;});
        if (it == profiles.end()) return false;
        const size_t index = size_t(it-profiles.begin());
        if (kind != MountPose::None && (unsigned(kind)-1)/2 != index) { issue=MountIssue::WrongSource; return false; }
        if (prepared != it->path) { prepare(api,session,*it); prepared=it->path; }
        issue = MountIssue::NoBinding;
        auto read = [&](const Space& s) {
            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
            if (!s.handle || api.LocateSpace(s.handle,stage,time,&loc) != XR_SUCCESS || !tracked(loc.locationFlags) || !valid(loc.pose))
                return false;
            raw = compose(loc.pose,inverse(s.info.poseInActionSpace));
            issue = MountIssue::None;
            return true;
        };
        for (unsigned part : {1u,2u}) {
            const auto target = static_cast<MountPose>(2*index+part);
            if (kind != MountPose::None && kind != target) continue;
            if (read(privateSpaces[unsigned(target)-1])) { kind=target; return true; }
            for (const auto& b : it->bindings) {
                if (b.kind != target) continue;
                issue = MountIssue::NoTracking;
                for (const auto& s : spaces) {
                    if (s.info.action == b.action && (s.info.subactionPath || b.exclusiveRight) && read(s)) {
                        kind = target;
                        return true;
                    }
                }
            }
        }
        return false;
    }
};
}
