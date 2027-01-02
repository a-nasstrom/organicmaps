#include "generator/tunnel_bridge_altitudes.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>

namespace generator
{
namespace
{
// A part of a road between two joints.
struct Section
{
  size_t m_road;
  size_t m_first;
  size_t m_last;
  uint32_t m_from;
  uint32_t m_to;
  double m_lengthM;
};

struct Joint
{
  double m_altitude = 0.0;
  bool m_isFixed = false;
  // Other joints with weights.
  std::vector<std::pair<uint32_t, double>> m_neighbours;
};

// Solves "the height of each free joint is the weighted mean of its neighbours" by conjugate gradients.
void SolveFreeJoints(std::vector<Joint> & joints, std::vector<uint32_t> const & component)
{
  size_t const n = component.size();
  std::unordered_map<uint32_t, size_t> index;
  for (size_t i = 0; i < n; ++i)
    index.emplace(component[i], i);

  std::vector<double> diagonal(n), x(n), residual(n), direction(n), product(n);
  double anchorsSum = 0.0, anchorsWeight = 0.0;
  for (size_t i = 0; i < n; ++i)
  {
    for (auto const & [to, weight] : joints[component[i]].m_neighbours)
    {
      diagonal[i] += weight;
      if (!joints[to].m_isFixed)
        continue;
      residual[i] += weight * joints[to].m_altitude;
      anchorsSum += joints[to].m_altitude;
      anchorsWeight += 1.0;
    }
  }

  // A network that never comes to the surface keeps the heights of the ground.
  if (anchorsWeight == 0.0)
    return;

  auto const multiply = [&](std::vector<double> const & v, std::vector<double> & result)
  {
    for (size_t i = 0; i < n; ++i)
    {
      result[i] = diagonal[i] * v[i];
      for (auto const & [to, weight] : joints[component[i]].m_neighbours)
        if (!joints[to].m_isFixed)
          result[i] -= weight * v[index.at(to)];
    }
  };

  x.assign(n, anchorsSum / anchorsWeight);
  multiply(x, product);
  double rho = 0.0;
  for (size_t i = 0; i < n; ++i)
  {
    residual[i] -= product[i];
    direction[i] = residual[i] / diagonal[i];
    rho += residual[i] * direction[i];
  }

  double const enough = rho * 1e-16;
  for (size_t step = 0; step < 10 * n && rho > enough; ++step)
  {
    multiply(direction, product);
    double curvature = 0.0;
    for (size_t i = 0; i < n; ++i)
      curvature += direction[i] * product[i];
    if (curvature <= 0.0)
      break;

    double const alpha = rho / curvature;
    double nextRho = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
      x[i] += alpha * direction[i];
      residual[i] -= alpha * product[i];
      nextRho += residual[i] * residual[i] / diagonal[i];
    }
    for (size_t i = 0; i < n; ++i)
      direction[i] = residual[i] / diagonal[i] + nextRho / rho * direction[i];
    rho = nextRho;
  }

  for (size_t i = 0; i < n; ++i)
    joints[component[i]].m_altitude = x[i];
}
}  // namespace

void LevelTunnelsAndBridges(std::vector<TunnelOrBridge> & roads, GroundPoints const & groundPoints)
{
  // Joints are the ends of roads, the points shared by several roads and the points on the ground.
  std::unordered_map<m2::PointD, uint32_t, m2::PointD::Hash> visits;
  for (auto const & road : roads)
  {
    CHECK_EQUAL(road.m_points.size(), road.m_altitudes.size(), ());
    for (auto const & p : road.m_points)
      ++visits[p];
  }

  std::vector<Joint> joints;
  std::unordered_map<m2::PointD, uint32_t, m2::PointD::Hash> jointIds;
  auto const getJoint = [&](TunnelOrBridge const & road, size_t i)
  {
    auto const [it, isNew] = jointIds.emplace(road.m_points[i], static_cast<uint32_t>(joints.size()));
    if (isNew)
      joints.push_back({static_cast<double>(road.m_altitudes[i]), groundPoints.contains(road.m_points[i]), {}});
    return it->second;
  };

  std::vector<Section> sections;
  for (size_t r = 0; r < roads.size(); ++r)
  {
    auto const & road = roads[r];
    size_t first = 0;
    double length = 0.0;
    for (size_t i = 1; i < road.m_points.size(); ++i)
    {
      length += mercator::DistanceOnEarth(road.m_points[i - 1], road.m_points[i]);
      if (i + 1 != road.m_points.size() && visits[road.m_points[i]] == 1 && !groundPoints.contains(road.m_points[i]))
        continue;

      sections.push_back({r, first, i, getJoint(road, first), getJoint(road, i), length});
      first = i;
      length = 0.0;
    }
  }

  for (auto const & s : sections)
  {
    // Joints may be at the same place only by rounding, 1 cm keeps the weights finite.
    double const weight = 1.0 / std::max(s.m_lengthM, 0.01);
    joints[s.m_from].m_neighbours.emplace_back(s.m_to, weight);
    joints[s.m_to].m_neighbours.emplace_back(s.m_from, weight);
  }

  for (auto & joint : joints)
    if (joint.m_neighbours.size() == 1)
      joint.m_isFixed = true;

  std::vector<bool> isSeen(joints.size());
  for (uint32_t start = 0; start < joints.size(); ++start)
  {
    if (joints[start].m_isFixed || isSeen[start])
      continue;

    isSeen[start] = true;
    std::vector<uint32_t> component = {start};
    for (size_t i = 0; i < component.size(); ++i)
    {
      for (auto const & neighbour : joints[component[i]].m_neighbours)
      {
        auto const to = neighbour.first;
        if (joints[to].m_isFixed || isSeen[to])
          continue;
        isSeen[to] = true;
        component.push_back(to);
      }
    }
    SolveFreeJoints(joints, component);
  }

  for (auto const & s : sections)
  {
    auto & road = roads[s.m_road];
    double const from = joints[s.m_from].m_altitude;
    double const to = joints[s.m_to].m_altitude;
    double passed = 0.0;
    for (size_t i = s.m_first; i <= s.m_last; ++i)
    {
      if (i != s.m_first)
        passed += mercator::DistanceOnEarth(road.m_points[i - 1], road.m_points[i]);
      double const part = s.m_lengthM > 0.0 ? passed / s.m_lengthM : 0.0;
      road.m_altitudes[i] = static_cast<geometry::Altitude>(std::lround(from + (to - from) * part));
    }
  }
}
}  // namespace generator
