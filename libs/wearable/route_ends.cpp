#include "wearable/route_ends.hpp"

#include "wearable/pick_point.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"

#include <algorithm>
#include <utility>

namespace wearable
{
namespace
{
bool AreAtOnePlace(std::optional<RoutePoint> const & a, std::optional<RoutePoint> const & b)
{
  return a && b && IsSamePlace(a->m_point, b->m_point);
}
}  // namespace

bool IsSamePlace(m2::PointD const & a, m2::PointD const & b)
{
  // Wider than the errors of two fixes at one place.
  double constexpr kSamePlaceMeters = 30;
  return mercator::DistanceOnEarth(a, b) < kSamePlaceMeters;
}

bool IsOfLoop(RouteEnd end)
{
  return end == RouteEnd::LoopStart || end == RouteEnd::LoopTowards;
}

std::vector<EndRow> GetEndRows(RouteEnd end, RoutePoints const & route, std::optional<RoutePoint> const & user,
                               bool canLocate)
{
  using enum EndChoice;
  std::vector<EndRow> rows;
  if (IsOfLoop(end))
  {
    if (end == RouteEnd::LoopStart && canLocate)
      rows.push_back({MyLocation, !route.m_start});
  }
  else if (end == RouteEnd::Start)
  {
    // Chosen without a position, it would only throw the planned route into the wait for one.
    if (canLocate && (user || !route.m_start))
      rows.push_back({MyLocation, !route.m_start});
    if (!route.m_stops.empty())
    {
      auto const letter = GetStopLetter(0, route.m_start.has_value() /* isStartMarked */);
      rows.push_back({OtherEnd, false, route.m_stops.front().m_name, letter});
    }
  }
  else
  {
    // The finish again after itself is no way.
    bool const isNext = end == RouteEnd::Next;
    bool const isAtUser = AreAtOnePlace(route.m_finish, user);
    if (canLocate && user && !(isNext && isAtUser))
      rows.push_back({MyLocation, isAtUser});
    if (route.m_start && !AreAtOnePlace(route.m_finish, route.m_start))
      rows.push_back({OtherEnd, false, route.m_start->m_name, GetStopLetter(0, false /* isStartMarked */)});
  }
  for (auto const choice : {OnMap, Search, Marks})
    rows.push_back({choice});
  return rows;
}

RoutePoints SetRouteEnd(RoutePoints const & route, RouteEnd end, EndChoice choice,
                        std::optional<RoutePoint> const & picked, std::optional<RoutePoint> const & user)
{
  CHECK(!IsOfLoop(end), (end));
  auto result = route;
  auto & stops = result.m_stops;
  if (end == RouteEnd::Start)
  {
    switch (choice)
    {
    case EndChoice::MyLocation:
      result.m_start = {};
      if (route.m_start && route.m_finish)
        stops.insert(stops.begin(), *route.m_start);
      else if (route.m_start)
        result.m_finish = route.m_start;
      break;
    case EndChoice::OtherEnd:
      CHECK(!stops.empty(), ());
      result.m_start = stops.front();
      stops.erase(stops.begin());
      break;
    default: result.m_start = picked; break;
    }
    // The user goes on from a stop at their place: only a chosen start makes it needless.
    if (!stops.empty() && AreAtOnePlace(result.m_start, stops.front()))
      stops.erase(stops.begin());
  }
  else
  {
    bool const isKept = end == RouteEnd::Next || choice == EndChoice::MyLocation || choice == EndChoice::OtherEnd;
    if (isKept && route.m_finish)
      stops.push_back(*route.m_finish);
    switch (choice)
    {
    case EndChoice::MyLocation: result.m_finish = user; break;
    case EndChoice::OtherEnd: result.m_finish = route.m_start; break;
    default: result.m_finish = picked; break;
    }
    if (!stops.empty() && AreAtOnePlace(stops.back(), result.m_finish))
      stops.pop_back();
  }

  auto const getStart = [&user](RoutePoints const & route) { return route.m_start ? route.m_start : user; };
  if (!stops.empty() || !AreAtOnePlace(getStart(result), result.m_finish))
    return result;
  auto const replaced = end == RouteEnd::Start ? getStart(route) : route.m_finish;
  if (!replaced || AreAtOnePlace(replaced, result.m_finish))
    return route;
  stops.push_back(*replaced);
  return result;
}

std::optional<RoutePoints> GetReversed(RoutePoints const & route, std::optional<RoutePoint> const & user)
{
  if (!route.m_finish)
    return {};
  auto result = route;
  std::ranges::reverse(result.m_stops);
  if (route.m_start)
  {
    std::swap(result.m_start, result.m_finish);
    return result;
  }
  if (!route.m_stops.empty() && !AreAtOnePlace(route.m_finish, user))
  {
    // The first point is the finish, the finish the first stop.
    result.m_finish = result.m_stops.back();
    result.m_stops.pop_back();
    result.m_stops.insert(result.m_stops.begin(), *route.m_finish);
  }
  auto const isSame = [](RoutePoint const & a, RoutePoint const & b) { return IsSamePlace(a.m_point, b.m_point); };
  if (std::ranges::equal(result.m_stops, route.m_stops, isSame) && isSame(*result.m_finish, *route.m_finish))
    return {};
  return result;
}

std::string DebugPrint(RouteEnd end)
{
  switch (end)
  {
  case RouteEnd::Start: return "Start";
  case RouteEnd::Finish: return "Finish";
  case RouteEnd::Next: return "Next";
  case RouteEnd::LoopStart: return "LoopStart";
  case RouteEnd::LoopTowards: return "LoopTowards";
  }
  UNREACHABLE();
}

std::string DebugPrint(EndChoice choice)
{
  switch (choice)
  {
  case EndChoice::MyLocation: return "MyLocation";
  case EndChoice::OtherEnd: return "OtherEnd";
  case EndChoice::OnMap: return "OnMap";
  case EndChoice::Search: return "Search";
  case EndChoice::Marks: return "Marks";
  }
  UNREACHABLE();
}

std::string DebugPrint(EndRow const & row)
{
  auto result = DebugPrint(row.m_choice);
  if (row.m_isInUse)
    result += " in use";
  if (row.m_choice == EndChoice::OtherEnd)
    result += " " + row.m_letter + " " + row.m_name;
  return result;
}

std::string DebugPrint(RoutePoints const & route)
{
  auto result = route.m_start ? route.m_start->m_name : "user";
  for (auto const & stop : route.m_stops)
    result += " > " + stop.m_name;
  return result + " > " + (route.m_finish ? route.m_finish->m_name : "?");
}
}  // namespace wearable
