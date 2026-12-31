#include "wearable/route_ahead.hpp"

#include "routing/base/followed_polyline.hpp"
#include "routing/route.hpp"

#include "cpu_render/outdoor_places.hpp"

#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_algo.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/feature_utils.hpp"
#include "indexer/scales.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <limits>
#include <map>

namespace wearable
{
std::string DebugPrint(AheadKind kind)
{
  switch (kind)
  {
  case AheadKind::Water: return "Water";
  case AheadKind::Toilets: return "Toilets";
  case AheadKind::Shelter: return "Shelter";
  case AheadKind::Hut: return "Hut";
  case AheadKind::Viewpoint: return "Viewpoint";
  case AheadKind::Peak: return "Peak";
  case AheadKind::Mark: return "Mark";
  case AheadKind::Stop: return "Stop";
  case AheadKind::Finish: return "Finish";
  case AheadKind::Count: break;
  }
  UNREACHABLE();
}

namespace route_ahead
{
namespace
{
// A stretch of the route queried at once: a rect around it holds few objects (our choice).
double constexpr kChunkMeters = 1000;

AheadKind GetKind(cpu_render::OutdoorPlace place)
{
  switch (place)
  {
  case cpu_render::OutdoorPlace::Water: return AheadKind::Water;
  case cpu_render::OutdoorPlace::Toilets: return AheadKind::Toilets;
  case cpu_render::OutdoorPlace::Shelter: return AheadKind::Shelter;
  case cpu_render::OutdoorPlace::Hut: return AheadKind::Hut;
  case cpu_render::OutdoorPlace::Viewpoint: return AheadKind::Viewpoint;
  case cpu_render::OutdoorPlace::Peak: return AheadKind::Peak;
  }
  UNREACHABLE();
}

struct Projection
{
  double m_routeMeters = 0;
  double m_offsetMeters = std::numeric_limits<double>::max();
};

// The nearest point of the route's segments [from, to) to the point.
Projection Project(std::vector<m2::PointD> const & route, std::vector<double> const & along, m2::PointD const & point,
                   size_t from, size_t to)
{
  Projection best;
  for (size_t i = from; i + 1 < route.size() && i < to; ++i)
  {
    m2::PointD const closest = m2::ParametrizedSegment<m2::PointD>(route[i], route[i + 1]).ClosestPointTo(point);
    double const offset = mercator::DistanceOnEarth(point, closest);
    if (offset < best.m_offsetMeters)
      best = {along[i] + mercator::DistanceOnEarth(route[i], closest), offset};
  }
  return best;
}
}  // namespace

std::vector<AheadPoint> FindAhead(DataSource & dataSource, std::vector<m2::PointD> const & route,
                                  std::vector<AheadMark> const & marks, std::vector<m2::PointD> const & stops,
                                  int8_t lang)
{
  if (route.size() < 2)
    return {};
  std::vector<double> along(route.size(), 0);
  for (size_t i = 1; i < route.size(); ++i)
    along[i] = along[i - 1] + mercator::DistanceOnEarth(route[i - 1], route[i]);

  std::map<FeatureID, AheadPoint> found;
  // Stretch by stretch, so that the rects hold only the objects near the route.
  for (size_t from = 0; from + 1 < route.size();)
  {
    size_t to = from + 1;
    while (to + 1 < route.size() && along[to] - along[from] < kChunkMeters)
      ++to;
    m2::RectD rect;
    for (size_t i = from; i <= to; ++i)
      rect.Add(mercator::RectByCenterXYAndSizeInMeters(route[i], 2 * kCorridorMeters));
    dataSource.ForEachInRect([&](FeatureType & feature)
    {
      if (feature.GetGeomType() == feature::GeomType::Line || found.contains(feature.GetID()))
        return;
      auto const place = cpu_render::GetOutdoorPlace(feature::TypesHolder(feature));
      if (!place)
        return;
      m2::PointD const center = feature::GetCenter(feature);
      Projection const projection = Project(route, along, center, from, to);
      if (projection.m_offsetMeters > kCorridorMeters)
        return;
      feature::NameParamsOut names;
      feature.GetReadableName(true /* allowTranslit */, lang, names);
      found.emplace(feature.GetID(), AheadPoint{GetKind(*place), std::string(names.primary), center,
                                                projection.m_routeMeters, projection.m_offsetMeters});
    }, rect, scales::GetUpperScale());
    from = to;
  }

  std::vector<AheadPoint> points;
  points.reserve(found.size() + marks.size() + stops.size() + 1);
  for (auto & [id, point] : found)
    points.push_back(std::move(point));
  for (auto const & mark : marks)
  {
    Projection const projection = Project(route, along, mark.m_point, 0, route.size());
    if (projection.m_offsetMeters <= kCorridorMeters)
      points.push_back(
          {AheadKind::Mark, mark.m_name, mark.m_point, projection.m_routeMeters, projection.m_offsetMeters});
  }
  for (auto const & stop : stops)
  {
    Projection const projection = Project(route, along, stop, 0, route.size());
    points.push_back({AheadKind::Stop, {}, stop, projection.m_routeMeters, projection.m_offsetMeters});
  }
  points.push_back({AheadKind::Finish, {}, route.back(), along.back(), 0});

  std::stable_sort(points.begin(), points.end(),
                   [](AheadPoint const & l, AheadPoint const & r) { return l.m_routeMeters < r.m_routeMeters; });
  // One of each kind at a place.
  std::vector<AheadPoint> result;
  for (auto & point : points)
  {
    bool const same = std::any_of(result.rbegin(), result.rend(), [&](AheadPoint const & kept)
    {
      return kept.m_kind == point.m_kind && point.m_kind != AheadKind::Mark && point.m_kind != AheadKind::Stop &&
             point.m_routeMeters - kept.m_routeMeters < kSamePlaceMeters;
    });
    if (!same)
      result.push_back(std::move(point));
  }
  return result;
}

std::optional<size_t> GetNearPlace(std::vector<double> const & routeMeters, size_t first, double passedMeters)
{
  for (size_t i = first; i < routeMeters.size() && routeMeters[i] <= passedMeters + kNearMeters; ++i)
    if (routeMeters[i] > passedMeters - kPassedMeters)
      return i;
  return {};
}

std::vector<bool> PickNext(routing::FollowedPolyline const & route, std::vector<Place> const & places, size_t count)
{
  std::vector<bool> picked(places.size(), false);
  if (places.empty())
    return picked;

  struct Passing
  {
    size_t m_place;
    m2::RectD m_corridor;
    Projection m_nearest;
    bool m_isFound = false;
  };
  std::vector<Passing> passings;
  passings.reserve(places.size());
  m2::RectD all;
  for (size_t i = 0; i < places.size(); ++i)
  {
    passings.push_back({i, mercator::RectByCenterXYAndSizeInMeters(places[i].m_point, kCorridorMeters)});
    all.Add(passings.back().m_corridor);
  }

  auto const & line = route.GetPolyline();
  auto const & ends = route.GetSegDistanceMeters();
  double const from = route.GetDistanceFromStartMeters() - kPassedMeters;
  // From before the point done, for the places just passed to be known as such.
  size_t const first = std::lower_bound(ends.begin(), ends.end(), from - kCorridorMeters) - ends.begin();
  // A passing ends as the route leaves the corridor.
  auto const finish = [from](Passing & passing)
  {
    if (passing.m_nearest.m_offsetMeters > kCorridorMeters)
      return;
    if (passing.m_nearest.m_routeMeters >= from)
      passing.m_isFound = true;
    else
      passing.m_nearest = {};
  };
  bool wasNearAny = false;
  for (size_t i = first; i < ends.size(); ++i)
  {
    m2::PointD const & a = line.GetPoint(i);
    m2::PointD const & b = line.GetPoint(i + 1);
    m2::RectD const segment(a, b);
    bool const isNearAny = all.IsIntersect(segment);
    if (!isNearAny && !wasNearAny)
      continue;
    wasNearAny = isNearAny;
    for (auto & passing : passings)
    {
      if (passing.m_isFound)
        continue;
      double offset = std::numeric_limits<double>::max();
      m2::PointD closest;
      if (isNearAny && passing.m_corridor.IsIntersect(segment))
      {
        closest = m2::ParametrizedSegment<m2::PointD>(a, b).ClosestPointTo(places[passing.m_place].m_point);
        offset = mercator::DistanceOnEarth(closest, places[passing.m_place].m_point);
      }
      if (offset > kCorridorMeters)
        finish(passing);
      else if (offset < passing.m_nearest.m_offsetMeters)
        passing.m_nearest = {(i > 0 ? ends[i - 1] : 0) + mercator::DistanceOnEarth(a, closest), offset};
    }
  }
  for (auto & passing : passings)
    if (!passing.m_isFound)
      finish(passing);

  std::erase_if(passings, [](Passing const & passing) { return !passing.m_isFound; });
  std::stable_sort(passings.begin(), passings.end(), [](Passing const & l, Passing const & r)
  { return l.m_nearest.m_routeMeters < r.m_nearest.m_routeMeters; });
  std::vector<Passing const *> kept;
  for (auto const & passing : passings)
  {
    if (kept.size() == count)
      break;
    bool const isSame = std::any_of(kept.begin(), kept.end(), [&](Passing const * other)
    {
      return places[other->m_place].m_kind == places[passing.m_place].m_kind &&
             passing.m_nearest.m_routeMeters - other->m_nearest.m_routeMeters < kSamePlaceMeters;
    });
    if (isSame)
      continue;
    kept.push_back(&passing);
    picked[passing.m_place] = true;
  }
  return picked;
}

double GetTimeAt(routing::Route const & route, double routeMeters)
{
  auto const & segments = route.GetRouteSegments();
  double prevDistance = 0, prevTime = 0;
  for (auto const & segment : segments)
  {
    double const distance = segment.GetDistFromBeginningMeters();
    double const time = segment.GetTimeFromBeginningSec();
    if (distance >= routeMeters)
    {
      double const share = distance > prevDistance ? (routeMeters - prevDistance) / (distance - prevDistance) : 1;
      return prevTime + (time - prevTime) * std::clamp(share, 0.0, 1.0);
    }
    prevDistance = distance;
    prevTime = time;
  }
  return prevTime;
}

}  // namespace route_ahead
}  // namespace wearable
