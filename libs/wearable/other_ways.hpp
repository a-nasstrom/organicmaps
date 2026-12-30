#pragma once

#include "wearable/guidance.hpp"

#include "routing/route.hpp"
#include "routing/segment.hpp"
#include "routing/vehicle_mask.hpp"

#include "geometry/point2d.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

class DataSource;

namespace routing
{
class NumMwmIds;
}  // namespace routing

namespace wearable
{
class RouteBuilder;

// The other ways between the points of a planned route (docs/WEARABLES_FEATURES.md, "Other ways").
namespace other_ways
{
// Measured on 163 routes in Carinthia. The segments of the ways known cost this many times more in the search, never in
// the time told: one search finds a good way for 9 routes of 10 on foot; 1.25 finds fewer, 2 longer ones.
double constexpr kKnownFactor = 1.5;
// Of a good way: this much of its length is not of the ways known, else it nearly repeats them.
double constexpr kMinOwnShare = 0.3;
// Its longest own part to the length of the route: shorter ones, one by one, are not seen as another way.
double constexpr kMinLongestOwnShare = 0.15;
// Its time to the route's: nobody takes a longer one.
double constexpr kMaxTimeShare = 1.35;
// Their lines and labels are told apart on a watch.
size_t constexpr kMaxCount = 2;

// A part of a route from one of its segments to another, both included.
struct Part
{
  size_t m_first = 0;
  size_t m_last = 0;
  double m_meters = 0;
};

// What the way does not share with the known ones, in either direction, in its order.
std::vector<Part> GetOwnParts(routing::Route const & way, std::vector<routing::Route const *> const & known);
// Good to be shown beside the known ones, the first of them the route.
bool IsGood(routing::Route const & way, std::vector<routing::Route const *> const & known);

// The roads of the routes as a text, for a file too: a line for each map, the time it was built and its name, then the
// parts of its features, "feature first last" by commas. Empty without any.
std::string ToText(std::vector<routing::Route const *> const & routes, routing::NumMwmIds const & numMwmIds,
                   DataSource const & dataSource);
// By the numbers of the maps now, without those of a map which is not there or was built at another time.
std::vector<routing::Segment> FromText(std::string const & roads, routing::NumMwmIds const & numMwmIds,
                                       DataSource const & dataSource);
}  // namespace other_ways

// Looked for only when asked, one after another, and kept as a start needs them. Not thread safe: the bridges use it on
// the router's thread, and under the guidance's lock where that is read.
class OtherWays
{
public:
  // A route is built through these points by the roads: it may have other ways. Any other one has none: Reset.
  void SetRoute(routing::VehicleType type, std::vector<m2::PointD> checkpoints);
  // The ways found go too, those left are not looked for any more.
  void Reset();
  // Before another search: the ways found go.
  void Clear() { m_ways.clear(); }

  // The route is by the roads: worth to be asked for others.
  bool MayHaveWays() const { return m_checkpoints.size() > 1; }
  bool CanFind() const { return MayHaveWays() && m_ways.size() < other_ways::kMaxCount; }
  // Another good way beside the route and those found; null when there is none or it is cancelled
  // (RouteBuilder::Cancel). Takes about as long as the route itself.
  std::shared_ptr<routing::Route> Find(RouteBuilder & builder, Guidance const & route);
  // The way found last, with the roads it is another way than (Guidance::SetKnownRoads).
  void Add(Guidance && way);

  size_t GetCount() const { return m_ways.size(); }
  // It becomes the route, which takes its place among the others; the approach is to the same start.
  void Choose(size_t index, Guidance & route);

  struct Shown
  {
    std::vector<m2::PointD> m_line;
    // The parts which are its own among all the ways shown; the route's apart when it has none.
    std::vector<std::vector<m2::PointD>> m_ownParts;
    // Longer than the route, less than 0 when faster: between the times as they are told, at the user's pace.
    int m_moreMinutes = 0;
  };
  std::vector<Shown> GetShown(Guidance const & route) const;

private:
  routing::VehicleType m_type = routing::VehicleType::Pedestrian;
  // Empty: there are no other ways.
  std::vector<m2::PointD> m_checkpoints;
  std::vector<Guidance> m_ways;
  // Those of the last search.
  std::string m_knownRoads;
};
}  // namespace wearable
