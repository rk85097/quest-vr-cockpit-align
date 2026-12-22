#pragma once
#include "../core/protocol.hpp"
#include <atomic>
#include <cstring>
#include <mutex>
namespace alignvr {
struct Dispatch {
#define VR_PROC(n) PFN_xr##n n{};
    VR_PROC(DestroyInstance)
    VR_PROC(GetInstanceProperties) VR_PROC(GetSystemProperties)
    VR_PROC(CreateHandTrackerEXT) VR_PROC(DestroyHandTrackerEXT)
    VR_PROC(CreateSession)
    VR_PROC(StringToPath) VR_PROC(SuggestInteractionProfileBindings) VR_PROC(GetCurrentInteractionProfile) VR_PROC(CreateAction)
    VR_PROC(DestroyAction) VR_PROC(DestroyActionSet)
    VR_PROC(DestroySession)
    VR_PROC(BeginSession) VR_PROC(EndSession) VR_PROC(PollEvent) VR_PROC(WaitFrame) VR_PROC(BeginFrame)
        VR_PROC(EndFrame) VR_PROC(CreateReferenceSpace) VR_PROC(CreateActionSpace) VR_PROC(DestroySpace)
            VR_PROC(LocateSpace) VR_PROC(LocateViews) VR_PROC(LocateSpaces) VR_PROC(LocateSpacesKHR)
                VR_PROC(LocateHandJointsEXT) VR_PROC(EnumerateReferenceSpaces)
#undef VR_PROC
};
constexpr size_t spaceLimit = 96;
struct Pair {
    std::atomic<XrSpace> original{};
    XrSpace paired{};
};
struct Bank {
    std::array<Pair, spaceLimit> pairs{};
    Pose transform{identity};
    bool active{};
    std::atomic<XrTime> since{};
    XrSpace route(XrSpace h) const {
        if (active && h)
            for (auto& p : pairs)
                if (p.original.load(std::memory_order_acquire) == h)
                    return p.paired;
        return h;
    }
};
// Writer owns bank construction. A reader pins the published bank for the entire downstream call.
struct Mapping {
    Dispatch* api{};
    XrSession session{};
    XrSpace stage{};
    std::array<XrSpace, spaceLimit> originals{};
    std::array<Bank, 4> banks{};
    // Low byte is the current index, high byte is the previous index plus one.
    std::atomic<unsigned> generation{};
    int current() const {
        return int(generation.load() & 255);
    }
    static int previous(unsigned pair) {
        return int(pair >> 8) - 1;
    }
    std::atomic<unsigned> readers{};
    std::atomic<bool> routed{}, retirePending{};
    std::atomic<XrTime> submitted{}, originFence{};
    std::mutex writer;
    struct Read {
        Mapping& m;
        const Bank* bank{};
        Read(Mapping& m, XrTime t) : m(m) {
            if (!m.routed.load())
                return;
            m.readers.fetch_add(1);
            auto pair = m.generation.load();
            int i = int(pair & 255), old = previous(pair);
            if (old >= 0 && t < m.banks[i].since)
                i = old;
            bank = &m.banks[i];
        }
        ~Read() {
            if (bank)
                m.readers.fetch_sub(1);
        }
        XrSpace operator()(XrSpace h) const {
            return bank ? bank->route(h) : h;
        }
        bool active() const {
            return bank && bank->active;
        }
        bool crossedOrigin(XrTime t) const {
            auto fence = m.originFence.load();
            return active() && fence && t >= fence;
        }
    };
    bool pair(Bank& b, size_t i, XrSpace original, XrTime time) {
        if (!b.active || !original)
            return true;
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        if (XR_FAILED(api->LocateSpace(original, stage, time, &loc)) || (loc.locationFlags & 3) != 3 ||
            !valid(loc.pose))
            return false;
        XrReferenceSpaceCreateInfo ci{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        ci.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
        ci.poseInReferenceSpace = compose(inverse(b.transform), loc.pose);
        XrSpace h{};
        if (XR_FAILED(api->CreateReferenceSpace(session, &ci, &h)))
            return false;
        b.pairs[i].paired = h;
        b.pairs[i].original.store(original, std::memory_order_release);
        return true;
    }
    void release(Bank& b) {
        for (auto& p : b.pairs) {
            p.original.store(nullptr);
            if (p.paired)
                api->DestroySpace(p.paired);
            p.paired = nullptr;
        }
        b.active = false;
        b.since = 0;
    }
    // At most one older frame can have begun when xrWaitFrame returns for the next one.
    bool publish(const Pose* transform, XrTime t, XrTime oldest) {
        std::unique_lock lock(writer, std::try_to_lock);
        if (!lock || readers.load() != 0)
            return false;
        auto state = generation.load();
        int c = int(state & 255), p = previous(state);
        if (p >= 0 && oldest && oldest < banks[c].since)
            return false;
        int next = 0;
        while (next == c || next == p)
            ++next;
        auto& b = banks[next];
        release(b);
        b.since = t;
        b.active = transform != nullptr;
        if (transform) {
            b.transform = *transform;
            for (size_t i = 0; i < spaceLimit; i++)
                if (!pair(b, i, originals[i], t)) {
                    release(b);
                    return false;
                }
        }
        retirePending = true;
        generation.store(unsigned(next) | unsigned(c + 1) << 8);
        routed.store(b.active || banks[c].active);
        return true;
    }
    void retireCompleted() {
        if (!retirePending.load(std::memory_order_relaxed))
            return;
        std::unique_lock lock(writer, std::try_to_lock);
        if (!lock)
            return;
        auto state = generation.load();
        int c = int(state & 255), p = previous(state);
        if (p < 0 || submitted.load() < banks[c].since)
            return;
        generation.store(unsigned(c));
        routed = banks[c].active;
        // Older readers can finish with their private handles. publish() reclaims retained banks later.
        if (!readers.load())
            release(banks[p]);
        retirePending = false;
    }
    bool add(XrSpace h, XrTime time) {
        std::lock_guard lock(writer);
        for (size_t i = 0; i < spaceLimit; i++)
            if (!originals[i]) {
                // Slots with retired handles are recycled only after a new bank is built.
                auto& b = banks[current()];
                if (b.pairs[i].paired)
                    continue;
                int p = previous(generation.load());
                if (p >= 0 && banks[p].pairs[i].paired)
                    continue;
                originals[i] = h;
                return pair(b, i, h, time) && (p < 0 || pair(banks[p], i, h, time));
            }
        return false;
    }
    void remove(XrSpace h) {
        std::lock_guard lock(writer);
        for (size_t i = 0; i < spaceLimit; i++)
            if (originals[i] == h) {
                originals[i] = nullptr;
                for (auto& b : banks)
                    b.pairs[i].original.store(nullptr);
            }
    }
    void reset() {
        std::lock_guard lock(writer);
        for (auto& b : banks)
            release(b);
        originals.fill(nullptr);
        generation = 0;
        routed = false;
        retirePending = false;
        submitted = 0;
        originFence = 0;
    }
};
union LayerCopy {
    XrCompositionLayerProjection projection;
    XrCompositionLayerQuad quad;
    XrCompositionLayerCylinderKHR cylinder;
    XrCompositionLayerCubeKHR cube;
    XrCompositionLayerEquirectKHR sphere;
    XrCompositionLayerEquirect2KHR sphere2;
};
struct Submission {
    std::array<LayerCopy, 32> storage{};
    std::array<const XrCompositionLayerBaseHeader*, 32> layers{};
    XrFrameEndInfo info{};
    template <class T>
    const XrCompositionLayerBaseHeader* copy(T& target, const XrCompositionLayerBaseHeader* src, XrSpace base) {
        target = *reinterpret_cast<const T*>(src);
        target.space = base;
        return reinterpret_cast<const XrCompositionLayerBaseHeader*>(&target);
    }
    bool build(const XrFrameEndInfo& src, const Mapping::Read& mapping) {
        if (src.layerCount > layers.size())
            return false;
        info = src;
        info.layers = layers.data();
        for (unsigned i = 0; i < src.layerCount; i++) {
            auto h = src.layers[i];
            if (!h)
                return false;
            auto& dst = storage[i];
            auto space = mapping(h->space);
            switch (h->type) {
#define COPY_LAYER(type, member)                                                                                  \
    case type:                                                                                                    \
        layers[i] = space == h->space ? h : copy(dst.member, h, space);                                           \
        break
                COPY_LAYER(XR_TYPE_COMPOSITION_LAYER_PROJECTION, projection);
                COPY_LAYER(XR_TYPE_COMPOSITION_LAYER_QUAD, quad);
                COPY_LAYER(XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR, cylinder);
                COPY_LAYER(XR_TYPE_COMPOSITION_LAYER_CUBE_KHR, cube);
                COPY_LAYER(XR_TYPE_COMPOSITION_LAYER_EQUIRECT_KHR, sphere);
                COPY_LAYER(XR_TYPE_COMPOSITION_LAYER_EQUIRECT2_KHR, sphere2);
#undef COPY_LAYER
            default:
                return false;
            }
            if (h->next)
                return false; // No space-bearing composition extension has been qualified.
            if (h->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION) {
                auto pr = reinterpret_cast<const XrCompositionLayerProjection*>(h);
                for (unsigned j = 0; j < pr->viewCount; j++) {
                    auto chain = static_cast<const XrBaseInStructure*>(pr->views[j].next);
                    if (chain && (chain->type != XR_TYPE_COMPOSITION_LAYER_DEPTH_INFO_KHR || chain->next))
                        return false;
                }
            }
        }
        return true;
    }
};
} // namespace alignvr
