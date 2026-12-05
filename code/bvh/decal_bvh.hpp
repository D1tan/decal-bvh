#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace decal_bvh {

using Vec3 = std::array<double, 3>;
using Ordinal = std::size_t;

struct Sphere {
    Vec3 center;
    double radius;
};

// Inside a plane means dot(normal, point) + offset <= 0.
struct Plane {
    Vec3 normal;
    double offset;
};

using Frustum = std::vector<Plane>;

struct QueryResult {
    // Indices into the original scene array, sorted in scene order.
    std::vector<Ordinal> candidates;
    std::size_t nodes_visited = 0;
    bool full_scan_fallback = false;
};

// An owned geometry snapshot. A scene update can publish a newly built tree.
class Bvh {
public:
    explicit Bvh(const std::vector<Sphere>& decals, std::size_t leaf_capacity = 16);

    // Leaves emit conservative candidates for either view. The caller applies
    // its original per-decal filters and drawing order after this broad phase.
    QueryResult query(const Frustum& first, const Frustum* second = nullptr) const;

private:
    struct Bounds {
        Vec3 low;
        Vec3 high;

        void include(const Bounds& other);
        bool intersects(const Frustum& view) const;
    };

    struct Node {
        Bounds bounds;
        std::size_t begin;
        std::size_t end;
        std::size_t right_child = 0; // Internal nodes store their left child next.
    };

    std::size_t build(const std::vector<Sphere>& decals,
                      const std::vector<Bounds>& bounds,
                      std::size_t begin, std::size_t end);

    std::size_t decal_count_;
    std::size_t leaf_capacity_;
    std::vector<Node> nodes_;
    std::vector<Ordinal> permutation_;
    std::vector<Ordinal> always_test_;
};

} // namespace decal_bvh
