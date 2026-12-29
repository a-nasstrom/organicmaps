#pragma once

#include "geometry/point2d.hpp"
#include "geometry/point_with_altitude.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace terrain_generator
{
using Altitude = geometry::Altitude;

// A regular grid of heights: rows run south to north, columns run west to east.
struct HeightsView
{
  Altitude Get(uint32_t x, uint32_t y) const { return m_data[y * m_stride + x]; }

  Altitude const * m_data = nullptr;
  size_t m_stride = 0;
  uint32_t m_cols = 0;
  uint32_t m_rows = 0;
};

// Whether the node and all the ones around it are zero. Such places stay flat, or the relief gets shadows and contour
// lines on the sea.
bool IsSea(HeightsView const & heights, uint32_t x, uint32_t y);

using Triangle = std::array<m2::PointU, 3>;  // CCW grid nodes.

// The indices of the points to keep, the first and the last ones included. The linear interpolation between them
// differs from |heights| by at most |maxError|, and is not below zero on the sea. Depends on |heights| only:
// the meshes on both sides of an edge get the same vertices there.
std::vector<uint32_t> SimplifyLine(std::span<Altitude const> heights, double maxError);

// Covers the grid with a Delaunay mesh which differs from the inner nodes as SimplifyLine does: a greedy insertion
// of the worst node, as in https://github.com/mapbox/delatin. The sides are split by SimplifyLine.
std::vector<Triangle> BuildTin(HeightsView const & heights, double maxError);
}  // namespace terrain_generator
