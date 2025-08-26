#pragma once
#include <vector>
#include <utility>
#include <cstdint>
#include "Math.h"

struct Mesh {
    std::vector<Vec3f> vertices;               // positions
    std::vector<std::pair<int,int>> edges;     // pairs of vertex indices (0-based)
};
