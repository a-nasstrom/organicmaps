#include "wearable/other_ways.hpp"

#include "wearable/route_builder.hpp"

#include "routing_common/num_mwm_id.hpp"

#include "indexer/data_source.hpp"

#include "platform/country_file.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <unordered_set>
#include <utility>

namespace wearable
{
using routing::Route;
using routing::Segment;

namespace other_ways
{
namespace
{
// The same way there and back.
Segment ToForward(Segment const & s)
{
  return {s.GetMwmId(), s.GetFeatureId(), s.GetSegmentIdx(), true /* forward */};
}
}  // namespace

std::vector<Part> GetOwnParts(Route const & way, std::vector<Route const *> const & known)
{
  std::unordered_set<Segment> segments;
  for (auto const * route : known)
    for (auto const & s : route->GetRouteSegments())
      segments.insert(ToForward(s.GetSegment()));

  std::vector<Part> parts;
  double from = 0;
  auto const & route = way.GetRouteSegments();
  for (size_t i = 0; i < route.size(); ++i)
  {
    double const to = route[i].GetDistFromBeginningMeters();
    // The ways to the roads at the ends are of none of them.
    if (auto const & s = route[i].GetSegment(); s.IsRealSegment() && !segments.contains(ToForward(s)))
    {
      if (parts.empty() || parts.back().m_last + 1 != i)
        parts.push_back({i, i, 0});
      parts.back().m_last = i;
      parts.back().m_meters += to - from;
    }
    from = to;
  }
  return parts;
}

bool IsGood(Route const & way, std::vector<Route const *> const & known)
{
  CHECK(!known.empty(), ());
  auto const & route = *known.front();
  if (way.GetTotalTimeSec() > kMaxTimeShare * route.GetTotalTimeSec())
    return false;
  double own = 0;
  double longest = 0;
  for (auto const & part : GetOwnParts(way, known))
  {
    own += part.m_meters;
    longest = std::max(longest, part.m_meters);
  }
  return own >= kMinOwnShare * way.GetTotalDistanceMeters() &&
         longest >= kMinLongestOwnShare * route.GetTotalDistanceMeters();
}

namespace
{
// The watches register their maps without a version: LocalCountryFile's is 0 for all.
uint64_t GetBuildTime(MwmSet::MwmId const & id)
{
  return id.GetInfo()->m_version.GetSecondsSinceEpoch();
}
}  // namespace

std::string ToText(std::vector<Route const *> const & routes, routing::NumMwmIds const & numMwmIds,
                   DataSource const & dataSource)
{
  // The segments of each feature in their order.
  std::map<routing::NumMwmId, std::map<uint32_t, std::set<uint32_t>>> maps;
  for (auto const * route : routes)
    for (auto const & s : route->GetRouteSegments())
      if (auto const & segment = s.GetSegment(); segment.IsRealSegment())
        maps[segment.GetMwmId()][segment.GetFeatureId()].insert(segment.GetSegmentIdx());

  std::ostringstream out;
  for (auto const & [mwm, features] : maps)
  {
    auto const & file = numMwmIds.GetFile(mwm);
    auto const id = dataSource.GetMwmIdByCountryFile(file);
    if (!id.IsAlive())
      continue;
    out << GetBuildTime(id) << ' ' << file.GetName() << '\n';
    char const * comma = "";
    for (auto const & [feature, segments] : features)
    {
      for (auto it = segments.begin(); it != segments.end();)
      {
        uint32_t const first = *it;
        uint32_t last = first;
        while (++it != segments.end() && *it == last + 1)
          ++last;
        out << comma << feature << ' ' << first << ' ' << last;
        comma = ",";
      }
    }
    out << '\n';
  }
  return out.str();
}

std::vector<Segment> FromText(std::string const & roads, routing::NumMwmIds const & numMwmIds,
                              DataSource const & dataSource)
{
  std::vector<Segment> segments;
  std::istringstream in(roads);
  uint64_t buildTime;
  std::string name;
  std::string parts;
  // A name has spaces.
  while (in >> buildTime && std::getline(in >> std::ws, name) && std::getline(in, parts))
  {
    platform::CountryFile const file(name);
    auto const id = dataSource.GetMwmIdByCountryFile(file);
    if (!id.IsAlive() || GetBuildTime(id) != buildTime || !numMwmIds.ContainsFile(file))
      continue;
    std::istringstream part(parts);
    uint32_t feature, first, last;
    while (part >> feature >> first >> last)
    {
      for (uint32_t i = first; i <= last; ++i)
        segments.emplace_back(numMwmIds.GetId(file), feature, i, true /* forward */);
      part.ignore();
    }
  }
  return segments;
}
}  // namespace other_ways

namespace
{
int GetToldMinutes(Guidance const & way)
{
  return static_cast<int>(std::lround(way.GetSeconds(0, way.GetRoute().GetTotalDistanceMeters()) / 60));
}
}  // namespace

void OtherWays::SetRoute(routing::VehicleType type, std::vector<m2::PointD> checkpoints)
{
  m_type = type;
  m_checkpoints = std::move(checkpoints);
  m_ways.clear();
}

void OtherWays::Reset()
{
  m_checkpoints.clear();
  m_ways.clear();
}

std::shared_ptr<Route> OtherWays::Find(RouteBuilder & builder, Guidance const & route)
{
  if (!CanFind())
    return {};
  std::vector<Route const *> known = {&route.GetRoute()};
  for (auto const & way : m_ways)
    known.push_back(&way.GetRoute());
  m_knownRoads = builder.GetRoads(known);
  // The maps changed since.
  if (m_knownRoads.empty())
    return {};
  std::shared_ptr<Route> way;
  builder.Build(m_type, m_checkpoints, way, RouteBuilder::kBuildTimeoutSeconds, {} /* course */, m_knownRoads);
  return way && other_ways::IsGood(*way, known) ? way : nullptr;
}

void OtherWays::Add(Guidance && way)
{
  ASSERT(CanFind(), ());
  way.SetKnownRoads(m_knownRoads);
  m_ways.push_back(std::move(way));
}

void OtherWays::Choose(size_t index, Guidance & route)
{
  CHECK_LESS(index, m_ways.size(), ());
  std::swap(m_ways[index], route);
  auto const * approach = m_ways[index].GetApproach();
  route.SetApproach(approach ? std::make_shared<Route>(*approach) : nullptr);
}

std::vector<OtherWays::Shown> OtherWays::GetShown(Guidance const & route) const
{
  std::vector<Shown> ways;
  int const minutes = GetToldMinutes(route);
  for (auto const & way : m_ways)
  {
    std::vector<Route const *> known = {&route.GetRoute()};
    for (auto const & other : m_ways)
      if (&other != &way)
        known.push_back(&other.GetRoute());
    auto parts = other_ways::GetOwnParts(way.GetRoute(), known);
    if (parts.empty())
      parts = other_ways::GetOwnParts(way.GetRoute(), {&route.GetRoute()});

    auto & shown = ways.emplace_back();
    shown.m_line = way.GetRoute().GetPoly().GetPoints();
    shown.m_moreMinutes = GetToldMinutes(way) - minutes;
    for (auto const & part : parts)
    {
      auto & line = shown.m_ownParts.emplace_back();
      auto const & segments = way.GetRoute().GetRouteSegments();
      if (part.m_first > 0)
        line.push_back(segments[part.m_first - 1].GetJunction().GetPoint());
      for (size_t i = part.m_first; i <= part.m_last; ++i)
        line.push_back(segments[i].GetJunction().GetPoint());
    }
  }
  return ways;
}
}  // namespace wearable
