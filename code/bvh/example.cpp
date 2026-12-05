#include "decal_bvh.hpp"

#include <iostream>
#include <limits>

int main()
{
    using namespace decal_bvh;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const std::vector<Sphere> decals = {
        {{0, 0, 0}, 0.5}, {{5, 0, 0}, 0.5}, {{-5, 0, 0}, 0.5}, {{nan, 0, 0}, 0.5}
    };
    const Bvh tree(decals, 1);
    // Slabs [-1, 1] and [4, 6] along X. Y and Z are unrestricted.
    const Frustum first = {{{1, 0, 0}, -1}, {{-1, 0, 0}, -1}};
    const Frustum second = {{{1, 0, 0}, -6}, {{-1, 0, 0}, 4}};
    const QueryResult result = tree.query(first, &second);
    std::cout << "Candidate ordinals:";
    for (const Ordinal ordinal : result.candidates) {
        std::cout << ' ' << ordinal;
    }
    std::cout << '\n';
    return result.candidates == std::vector<Ordinal>{0, 1, 3} ? 0 : 1;
}
