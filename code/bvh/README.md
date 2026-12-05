# Standalone decal BVH

This C++17 implementation reproduces the benchmark's BVH algorithm with standard-library types. The performance measurements come from the UE Renderer integration. Its original snippets and source locations are linked in the [integration notes](../README.md).

1. **Build.** Expand each supported decal sphere into a padded AABB. Recursively partition sphere centers at the median along the widest axis. Store nodes in a flat array and leaves as ranges into an ordinal permutation.
2. **Query.** Traverse with an explicit stack. Skip a subtree when its box misses the first view and any paired view. Emit the full range of each surviving leaf and append exceptional geometry for downstream checking.
3. **Return candidates.** Restore original scene order by sorting the ordinals. An invalid frustum returns every ordinal. The renderer can apply its exact visibility, material and ordering rules to this result.

[Public API](decal_bvh.hpp) · [Build and query implementation](decal_bvh.cpp) · [Runnable example](example.cpp)

Run from the repository root with a C++17 compiler:

```sh
g++ -std=c++17 -O2 code/bvh/decal_bvh.cpp code/bvh/example.cpp -o bvh-example
./bvh-example
```

Expected output is `Candidate ordinals: 0 1 3`. The two slabs select decals 0 and 1. Decal 3 has unsupported geometry and stays in the candidate list.

A plane uses an outward unit normal, with `dot(normal, point) + offset <= 0` on the inside. Output is a conservative candidate set for the supplied half-spaces. A const tree can be reused across views, and rebuilding from updated spheres produces a new snapshot.
