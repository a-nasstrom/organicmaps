#pragma once

#include "routing/vehicle_mask.hpp"

#include "platform/location.hpp"

#include "geometry/point2d.hpp"

#include <cstdint>
#include <optional>

namespace wearable
{
// Which positions of a workout make its way: the route saved with the workout (to Health on watchOS, to
// Health Connect on Wear OS) and the distance done when the watch does not measure it. A position is kept
// when it is accurate enough, later than the last kept one and not a jump faster than the way of travel
// allows; after a jump that the next positions confirm, the way goes on from there, the jump not counted.
class WorkoutRouteFilter
{
public:
  explicit WorkoutRouteFilter(routing::VehicleType type);

  // True when the position is kept for the way.
  bool Add(location::GpsInfo const & info);
  // Along the kept positions.
  double GetDistanceMeters() const { return m_distanceMeters; }
  // By the last position kept, 0 for the first one and after a confirmed jump.
  double GetLastAddedMeters() const { return m_lastAddedMeters; }

private:
  struct Fix
  {
    m2::PointD m_point;
    double m_time = 0;
  };

  bool IsReachable(Fix const & from, Fix const & to) const;

  double m_maxSpeedMps;
  std::optional<Fix> m_last;
  // Positions after a jump, each reachable from the one before: once enough, the way goes on from them.
  std::optional<Fix> m_jump;
  uint32_t m_jumpCount = 0;
  double m_distanceMeters = 0;
  double m_lastAddedMeters = 0;
};
}  // namespace wearable
