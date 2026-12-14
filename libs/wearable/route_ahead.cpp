#include "wearable/route_ahead.hpp"

#include "routing/route.hpp"

#include "indexer/classificator.hpp"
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

// The map's types of each kind; a shelter at a bus stop or a platform is the stop's, not a shelter on the way.
class Kinds
{
public:
  Kinds()
  {
    auto const & c = classif();
    auto const add = [&](std::vector<std::string_view> const & path, AheadKind kind)
    { m_kinds.emplace(c.GetTypeByPath(path), kind); };
    add({"amenity", "drinking_water"}, AheadKind::Water);
    add({"amenity", "water_point"}, AheadKind::Water);
    add({"natural", "spring"}, AheadKind::Water);
    add({"amenity", "toilets"}, AheadKind::Toilets);
    add({"amenity", "shelter"}, AheadKind::Shelter);
    add({"amenity", "shelter", "basic_hut"}, AheadKind::Hut);
    add({"amenity", "shelter", "public_transport"}, AheadKind::Count);
    add({"highway", "bus_stop"}, AheadKind::Count);
    add({"public_transport", "platform"}, AheadKind::Count);
    add({"tourism", "alpine_hut"}, AheadKind::Hut);
    add({"tourism", "wilderness_hut"}, AheadKind::Hut);
    add({"tourism", "viewpoint"}, AheadKind::Viewpoint);
    add({"natural", "peak"}, AheadKind::Peak);
  }

  std::optional<AheadKind> Get(FeatureType & feature) const
  {
    std::optional<AheadKind> kind;
    for (uint32_t const type : feature::TypesHolder(feature))
    {
      // The exact type first (a basic hut is a hut), then its two levels (amenity-shelter).
      uint32_t truncated = type;
      ftype::TruncValue(truncated, 2);
      for (uint32_t const t : {type, truncated})
      {
        if (auto const it = m_kinds.find(t); it != m_kinds.end())
        {
          if (it->second == AheadKind::Count)
            return {};
          if (!kind)
            kind = it->second;
          break;
        }
      }
    }
    return kind;
  }

private:
  std::map<uint32_t, AheadKind> m_kinds;
};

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

  static Kinds const kinds;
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
      auto const kind = kinds.Get(feature);
      if (!kind)
        return;
      m2::PointD const center = feature::GetCenter(feature);
      Projection const projection = Project(route, along, center, from, to);
      if (projection.m_offsetMeters > kCorridorMeters)
        return;
      feature::NameParamsOut names;
      feature.GetReadableName(true /* allowTranslit */, lang, names);
      found.emplace(feature.GetID(), AheadPoint{*kind, std::string(names.primary), center, projection.m_routeMeters,
                                                projection.m_offsetMeters});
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

double GetAscentBetween(std::vector<double> const & distances, std::vector<double> const & altitudes, double from,
                        double to)
{
  ASSERT_EQUAL(distances.size(), altitudes.size(), ());
  if (distances.size() < 2 || to <= from)
    return 0;
  auto const altitudeAt = [&](double distance)
  {
    auto const it = std::lower_bound(distances.begin(), distances.end(), distance);
    if (it == distances.begin())
      return altitudes.front();
    if (it == distances.end())
      return altitudes.back();
    size_t const i = static_cast<size_t>(it - distances.begin());
    double const share = (distance - distances[i - 1]) / std::max(distances[i] - distances[i - 1], 1e-9);
    return altitudes[i - 1] + (altitudes[i] - altitudes[i - 1]) * share;
  };
  double ascent = 0;
  double previous = altitudeAt(from);
  for (size_t i = 0; i < distances.size(); ++i)
  {
    if (distances[i] <= from || distances[i] >= to)
      continue;
    ascent += std::max(altitudes[i] - previous, 0.0);
    previous = altitudes[i];
  }
  return ascent + std::max(altitudeAt(to) - previous, 0.0);
}
}  // namespace route_ahead
}  // namespace wearable
