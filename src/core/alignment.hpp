#pragma once
#include <openxr/openxr.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>

namespace alignvr {
using Pose = XrPosef;
using Vec = XrVector3f;
using Quat = XrQuaternionf;
constexpr Pose identity{{0, 0, 0, 1}, {0, 0, 0}};
constexpr float pi = 3.14159265358979323846f;
constexpr float rad(float degrees) {
    return degrees * (pi / 180.f);
}
inline Vec add(Vec a, Vec b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec scale(Vec a, float f) {
    return {a.x * f, a.y * f, a.z * f};
}
inline Vec cross(Vec a, Vec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec v) {
    return std::hypot(v.x, v.y, v.z);
}
inline float dot(Quat a, Quat b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}
inline Quat unit(Quat a) {
    float f = 1.f / std::sqrt(dot(a, a));
    return {a.x * f, a.y * f, a.z * f, a.w * f};
}
inline bool valid(Pose p) {
    float n = dot(p.orientation, p.orientation);
    return std::isfinite(n) && n > 1.e-8f && n < 1.e8f && length(p.position) < 100.f;
}
inline Quat product(Quat a, Quat b) {
    Vec u{a.x, a.y, a.z}, v{b.x, b.y, b.z};
    auto t = add(add(scale(u, b.w), scale(v, a.w)), cross(u, v));
    return unit({t.x, t.y, t.z, a.w * b.w - (u.x * v.x + u.y * v.y + u.z * v.z)});
}
inline Vec rotate(Quat q, Vec v) {
    Vec u{q.x, q.y, q.z};
    return add(v, scale(cross(u, add(cross(u, v), scale(v, q.w))), 2));
}
inline Pose compose(Pose a, Pose b) {
    return {product(a.orientation, b.orientation), add(a.position, rotate(a.orientation, b.position))};
}
inline Pose inverse(Pose p) {
    Quat q{-p.orientation.x, -p.orientation.y, -p.orientation.z, p.orientation.w};
    return {q, rotate(q, scale(p.position, -1))};
}
inline Quat yaw(float angle) {
    return {0, std::sin(angle / 2), 0, std::cos(angle / 2)};
}
inline std::optional<Pose> upright(Pose p) {
    if (!valid(p))
        return {};
    Vec f = rotate(unit(p.orientation), {0, 0, -1});
    if (std::hypot(f.x, f.z) < 0.05f)
        return {};
    return Pose{yaw(std::atan2(-f.x, -f.z)), p.position};
}
inline float angle(Quat a, Quat b) {
    // Difference quaternion avoids acos precision loss for small angles.
    auto d = product({-a.x, -a.y, -a.z, a.w}, b);
    return 2 * std::atan2(length({d.x, d.y, d.z}), std::abs(d.w));
}
inline Pose correction(Pose baseline, Pose reference) {
    return compose(baseline, inverse(reference));
}
inline Pose pairedOffset(Pose natural, Pose mapping, Pose appOffset) {
    return compose(inverse(natural), compose(inverse(mapping), compose(natural, appOffset)));
}
inline Pose rebased(Pose newInOld, Pose oldAnchor) {
    return compose(inverse(newInOld), oldAnchor);
}
inline Pose rebasePhysicalAnchor(Pose saved, Pose current, Pose target) {
    return compose(current, compose(inverse(saved), target));
}
using Points = std::array<Vec,3>;
struct PointReference {
    Points positions{};
    Pose target{identity};
};
inline Vec difference(Vec a, Vec b) { return add(a,scale(b,-1)); }
inline bool goodPoints(const Points& points) {
    float longest = 0, horizontal = 0;
    for (unsigned i=0;i<3;++i) {
        if (!(length(points[i]) < 100)) return false;
        const Vec edge = difference(points[i], points[(i+1)%3]);
        const float distance = length(edge);
        if (distance < .12f) return false;
        longest = std::max(longest,distance);
        horizontal = std::max(horizontal,std::hypot(edge.x,edge.z));
    }
    const auto normal = cross(difference(points[1],points[0]),difference(points[2],points[0]));
    return horizontal >= .30f && length(normal) >= .06f * longest;
}
inline std::optional<Pose> fitButtons(const Points& saved, const Points& current) {
    if (!goodPoints(saved) || !goodPoints(current)) return {};
    auto center = [](const Points& p) { return scale(add(add(p[0],p[1]),p[2]),1.f/3); };
    const Vec a = center(saved), b = center(current);
    float cosine=0, sine=0;
    for (unsigned i=0;i<3;++i) {
        const auto u=difference(saved[i],a), v=difference(current[i],b);
        cosine += u.x*v.x + u.z*v.z;
        sine += u.z*v.x - u.x*v.z;
    }
    if (std::hypot(cosine,sine)<.0001f) return {};
    const auto rotation=yaw(std::atan2(sine,cosine));
    Pose room{rotation,difference(b,rotate(rotation,a))};
    for (unsigned i=0;i<3;++i)
        if (length(difference(add(rotate(rotation,saved[i]),room.position),current[i])) > .012f) return {};
    return room;
}
inline std::optional<Pose> nudge(Pose start, Pose k, Vec viewpoint, float yawLeft) {
    // A positive movement of the pilot requires the opposite movement of K.
    k.position = add(k.position, rotate(start.orientation, scale(viewpoint, -1)));
    k.orientation = product(k.orientation, yaw(-yawLeft));
    if (length(add(k.position, scale(start.position, -1))) > 1.00001f ||
        angle(start.orientation, k.orientation) > rad(45.001f))
        return {};
    return k;
}
struct SampleResult {
    Pose mean;
    float radius, angularRadius;
};
inline std::optional<SampleResult> poseAverage(std::span<const Pose> samples) {
    if (samples.size() < 10)
        return {};
    const Vec origin = samples.front().position;
    Vec offsets{};
    Quat sum{};
    for (auto p : samples) {
        if (!valid(p))
            return {};
        offsets = add(offsets, difference(p.position, origin));
        auto q = unit(p.orientation);
        float s = dot(q, samples.front().orientation) < 0 ? -1.f : 1.f;
        sum = {sum.x + s * q.x, sum.y + s * q.y, sum.z + s * q.z, sum.w + s * q.w};
    }
    if (dot(sum, sum) < 0.0001f)
        return {};
    SampleResult out{{unit(sum), add(origin, scale(offsets, 1.f / float(samples.size())))}, 0, 0};
    for (auto p : samples) {
        out.radius = std::max(out.radius, length(add(p.position, scale(out.mean.position, -1))));
        out.angularRadius = std::max(out.angularRadius, angle(p.orientation, out.mean.orientation));
    }
    return out;
}
constexpr XrSpaceLocationFlags trackingBits =
    XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
    XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
inline bool tracked(XrSpaceLocationFlags f) {
    return (f & trackingBits) == trackingBits;
}
} // namespace alignvr
