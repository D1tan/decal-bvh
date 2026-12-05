#include "decal_bvh.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace decal_bvh {
namespace {

constexpr double coordinate_limit = 1e7;

bool supports(const Sphere& sphere)
{
    return sphere.radius >= 0 && sphere.radius <= coordinate_limit &&
           std::all_of(sphere.center.begin(), sphere.center.end(), [](double value) {
               return std::abs(value) <= coordinate_limit;
           });
}

bool supports(const Frustum& view)
{
    return std::all_of(view.begin(), view.end(), [](const Plane& plane) {
        const double length_squared = std::inner_product(plane.normal.begin(), plane.normal.end(),
                                                         plane.normal.begin(), 0.0);
        return std::isfinite(plane.offset) && std::abs(length_squared - 1.0) <= 1e-6;
    });
}

} // namespace

void Bvh::Bounds::include(const Bounds& other)
{
    for (std::size_t axis = 0; axis < low.size(); ++axis) {
        low[axis] = std::min(low[axis], other.low[axis]);
        high[axis] = std::max(high[axis], other.high[axis]);
    }
}

bool Bvh::Bounds::intersects(const Frustum& view) const
{
    for (const Plane& plane : view) {
        // Minimize the signed distance over the box. If even this corner is
        // outside the plane, the whole box can be rejected.
        double distance = plane.offset;
        double magnitude = std::abs(plane.offset);
        for (std::size_t axis = 0; axis < low.size(); ++axis) {
            const double normal = plane.normal[axis];
            const double term = normal * (normal >= 0 ? low[axis] : high[axis]);
            distance += term;
            magnitude += std::abs(term);
        }
        const double tolerance = 16 * std::numeric_limits<double>::epsilon() * magnitude;
        if (distance > tolerance) {
            return false;
        }
    }
    return true;
}

Bvh::Bvh(const std::vector<Sphere>& decals, std::size_t leaf_capacity)
    : decal_count_(decals.size()), leaf_capacity_(std::clamp<std::size_t>(leaf_capacity, 1, 64))
{
    std::vector<Bounds> padded(decals.size());
    permutation_.reserve(decals.size());
    for (Ordinal ordinal = 0; ordinal < decals.size(); ++ordinal) {
        const Sphere& sphere = decals[ordinal];
        if (!supports(sphere)) {
            always_test_.push_back(ordinal);
            continue;
        }
        const double scale = std::max({1.0, sphere.radius, std::abs(sphere.center[0]),
                                       std::abs(sphere.center[1]), std::abs(sphere.center[2])});
        const double radius = sphere.radius + 1e-3 + 64 * std::numeric_limits<float>::epsilon() * scale;
        const double infinity = std::numeric_limits<double>::infinity();
        for (std::size_t axis = 0; axis < sphere.center.size(); ++axis) {
            padded[ordinal].low[axis] = std::nextafter(sphere.center[axis] - radius, -infinity);
            padded[ordinal].high[axis] = std::nextafter(sphere.center[axis] + radius, infinity);
        }
        permutation_.push_back(ordinal);
    }
    if (!permutation_.empty()) {
        build(decals, padded, 0, permutation_.size());
    }
}

std::size_t Bvh::build(const std::vector<Sphere>& decals, const std::vector<Bounds>& padded,
                       std::size_t begin, std::size_t end)
{
    const Ordinal first = permutation_[begin];
    Bounds enclosing = padded[first];
    Bounds centers{decals[first].center, decals[first].center};
    for (std::size_t i = begin + 1; i < end; ++i) {
        const Ordinal ordinal = permutation_[i];
        const Vec3& center = decals[ordinal].center;
        enclosing.include(padded[ordinal]);
        centers.include({center, center});
    }

    const std::size_t index = nodes_.size();
    nodes_.push_back({enclosing, begin, end});
    if (end - begin <= leaf_capacity_) {
        return index;
    }

    std::size_t axis = 0;
    for (std::size_t candidate = 1; candidate < centers.low.size(); ++candidate) {
        if (centers.high[candidate] - centers.low[candidate] >
            centers.high[axis] - centers.low[axis]) {
            axis = candidate;
        }
    }
    const std::size_t middle = begin + (end - begin) / 2;
    const auto order = [&decals, axis](Ordinal a, Ordinal b) {
        const double x = decals[a].center[axis];
        const double y = decals[b].center[axis];
        return x == y ? a < b : x < y;
    };
    std::nth_element(permutation_.begin() + begin, permutation_.begin() + middle,
                     permutation_.begin() + end, order);
    build(decals, padded, begin, middle);
    const std::size_t right = build(decals, padded, middle, end);
    nodes_[index].right_child = right;
    return index;
}

QueryResult Bvh::query(const Frustum& first, const Frustum* second) const
{
    QueryResult result;
    if (!supports(first) || (second && !supports(*second))) {
        result.full_scan_fallback = true;
        result.candidates.resize(decal_count_);
        std::iota(result.candidates.begin(), result.candidates.end(), Ordinal{0});
        return result;
    }

    // Median splits halve the range each level, so the stack can hold at
    // most one pending sibling per bit in a range size, plus the root.
    std::array<std::size_t, std::numeric_limits<std::size_t>::digits + 1> stack{};
    std::size_t pending = 0;
    if (!nodes_.empty()) {
        stack[pending++] = 0;
    }
    result.candidates.reserve(std::min<std::size_t>(decal_count_, 256));
    while (pending > 0) {
        const std::size_t index = stack[--pending];
        const Node& node = nodes_[index];
        ++result.nodes_visited;
        if (!node.bounds.intersects(first) && !(second && node.bounds.intersects(*second))) {
            continue;
        }
        if (node.right_child != 0) {
            stack[pending++] = node.right_child;
            stack[pending++] = index + 1;
        } else {
            result.candidates.insert(result.candidates.end(), permutation_.begin() + node.begin,
                                     permutation_.begin() + node.end);
        }
    }

    // Leaf ranges partition indexed decals, and the exceptional entries are
    // disjoint from those ranges. Each emitted ordinal is therefore unique.
    result.candidates.insert(result.candidates.end(), always_test_.begin(), always_test_.end());
    std::sort(result.candidates.begin(), result.candidates.end());
    return result;
}

} // namespace decal_bvh
