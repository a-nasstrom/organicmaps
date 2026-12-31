#pragma once

#include "geometry/point2d.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class DataSource;

namespace routing
{
class FollowedPolyline;
class Route;
}  // namespace routing

namespace wearable
{
// What lies ahead on a route, as the hiking apps list what is coming (Garmin's Up Ahead, komoot's waypoints along
// a tour): the map's water, toilets, shelters, huts, viewpoints and peaks and the user's marks near the route,
// the stops and the finish, ordered along it.
enum class AheadKind : uint8_t
{
  Water,
  Toilets,
  Shelter,
  Hut,
  Viewpoint,
  Peak,
  Mark,
  Stop,
  Finish,
  Count
};

std::string DebugPrint(AheadKind kind);

struct AheadPoint
{
  AheadKind m_kind = AheadKind::Count;
  // The object's or the mark's name; empty when it has none.
  std::string m_name;
  m2::PointD m_point;
  // Along the route from its start, at the point's projection on it.
  double m_routeMeters = 0;
  // From the route.
  double m_offsetMeters = 0;
};

// A mark of the user near which the route may pass: a bookmark, a place saved on the watch.
struct AheadMark
{
  m2::PointD m_point;
  std::string m_name;
};

namespace route_ahead
{
// Points this near the route count, on foot or on wheels (our choice: a spring a short walk off the path counts,
// a hut across the valley does not).
double constexpr kCorridorMeters = 80;
// The same kind closer than this along the route is one place (a spring and its trough, two benches of a shelter).
double constexpr kSamePlaceMeters = 50;
// A place just passed is still told for this much of the way.
double constexpr kPassedMeters = 20;
// Coming within this of a place it is told (our choice: some steps before, as the turn's notice on foot).
double constexpr kNearMeters = 100;

// The points along the route (mercator), each once and first where the route passes it, with the stops and the
// finish; `lang` names the objects, as the app's language.
std::vector<AheadPoint> FindAhead(DataSource & dataSource, std::vector<m2::PointD> const & route,
                                  std::vector<AheadMark> const & marks, std::vector<m2::PointD> const & stops,
                                  int8_t lang);

// Of the places, the next few along the route from the point done on it, by the same corridor and one of each kind at a
// place: whether each is one of them. A place the route passes twice counts at its next passing.
struct Place
{
  AheadKind m_kind = AheadKind::Count;
  m2::PointD m_point;
};
std::vector<bool> PickNext(routing::FollowedPolyline const & route, std::vector<Place> const & places, size_t count);

// The place to tell now, of those ordered along the route: the first the user has come near and not passed yet, from
// `first` on, those before it told already. The stops and the finish have their own notices: not among the places.
std::optional<size_t> GetNearPlace(std::vector<double> const & routeMeters, size_t first, double passedMeters);

// Seconds from the route's start to a distance along it, by the route's own times.
double GetTimeAt(routing::Route const & route, double routeMeters);

}  // namespace route_ahead
}  // namespace wearable
