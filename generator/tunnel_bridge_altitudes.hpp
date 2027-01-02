#pragma once

#include "geometry/point2d.hpp"
#include "geometry/point_with_altitude.hpp"

#include <unordered_set>
#include <vector>

namespace generator
{
struct TunnelOrBridge
{
  std::vector<m2::PointD> m_points;
  // Heights of the ground at |m_points|.
  geometry::Altitudes m_altitudes;
};

using GroundPoints = std::unordered_set<m2::PointD, m2::PointD::Hash>;

/// Replaces the heights of the ground above tunnels and under bridges with the heights of the roads themselves.
/// A road is as high as the ground only at |groundPoints|, where it meets roads that are neither tunnels nor bridges,
/// and at dead ends. It goes straight between them. Where only tunnels and bridges meet, the height is such
/// that the climbs and descents of the roads that meet there are balanced.
void LevelTunnelsAndBridges(std::vector<TunnelOrBridge> & roads, GroundPoints const & groundPoints);
}  // namespace generator
