#include "wearable/wearable_tests/gps_simulator.hpp"

#include "routing/route.hpp"

#include "geometry/mercator.hpp"

#include <cmath>
#include <random>

namespace wearable_tests
{
namespace
{
// The bearing of the line from `from` to `to`, degrees clockwise from the north.
double Bearing(m2::PointD const & from, m2::PointD const & to)
{
  double const degrees = std::atan2(to.x - from.x, to.y - from.y) * 180 / M_PI;
  return degrees < 0 ? degrees + 360 : degrees;
}

// The point some meters to the right of the direction (east of north is right), in mercator.
m2::PointD ToTheRight(m2::PointD const & point, m2::PointD const & direction, double meters)
{
  double const length = direction.Length();
  if (length == 0 || meters == 0)
    return point;
  // Mercator meters grow with the latitude: a meter here is this many mercator units.
  double const unit = mercator::MetersToMercator(1) / std::cos(mercator::YToLat(point.y) * M_PI / 180);
  m2::PointD const right(direction.y / length, -direction.x / length);
  return point + right * (meters * unit);
}
}  // namespace

std::vector<location::GpsInfo> Simulate(std::vector<m2::PointD> const & line, double speedMps,
                                        GpsSimulation const & simulation, std::vector<Detour> const & detours)
{
  std::vector<location::GpsInfo> fixes;
  if (line.size() < 2 || speedMps <= 0)
    return fixes;
  std::mt19937 random(simulation.m_seed);
  std::uniform_real_distribution<double> uniform(0, 1);
  // The error wanders: a slow wave of a random phase and period, as the GPS's drift.
  double const phase = uniform(random) * 2 * M_PI;
  double const period = 80 + uniform(random) * 60;

  double along = 0;
  double next = 0;
  double time = 1'800'000'000;
  // The way itself, with its detours and without the error, and the detour there: the course and the speed are of it.
  m2::PointD lastWay = line.front();
  double lastDetour = 0;
  for (size_t i = 1; i < line.size(); ++i)
  {
    double const meters = mercator::DistanceOnEarth(line[i - 1], line[i]);
    m2::PointD const direction = line[i] - line[i - 1];
    for (; next <= along + meters; next += simulation.m_stepMeters)
    {
      double const share = meters > 0 ? (next - along) / meters : 0;
      m2::PointD point = line[i - 1] + direction * share;
      double const error = simulation.m_noiseMeters * std::sin(next / period * 2 * M_PI + phase);
      double detourMeters = 0;
      for (auto const & detour : detours)
        if (next >= detour.m_fromMeters && next <= detour.m_fromMeters + detour.m_lengthMeters)
          detourMeters += detour.m_offsetMeters;
      m2::PointD const way = ToTheRight(point, direction, detourMeters);
      bool const isAside = detourMeters != lastDetour;
      double const course = isAside ? Bearing(lastWay, way) : Bearing(line[i - 1], line[i]);
      double const speed =
          isAside ? mercator::DistanceOnEarth(lastWay, way) / simulation.m_stepMeters * speedMps : speedMps;
      lastWay = way;
      lastDetour = detourMeters;
      point = ToTheRight(point, direction, error + detourMeters);
      if (simulation.m_dropoutShare > 0 && uniform(random) < simulation.m_dropoutShare)
        continue;

      location::GpsInfo fix;
      fix.m_source = location::EUser;
      fix.m_timestamp = time + next / speedMps;
      ms::LatLon const latLon = mercator::ToLatLon(point);
      fix.m_latitude = latLon.m_lat;
      fix.m_longitude = latLon.m_lon;
      fix.m_horizontalAccuracy = simulation.m_accuracyMeters;
      fix.m_bearing = course;
      fix.m_speed = speed;
      fixes.push_back(fix);
    }
    along += meters;
  }
  return fixes;
}

std::vector<location::GpsInfo> Simulate(routing::Route const & route, GpsSimulation const & simulation,
                                        std::vector<Detour> const & detours)
{
  double const time = route.GetTotalTimeSec();
  double const speed = simulation.m_speedMps.value_or(time > 0 ? route.GetTotalDistanceMeters() / time : 1.4);
  auto const & points = route.GetPoly().GetPoints();
  return Simulate(std::vector<m2::PointD>(points.begin(), points.end()), speed, simulation, detours);
}
}  // namespace wearable_tests
