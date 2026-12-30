#pragma once

#include "testing/testing.hpp"

#include "wearable/route_generator.hpp"

#include "geometry/latlon.hpp"
#include "geometry/mercator.hpp"

#include <optional>
#include <string>
#include <vector>

// The round trip asked for as both watches' bridges pass it (watch_bridge_tests.mm, wear_bridge_tests.cpp).
namespace loop_cases
{
struct Case
{
  bool m_isBicycle;
  int m_climb;
  int m_surface;
  // -1 for any.
  int m_side;
  std::optional<ms::LatLon> m_towards;

  wearable::LoopClimb m_coreClimb;
  wearable::LoopSurface m_coreSurface;
};

inline std::vector<Case> GetCases()
{
  using Climb = wearable::LoopClimb;
  using Surface = wearable::LoopSurface;
  return {{false, 0, 0, -1, {}, Climb::Any, Surface::Any},
          {true, 1, 0, 0, {}, Climb::Flatter, Surface::Any},
          {false, 2, 1, 7, {}, Climb::Hilly, Surface::Trails},
          {true, 0, 2, -1, ms::LatLon(46.7, 14.4), Climb::Any, Surface::Paved},
          // Both, as the watches keep the side while a point is chosen.
          {false, 1, 1, 3, ms::LatLon(-10, -20), Climb::Flatter, Surface::Trails}};
}

template <typename Make>
void Test(std::string const & who, Make const & make)
{
  ms::LatLon const start(46.6257, 14.29);
  double constexpr kMeters = 16093.44;
  for (auto const & c : GetCases())
  {
    wearable::LoopRequest const request = make(c, start, kMeters);
    TEST_EQUAL(request.m_type, c.m_isBicycle ? routing::VehicleType::Bicycle : routing::VehicleType::Pedestrian, (who));
    TEST(request.m_start.EqualDxDy(mercator::FromLatLon(start), 1e-9), (who));
    TEST_EQUAL(request.m_lengthMeters, kMeters, (who));
    TEST(request.m_climb == c.m_coreClimb, (who, c.m_climb));
    TEST(request.m_surface == c.m_coreSurface, (who, c.m_surface));
    TEST_EQUAL(request.m_side.value_or(-1), c.m_side, (who));
    TEST_EQUAL(request.m_towards.has_value(), c.m_towards.has_value(), (who));
    if (c.m_towards)
      TEST(request.m_towards->EqualDxDy(mercator::FromLatLon(*c.m_towards), 1e-9), (who));
  }
}
}  // namespace loop_cases
