#include "app/organicmaps/wear/core/WearRouter.hpp"

#include "wearable/elevation_profile.hpp"
#include "wearable/route_ahead.hpp"
#include "wearable/route_composition.hpp"

#include "routing/route.hpp"

#include "geometry/mercator.hpp"

#include <cstring>

namespace wear
{
namespace
{
// MWMWatchRouter: the chart's points, and the finer profile the pace is learned on.
size_t constexpr kRouteChartPoints = 120;
size_t constexpr kRoutePacePoints = 1000;

class RouteWriter
{
public:
  template <typename T>
  void Raw(T value)
  {
    auto const * p = reinterpret_cast<uint8_t const *>(&value);
    m_bytes.insert(m_bytes.end(), p, p + sizeof(T));
  }

  // Count, then latitude and longitude as float pairs.
  void LatLons(std::vector<m2::PointD> const & points)
  {
    Raw(static_cast<int32_t>(points.size()));
    for (auto const & point : points)
    {
      ms::LatLon const latLon = mercator::ToLatLon(point);
      Raw(static_cast<float>(latLon.m_lat));
      Raw(static_cast<float>(latLon.m_lon));
    }
  }

  std::vector<uint8_t> Take() { return std::move(m_bytes); }

private:
  std::vector<uint8_t> m_bytes;
};
}  // namespace

routing::VehicleType ToVehicle(RouteType type)
{
  switch (type)
  {
  case RouteType::Pedestrian: return routing::VehicleType::Pedestrian;
  case RouteType::Bicycle: return routing::VehicleType::Bicycle;
  case RouteType::Car: return routing::VehicleType::Car;
  case RouteType::Transit: return routing::VehicleType::Transit;
  // Its distance and time are a walk's, as on the phone.
  case RouteType::Ruler: return routing::VehicleType::Pedestrian;
  }
  return routing::VehicleType::Pedestrian;
}

WearRouter::WearRouter(DataSource & dataSource) : m_builder(dataSource) {}

void WearRouter::SetPaces(std::string const & foot, std::string const & bicycle)
{
  m_footPace = wearable::PersonalPace::FromString(foot);
  m_bicyclePace = wearable::PersonalPace::FromString(bicycle);
}

routing::RouterResultCode WearRouter::Build(RouteType type, std::vector<m2::PointD> checkpoints,
                                            std::optional<m2::PointD> const & user)
{
  std::shared_ptr<routing::Route> route;
  auto const code = type == RouteType::Ruler ? m_builder.BuildRuler(std::move(checkpoints), route)
                                             : m_builder.Build(ToVehicle(type), std::move(checkpoints), route);
  m_guidance.reset();
  if (route)
    KeepRoute(std::move(route), type);
  // From a chosen start, the way there from the user, guided before the route.
  if (m_guidance && user)
  {
    std::shared_ptr<routing::Route> approach;
    m_builder.BuildApproach(ToVehicle(type), *user, m_guidance->GetRoute().GetPoly().GetPoints().front(), approach);
    m_guidance->SetApproach(std::move(approach));
  }
  return code;
}

wearable::PersonalPace::Bands const * WearRouter::GetPaceBands(RouteType type) const
{
  switch (type)
  {
  case RouteType::Pedestrian:
  case RouteType::Transit: return m_footPace ? &*m_footPace : nullptr;
  case RouteType::Bicycle: return m_bicyclePace ? &*m_bicyclePace : nullptr;
  default: return nullptr;
  }
}

// As MWMWatchRouter.keepRoute: the route's time at the user's pace on its grades, learned on earlier routes.
void WearRouter::KeepRoute(std::shared_ptr<routing::Route> route, RouteType type)
{
  std::optional<wearable::PersonalPace> pace;
  if (auto const * bands = GetPaceBands(type))
  {
    // On a profile finer than the chart's, straight over bridges and through tunnels as it.
    auto const profile = wearable::MakeElevationProfile(*route, kRoutePacePoints, m_builder.GetBridgesAndTunnels(*route));
    if (!profile.IsEmpty())
    {
      std::vector<double> const altitudes(profile.m_altitudes.begin(), profile.m_altitudes.end());
      std::vector<double> seconds;
      seconds.reserve(profile.m_distancesMeters.size());
      for (double const distance : profile.m_distancesMeters)
        seconds.push_back(wearable::route_ahead::GetTimeAt(*route, distance));
      pace.emplace();
      pace->SetRoute(profile.m_distancesMeters, altitudes, seconds);
      pace->SetBands(*bands);
    }
  }
  m_guidance.emplace(std::move(route), ToVehicle(type));
  if (pace)
    m_guidance->SetPace(std::move(*pace));
  m_type = type;
}

std::vector<std::string> WearRouter::FindMissingMapsAlongRoute()
{
  if (!m_guidance)
    return {};
  std::vector<m2::PointD> line;
  if (auto const * approach = m_guidance->GetApproach())
    line = approach->GetPoly().GetPoints();
  auto const & route = m_guidance->GetRoute().GetPoly().GetPoints();
  line.insert(line.end(), route.begin(), route.end());
  return m_builder.FindMissingMapsAlong(line);
}

// The route's line, its distance and time at the user's pace; the approach's line, distance and time; the
// elevation (points, ascent, descent, lowest and highest, hiking and cycling grades); the surfaces and ways in
// meters, none for lines along no roads the maps know.
std::vector<uint8_t> WearRouter::GetRouteData() const
{
  RouteWriter w;
  if (!m_guidance)
    return w.Take();
  auto const & route = m_guidance->GetRoute();
  w.LatLons(route.GetPoly().GetPoints());
  double const total = route.GetTotalDistanceMeters();
  w.Raw(total);
  w.Raw(m_guidance->GetSeconds(0, total));

  auto const * approach = m_guidance->GetApproach();
  w.LatLons(approach ? approach->GetPoly().GetPoints() : std::vector<m2::PointD>());
  w.Raw(approach ? approach->GetTotalDistanceMeters() : 0.0);
  w.Raw(approach ? approach->GetTotalTimeSec() : 0.0);

  // Straight over bridges and through tunnels, not along the terrain under or over them.
  auto const profile = wearable::MakeElevationProfile(route, kRouteChartPoints, m_builder.GetBridgesAndTunnels(route));
  w.Raw(static_cast<int32_t>(profile.m_altitudes.size()));
  for (size_t i = 0; i < profile.m_altitudes.size(); ++i)
  {
    w.Raw(static_cast<float>(profile.m_distancesMeters[i]));
    w.Raw(static_cast<float>(profile.m_altitudes[i]));
  }
  double const length = profile.m_distancesMeters.empty() ? 0 : profile.m_distancesMeters.back();
  w.Raw(static_cast<double>(profile.m_ascentMeters));
  w.Raw(static_cast<double>(profile.m_descentMeters));
  w.Raw(static_cast<int32_t>(profile.m_minAltitude));
  w.Raw(static_cast<int32_t>(profile.m_maxAltitude));
  w.Raw(static_cast<int32_t>(wearable::GetHikingGrade(length, profile.m_ascentMeters)));
  w.Raw(static_cast<int32_t>(wearable::GetCyclingGrade(length, profile.m_ascentMeters)));

  auto const composition = m_builder.GetComposition(route);
  double const compositionTotal = composition.GetTotalMeters();
  double const other = composition.m_wayMeters[static_cast<size_t>(wearable::RouteComposition::Way::Other)];
  // A track's or the ruler's lines go along no roads the maps know.
  bool const hasComposition = compositionTotal > 0 && other <= compositionTotal * 0.9;
  w.Raw(static_cast<uint8_t>(hasComposition ? 1 : 0));
  if (hasComposition)
  {
    w.Raw(static_cast<int32_t>(composition.m_surfaceMeters.size()));
    for (double const meters : composition.m_surfaceMeters)
      w.Raw(meters);
    w.Raw(static_cast<int32_t>(composition.m_wayMeters.size()));
    for (double const meters : composition.m_wayMeters)
      w.Raw(meters);
  }
  return w.Take();
}
}  // namespace wear
