#pragma once

#include "wearable/guidance.hpp"
#include "wearable/personal_pace.hpp"
#include "wearable/route_builder.hpp"

#include "routing/routing_callbacks.hpp"
#include "routing/vehicle_mask.hpp"

#include "geometry/point2d.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace wear
{
// The ways of travel of the watch apps (MWMWatchRouteType): the ruler is straight lines timed as a walk.
enum class RouteType : int32_t
{
  Pedestrian,
  Bicycle,
  Car,
  Transit,
  Ruler,
};

routing::VehicleType ToVehicle(RouteType type);

// What MWMWatchRouter does for planning on watchOS: builds a route through the points with
// wearable::RouteBuilder, the approach to its start from the user, and keeps it in a wearable::Guidance with
// the user's pace for its time. Not thread-safe: one thread builds (the app's router thread); Cancel from any.
class WearRouter
{
public:
  explicit WearRouter(DataSource & dataSource);

  void SetCountries(std::vector<std::string> countries) { m_builder.SetCountries(std::move(countries)); }
  // The kept paces (PersonalPace::ToString) on foot and by bicycle; empty for none yet.
  void SetPaces(std::string const & foot, std::string const & bicycle);

  // Through the checkpoints: the start, the stops, the finish. With a user position, the approach from it.
  routing::RouterResultCode Build(RouteType type, std::vector<m2::PointD> checkpoints,
                                  std::optional<m2::PointD> const & user);
  void Cancel() { m_builder.Cancel(); }
  void Clear() { m_guidance.reset(); }

  // The route kept by the last build, see WriteRoute in WearRouterJni.cpp; empty without one.
  std::vector<uint8_t> GetRouteData() const;
  std::vector<std::string> FindMissingMaps(std::vector<m2::PointD> const & checkpoints)
  {
    return m_builder.FindMissingMaps(checkpoints);
  }
  // Under the approach and the route.
  std::vector<std::string> FindMissingMapsAlongRoute();

private:
  void KeepRoute(std::shared_ptr<routing::Route> route, RouteType type);
  wearable::PersonalPace::Bands const * GetPaceBands(RouteType type) const;

  wearable::RouteBuilder m_builder;
  std::optional<wearable::Guidance> m_guidance;
  RouteType m_type = RouteType::Pedestrian;
  std::optional<wearable::PersonalPace::Bands> m_footPace;
  std::optional<wearable::PersonalPace::Bands> m_bicyclePace;
};
}  // namespace wear
